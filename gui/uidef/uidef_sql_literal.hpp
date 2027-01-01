// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: SQLSEL literals, the optimistic "still holds" test, and the plain text of a refusal, for the generated app's edits
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_sql_literal.hpp -- shared by both data providers (DQ-0047,
// DQ-0057): the server provider sends these literals over XWP, the in-process
// provider runs the same SQLSEL INSERT inside the app. One copy of the rules
// for how a typed value becomes a literal.
#pragma once

#include <cctype>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "uidef_words.hpp"

namespace uidef::sqllit {
namespace detail {
inline std::string trim(std::string v) {
    const auto b = v.find_first_not_of(" \t\r\n");
    v.erase(0, b == std::string::npos ? v.size() : b);
    const auto e = v.find_last_not_of(" \t\r\n");
    v.erase(e == std::string::npos ? 0 : e + 1);
    return v;
}
inline std::string upper(std::string v) {
    for (char& ch : v) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return v;
}
} // namespace detail

// SQL text literal.
inline std::string quoted(const std::string& v) {
    std::string out = "'";
    for (char ch : v) { if (ch == '\'') out += '\''; out += ch; }
    return out + "'";
}

// What to_literal() says of a type it does not take.
inline std::string not_edited(char t) { return uidef::words::tr("Fields of type {type} are not edited here.", {{"type", std::string(1, t)}}); }

// A value typed in the edit box as a SQLSEL literal for a field of type `t`;
// empty `lit` with an error sentence when it is not one.
inline bool to_literal(char t, const std::string& typed, std::string& lit, std::string& error) {
    const std::string v = detail::trim(typed);
    switch (static_cast<char>(std::toupper(static_cast<unsigned char>(t)))) {
        case 'N': case 'F': case 'I': case 'B': case 'Y': {
            if (v.empty()) { lit = "NULL"; return true; }   // blank N over the wire is NULL (2026-12-05)
            static const std::regex num(R"(^-?[0-9]+(\.[0-9]+)?$)");
            if (!std::regex_match(v, num)) { error = uidef::words::tr("'{value}' is not a number.", {{"value", v}}); return false; }
            lit = v; return true;
        }
        case 'D': {
            if (v.empty()) { lit = "NULL"; return true; }
            static const std::regex d8(R"(^([0-9]{4})-?([0-9]{2})-?([0-9]{2})$)");
            std::smatch m;
            if (!std::regex_match(v, m, d8)) { error = uidef::words::tr("'{value}' is not a date (YYYY-MM-DD or YYYYMMDD).", {{"value", v}}); return false; }
            lit = "DATE '" + m[1].str() + "-" + m[2].str() + "-" + m[3].str() + "'";
            return true;
        }
        case 'L': {
            const std::string u = detail::upper(v);
            if (u == "T" || u == "Y" || u == ".T." || u == "TRUE") { lit = "TRUE"; return true; }
            if (u == "F" || u == "N" || u == ".F." || u == "FALSE") { lit = "FALSE"; return true; }
            error = uidef::words::tr("'{value}' is not T or F.", {{"value", v}}); return false;
        }
        case 'C': case 'V': case 'M':
            lit = quoted(typed); return true;
        default:
            error = not_edited(t); return false;
    }
}

// The optimistic test for a cell that read `value` (DQ-0047). Measured on the
// server 2026-12-17 (sqld_smoke): a blank N or D reads NULL over the wire but is
// not IS NULL in SQLSEL, so an empty read is (f IS NULL OR EMPTY(f)); a stored
// C value matches its trimmed text. B (double text), M, T and G are not
// compared: empty, and the edit goes through unchecked as before.
inline std::string still_holds(const std::string& field, char type, const std::string& value) {
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(type)));
    if (t == 'B' || t == 'M' || t == 'T' || t == 'G' || t == 'W') return {};
    if (detail::trim(value).empty()) return "(" + field + " IS NULL OR EMPTY(" + field + "))";
    std::string lit, err;
    if (!to_literal(t, (t == 'C' || t == 'V') ? value : detail::trim(value), lit, err) || lit == "NULL") return {};
    return field + " = " + lit;
}

