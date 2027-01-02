// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: supported

// src/cli/export_vcard.cpp -- EXPORT ... VCARD [VERSION 3.0|4.0] (lane M5, step V2).
//
// AIF-206 section 4c, rulings V-b, V-c, V-d, V-h (owner approved 2026-12-16 PT):
//   * The source is CARDPROP-shaped (what IMPORTSQL ... FORMAT VCARDPROP and
//     DDL SEED VCARDPROP write): CARD_ID, SEQ, NAME and VALUE are required;
//     GRP and PARAMS are used when present. One card per CARD_ID, cards in
//     CARD_ID order, properties in SEQ order (a stable sort, so equal SEQs
//     keep table order).
//   * V-b: VERSION 4.0 (default) or 3.0; never 2.1. Stored VERSION rows are
//     skipped and the chosen version is written. A card with no FN is
//     refused (RFC 6350 and RFC 2426 require it); a 3.0 card also needs N.
//   * V-c: text values are escaped (\\ \, \; and a line break as \n);
//     structured and list values (N, ADR, ORG, ...) were stored with their
//     escapes, so only a line break is escaped. URI values (PHOTO, URL, ...,
//     or VALUE=uri) are written as stored.
//   * V-d: a base64 value (ENCODING=b) is written as base64. In 4.0, which
//     has no ENCODING parameter, it becomes a data: URI built from TYPE.
//   * V-h: CRLF line ends; a line longer than 75 octets is folded (CRLF and
//     one space) without splitting a UTF-8 character; PARAMS is written as
//     stored (the canonical text the import made).
// Rows are read the way EXPORT ... JSON reads them: block reads when the view
// is unfiltered, row by row under SET FILTER; memos through the strict text
// reader. Output goes to a side file renamed into place, so a refusal leaves
// no file and an existing file at dest untouched.

#include "cli/export_vcard.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "xbase.hpp"
#include "textio.hpp"
#include "cli/bulk_source.hpp"
#include "cli/command_output.hpp"
#include "cli/memo_display.hpp"
#include "cli/vcard_parse.hpp"
#include "cli/workarea_cursor_restore.hpp"
#include "filters/filter_registry.hpp"
#include "xbase/code_page.hpp"
#include "xbase/table_protect.hpp"

namespace fs = std::filesystem;

namespace cli_export {
namespace {

void say_refused(const std::string& detail)
{
    cli::cmdout::print_prefixed_message(
        "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
        {{"detail", detail}});
}

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct PropRow
{
    long long card = 0;
    long long seq = 0;
    std::uint64_t rowno = 0;
    std::string grp, name, params, value;
};

// Properties whose default value type is a URI (RFC 6350 section 6; KEY,
// RELATED and UID in 4.0). VALUE=text on the row overrides this.
bool uri_property(const std::string& n, bool v4)
{
    return n == "PHOTO" || n == "LOGO" || n == "SOUND" || n == "URL" || n == "SOURCE" ||
           n == "MEMBER" || n == "IMPP" || n == "FBURL" || n == "CALADRURI" || n == "CALURI" ||
           n == "GEO" || n == "KEY" || (v4 && (n == "RELATED" || n == "UID"));
}

std::string escape_text(const std::string& v, bool structured)
{
    std::string out;
    out.reserve(v.size() + 8);
    for (std::size_t i = 0; i < v.size(); ++i) {
        const char c = v[i];
        if (c == '\r') {
            if (i + 1 < v.size() && v[i + 1] == '\n') ++i;
            out += "\\n";
        } else if (c == '\n') {
            out += "\\n";
        } else if (!structured && (c == '\\' || c == ',' || c == ';')) {
            out.push_back('\\');
            out.push_back(c);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

// One content line, folded at 75 octets (RFC 6350 3.2) without splitting a
// UTF-8 character, each physical line ending in CRLF.
void write_folded(std::ostream& out, const std::string& line)
{
    std::size_t at = 0;
    bool first = true;
    while (at < line.size()) {
        const std::size_t room = first ? 75 : 74;
        std::size_t cut = std::min(line.size(), at + room);
        if (cut < line.size())
            while (cut > at + 1 && (static_cast<unsigned char>(line[cut]) & 0xC0) == 0x80)
                --cut;
        if (!first) out << ' ';
        out.write(line.data() + at, static_cast<std::streamsize>(cut - at));
        out << "\r\n";
        at = cut;
        first = false;
    }
    if (line.empty()) out << "\r\n";
}

// PARAMS text -> (name, raw text after '=') pairs, quotes kept.
// PARAMS text -> (name, "=" + raw text after it) pairs, quotes kept. The
// "=" is kept in the second part so an empty value ("TYPE=") is written back
// as it was, not as a bare parameter. False (with why) for a line break,
// an unbalanced quote or a parameter name a vCard cannot carry.
bool split_params(const std::string& text,
                  std::vector<std::pair<std::string, std::string>>& out, std::string& why)
{
    out.clear();
    if (textio::trim(text).empty()) return true;
    if (text.find_first_of("\r\n") != std::string::npos) {
        why = "PARAMS holds a line break, which would split the content line";
        return false;
    }
    if (std::count(text.begin(), text.end(), '"') % 2 != 0) {
        why = "PARAMS has an unbalanced double quote";
        return false;
    }
    for (const std::string& part : cli_vcard::detail::split_outside_quotes(text, ';')) {
        if (part.empty()) continue;
        const std::size_t eq = part.find('=');
        const std::string name = part.substr(0, eq);
        if (!cli_vcard::detail::name_token(name)) {
            why = "PARAMS names a parameter '" + name + "' that a vCard cannot carry";
            return false;
        }
        if (eq == std::string::npos) out.emplace_back(upper(name), std::string());
        else out.emplace_back(upper(name), part.substr(eq));
    }
    return true;
}

std::string join_params(const std::vector<std::pair<std::string, std::string>>& ps)
{
    std::string out;
    for (const auto& p : ps) {
        out.push_back(';');
        out += p.first;
        out += p.second;   // "" for a bare parameter, else "=" + value text
    }
    return out;
}

std::string first_value(const std::string& raw_with_eq)
{
    const std::string raw = raw_with_eq.empty() ? raw_with_eq : raw_with_eq.substr(1);
    std::string v = cli_vcard::detail::split_outside_quotes(raw, ',')[0];
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
    return v;
}

std::string media_type(const std::string& prop, const std::string& type)
{
    if (type.find('/') != std::string::npos) return lower(type);
    if (type.empty()) return "application/octet-stream";
    return (prop == "SOUND" ? "audio/" : "image/") + lower(type);
}

// A whole number written in digits (an optional sign, then 0-9 only; a
// trailing ".0..." from an N field with decimals is accepted), parsed exactly
// with a range check, so two distinct keys never collapse into one.
bool number_cell(const std::string& raw, long long& out)
{
    std::string t = textio::trim(raw);
    const std::size_t dot = t.find('.');
    if (dot != std::string::npos) {
        if (t.find_first_not_of('0', dot + 1) != std::string::npos) return false;
        t.resize(dot);
    }
    if (t.empty() || t == "-" || t == "+") return false;
    for (std::size_t i = (t[0] == '-' || t[0] == '+') ? 1 : 0; i < t.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(t[i]))) return false;
    errno = 0;
    char* end = nullptr;
    const long long v = std::strtoll(t.c_str(), &end, 10);
    if (errno == ERANGE || end == t.c_str() || *end != '\0') return false;
    out = v;
    return true;
}

} // namespace

bool export_area_to_vcard(xbase::DbArea& area,
                          std::string dest,
                          const std::string& version,
                          bool restore_cursors)
{
    if (version != "4.0" && version != "3.0") {
        say_refused("VCARD writes VERSION 4.0 or 3.0 (ruling V-b), not '" + version + "'. Nothing was exported.");
        return false;
    }
    const bool v4 = version == "4.0";
    {
        const std::string ext = lower(fs::path(dest).extension().string());
        if (ext.empty()) dest += ".vcf";
    }

    const auto& fields = area.fields();
    auto find = [&](const char* name) -> int {
        for (std::size_t i = 0; i < fields.size(); ++i)
            if (upper(textio::trim(fields[i].name)) == name) return static_cast<int>(i);
        return -1;
    };
    const int fCard = find("CARD_ID"), fSeq = find("SEQ"), fName = find("NAME"),
              fValue = find("VALUE"), fGrp = find("GRP"), fParams = find("PARAMS");
    {
        std::string missing;
        if (fCard < 0) missing += " CARD_ID";
        if (fSeq < 0) missing += missing.empty() ? " SEQ" : ", SEQ";
        if (fName < 0) missing += missing.empty() ? " NAME" : ", NAME";
        if (fValue < 0) missing += missing.empty() ? " VALUE" : ", VALUE";
        if (!missing.empty()) {
            say_refused("VCARD needs a property table (IMPORTSQL ... FORMAT VCARDPROP shape: CARD_ID, SEQ, "
                        "NAME, VALUE, and GRP / PARAMS if present); this table has no" + missing +
                        ". Nothing was exported.");
            return false;
        }
    }

    std::unique_ptr<dottalk::tupleaugment::WorkAreaCursorRestore> restore_guard;
    if (restore_cursors)
        restore_guard = std::make_unique<dottalk::tupleaugment::WorkAreaCursorRestore>();
    auto restore = [&]() {
        if (restore_guard) {
            std::string e;
            (void)restore_guard->restore(e);
            restore_guard.reset();
        }
    };

    // 1. Read the rows (block reads when unfiltered, as EXPORT JSON).
    std::vector<PropRow> rows;
    std::string why, bad_field;
    std::uint64_t bad_row = 0;
    auto cell = [&](bool from_buffer, int idx, std::string& out) -> bool {
        const int f1 = idx + 1;
        std::string raw = from_buffer ? area.decodeFieldFromBuffer(f1) : area.get(f1);
        const bool is_null = from_buffer ? area.fieldIsNullFromBuffer(f1) : area.fieldIsNull(f1);
        if (is_null) { out.clear(); return true; }
        if (std::toupper(static_cast<unsigned char>(fields[static_cast<std::size_t>(idx)].type)) == 'M') {
            std::string text;
            switch (cli_memo::read_memo_text_strict(area, f1, raw, text, why)) {
            case cli_memo::MemoTextAnswer::NotMemo: break;
            case cli_memo::MemoTextAnswer::Text: raw = std::move(text); break;
            case cli_memo::MemoTextAnswer::Refused:
                bad_field = fields[static_cast<std::size_t>(idx)].name;
                return false;
            }
            out = xbase::codepage::field_text(area, f1, std::move(raw));   // vCard is UTF-8 (DQ-0243)
            return true;
        }
        while (!raw.empty() && raw.back() == ' ') raw.pop_back();
        out = xbase::codepage::field_text(area, f1, std::move(raw));
        return true;
    };
    auto one_row = [&](bool from_buffer, std::uint64_t rowno) -> bool {
        PropRow r;
        r.rowno = rowno;
        std::string text;
        if (!cell(from_buffer, fCard, text)) { bad_row = rowno; return false; }
        if (!number_cell(text, r.card)) {
            bad_row = rowno; bad_field = "CARD_ID"; why = "CARD_ID must be a whole number";
            return false;
        }
        if (!cell(from_buffer, fSeq, text)) { bad_row = rowno; return false; }
        if (!number_cell(text, r.seq)) {
            bad_row = rowno; bad_field = "SEQ"; why = "SEQ must be a whole number";
            return false;
        }
        if (!cell(from_buffer, fName, r.name)) { bad_row = rowno; return false; }
        r.name = upper(textio::trim(r.name));
        if (!cell(from_buffer, fValue, r.value)) { bad_row = rowno; return false; }
        if (fGrp >= 0 && !cell(from_buffer, fGrp, r.grp)) { bad_row = rowno; return false; }
        if (fParams >= 0 && !cell(from_buffer, fParams, r.params)) { bad_row = rowno; return false; }
        r.grp = textio::trim(r.grp);
        if (!cli_vcard::detail::name_token(r.name) || r.name == "BEGIN" || r.name == "END") {
            bad_row = rowno; bad_field = "NAME";
            why = "'" + r.name + "' is not a property name a vCard can carry";
            return false;
        }
        if (!r.grp.empty() && !cli_vcard::detail::name_token(r.grp)) {
            bad_row = rowno; bad_field = "GRP";
            why = "group '" + r.grp + "' holds a character other than a letter, digit or '-'";
            return false;
        }
        rows.push_back(std::move(r));
        return true;
    };

    bool ok = true;
    if (!filter::view_is_filtered(&area)) {
        cli::bulk::RowSource src(area);
        std::uint64_t n = 0;
        while (ok && src.next()) ok = one_row(true, ++n);
        if (ok && src.failed()) {
            ok = false;
            bad_row = n + 1;
            why = "the record could not be read";
        }
        src.finish();
    } else {
        const std::uint64_t nrecs = area.recCount64();
        for (std::uint64_t recno = 1; ok && recno <= nrecs; ++recno) {
            bool read = false;
            try {
                read = area.gotoRec64(recno);
            } catch (...) {
                read = false;
            }
            if (!read) {
                ok = false;
                bad_row = recno;
                why = "the record could not be read";
                break;
            }
            if (!filter::visible(&area, nullptr)) continue;
            ok = one_row(false, recno);
        }
    }
    if (!ok) {
        restore();
        say_refused("VCARD refused at row " + std::to_string(bad_row) +
                    (bad_field.empty() ? std::string() : ", field " + textio::trim(bad_field)) +
                    ": " + why + ". Nothing was exported.");
        return false;
    }
    std::stable_sort(rows.begin(), rows.end(), [](const PropRow& a, const PropRow& b) {
        return a.card != b.card ? a.card < b.card : a.seq < b.seq;
    });

    // 2. Write to a side file, card by card.
    const std::string final_dest = dest;
    if (std::string why; !xbase::protect::may_overwrite(final_dest, why)) { say_refused(why + ". Nothing was exported."); return false; }
    const std::string work = dest + ".exporting";
    std::ofstream out(work, std::ios::binary);
    if (!out) {
        restore();
        say_refused("cannot open " + work + " for writing. Nothing was exported.");
        return false;
    }
    std::string refusal;
    std::size_t cards = 0, props = 0;
    for (std::size_t i = 0; i < rows.size() && refusal.empty();) {
        std::size_t j = i;
        bool fn = false, n = false;
        while (j < rows.size() && rows[j].card == rows[i].card) {
            fn = fn || rows[j].name == "FN";
            n = n || rows[j].name == "N";
            ++j;
        }
        if (!fn) {
            refusal = "card " + std::to_string(rows[i].card) + " has no FN, which vCard " + version + " requires";
            break;
        }
        if (!v4 && !n) {
            refusal = "card " + std::to_string(rows[i].card) + " has no N, which vCard 3.0 requires (RFC 2426)";
            break;
        }
        out << "BEGIN:VCARD\r\nVERSION:" << version << "\r\n";
        for (std::size_t k = i; k < j; ++k) {
            const PropRow& r = rows[k];
            if (r.name == "VERSION") continue;
            std::vector<std::pair<std::string, std::string>> ps;
            std::string pwhy;
            if (!split_params(r.params, ps, pwhy)) {
                refusal = "row " + std::to_string(r.rowno) + ", field PARAMS: " + pwhy;
                break;
            }
            std::string enc, type;
            bool has_value_param = false, value_uri = false, value_text = false;
            for (const auto& p : ps) {
                if (p.first == "ENCODING") enc = upper(first_value(p.second));
                if (p.first == "TYPE" && type.empty()) type = first_value(p.second);
                if (p.first == "VALUE") {
                    has_value_param = true;
                    value_uri = upper(first_value(p.second)) == "URI";
                    value_text = upper(first_value(p.second)) == "TEXT";
                }
            }
            std::string value;
            if (enc == "B" || enc == "BASE64") {
                std::string b64, bwhy;
                if (!cli_vcard::detail::base64_text(r.value, b64, bwhy)) {
                    refusal = "row " + std::to_string(r.rowno) + ", field VALUE: " + bwhy;
                    break;
                }
                std::vector<std::pair<std::string, std::string>> kept;
                const bool media = r.name == "PHOTO" || r.name == "LOGO" || r.name == "SOUND" || r.name == "KEY";
                for (const auto& p : ps) {
                    if (p.first == "ENCODING") {
                        if (!v4) kept.emplace_back("ENCODING", "=b");
                        continue;
                    }
                    if (v4 && media && p.first == "TYPE") continue;   // became the media type
                    kept.push_back(p);
                }
                ps = std::move(kept);
                value = v4 ? "data:" + media_type(r.name, type) + ";base64," + b64 : b64;
            } else if (value_uri || (!value_text && (uri_property(r.name, v4) || r.value.rfind("data:", 0) == 0))) {
                if (r.value.find_first_of("\r\n") != std::string::npos) {
                    refusal = "row " + std::to_string(r.rowno) + ", field VALUE: a " + r.name +
                              " URI value holds a line break";
                    break;
                }
                value = r.value;
                if (!v4 && !has_value_param && r.value.rfind("data:", 0) == 0)
                    ps.emplace_back("VALUE", "=uri");
            } else {
                value = escape_text(r.value, cli_vcard::detail::structured_name(r.name));
            }
            std::string line = r.grp.empty() ? r.name : r.grp + "." + r.name;
            line += join_params(ps);
            line.push_back(':');
            line += value;
            if (!cli_vcard::detail::valid_utf8(line)) {
                refusal = "row " + std::to_string(r.rowno) + ": the text is not valid UTF-8";
                break;
            }
            write_folded(out, line);
            ++props;
        }
        if (!refusal.empty()) break;
        out << "END:VCARD\r\n";
        ++cards;
        i = j;
    }
    out.close();
    std::error_code ec;
    if (!refusal.empty() || !out) {
        fs::remove(work, ec);
        restore();
        say_refused((refusal.empty() ? "could not write " + work : "VCARD refused: " + refusal) +
                    ". Nothing was exported.");
        return false;
    }
    // Into place without ever losing an existing file: a plain rename first
    // (it replaces dest where the platform allows); if that fails, move the
    // old file aside, rename, and put the old file back on any failure.
    fs::rename(work, final_dest, ec);
    if (ec && fs::exists(final_dest)) {
        const std::string aside = final_dest + ".replaced";
        std::error_code e1, e2;
        fs::remove(aside, e1);
        fs::rename(final_dest, aside, e1);
        if (!e1) {
            ec.clear();
            fs::rename(work, final_dest, ec);
            if (ec) fs::rename(aside, final_dest, e2);   // restore the old file
            else fs::remove(aside, e2);
        }
    }
    if (ec) {
        fs::remove(work, ec);
        restore();
        say_refused("could not move the export into place at " + final_dest +
                    " (an existing file there was left as it was). Nothing was exported.");
        return false;
    }
    restore();
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::ExportedCountText,
        {{"count", std::to_string(props)},
         {"dest", final_dest + " (vCard " + version + ", " + std::to_string(cards) + " card(s))"}});
    return true;
}

} // namespace cli_export