// Captured engine output for a message box: the index's "[INDEX TRACE]" lines
// (on by default, DOTTALK_INDEX_TRACE) are left out, and trailing newlines.
inline std::string without_trace(const std::string& said) {
    std::string out;
    for (std::size_t at = 0; at < said.size();) {
        const auto end = said.find('\n', at);
        std::string line = said.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? said.size() : end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("[INDEX TRACE]", 0) == 0) continue;
        out += line + "\n";
    }
    while (!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

// A refused INSERT as one sentence for the person filling the form. The engine
// says the reason twice (rolled back, then refused) behind its own prefixes;
// a missing value names the field and then the field again:
//   SQLSEL: INSERT refused -- CUST_NAME: a value is required (CUST_NAME is required).
//   -> Customer name: a value is required.
// Several missing values stand on lines of their own. A value a unique key
// already holds names the field too:
//   ... the write would repeat unique key UK_DEPT (DEPT_ID) = TST, already held by record 11; ...
//   -> Department code: TST is already used by another row. Nothing was written.
// Anything that is not an INSERT refusal comes back as it was said.
inline std::string plain_refusal(const std::string& said, const std::vector<std::string>& fields,
                                 const std::vector<std::string>& captions) {
    static const std::string mark = "INSERT refused -- ", need = ": a value is required";
    static const std::string repeat = "would repeat unique key ", held = ", already held by ";
    if (const auto k = said.rfind(repeat); k != std::string::npos) {
        const auto open = said.find(" (", k + repeat.size()), close = said.find(") = ", k), stop = said.find(held, k);
        if (open < close && close < stop && stop != std::string::npos) {
            std::istringstream names(said.substr(open + 2, close - open - 2));
            std::string name, shown;
            while (std::getline(names, name, ',')) {
                name = detail::trim(name);
                for (std::size_t i = 0; i < fields.size() && i < captions.size(); ++i)
                    if (detail::upper(fields[i]) == detail::upper(name) && !captions[i].empty()) { name = captions[i]; break; }
                shown += (shown.empty() ? "" : ", ") + name;
            }
            return uidef::words::tr("{fields}: {value} is already used by another row. Nothing was written.", {{"fields", shown}, {"value", said.substr(close + 4, stop - close - 4)}});
        }
    }
    const auto at = said.rfind(mark);
    std::string out = at == std::string::npos ? said : said.substr(at + mark.size());
    const std::string up = detail::upper(out);
    // Where each field's own "NAME: a value is required" starts, last one first,
    // so a replacement does not move the ones still to do.
    for (std::size_t p = out.rfind(need); p != std::string::npos; p = p ? out.rfind(need, p - 1) : std::string::npos) {
        const auto sep = p ? out.rfind("; ", p) : std::string::npos;
        std::size_t start = sep == std::string::npos ? 0 : sep + 2;
        const std::string name = up.substr(start, p - start);
        if (name.empty() || name.find(' ') != std::string::npos) continue;
        std::string said_as = out.substr(start, p - start);
        for (std::size_t i = 0; i < fields.size() && i < captions.size(); ++i)
            if (detail::upper(fields[i]) == name && !captions[i].empty()) said_as = captions[i];
        std::size_t stop = p + need.size();
        const std::string echo = " (" + name + " IS REQUIRED)";   // the rule's stock message
        if (up.compare(stop, echo.size(), echo) == 0) stop += echo.size();
        const std::string gap = sep == std::string::npos ? "" : ".\n";
        if (sep != std::string::npos) start = sep;
        out.replace(start, stop - start, gap + uidef::words::tr("{field}: a value is required", {{"field", said_as}}));
    }
    return out;
}

} // namespace uidef::sqllit
