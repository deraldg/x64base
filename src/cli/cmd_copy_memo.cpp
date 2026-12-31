// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the COPY MEMO body (called by cmd_COPY; usage contract in cmd_copy.cpp) and the APPEND MEMO body (called by cmd_APPEND; usage contract in cmd_append.cpp)
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental

// COPY MEMO <field> TO <file> [RAW] [OVERWRITE]   (current record)
//
// Owner ruling G-d, 2026-12-04; design in
// docs/maintenance/GENERAL_FIELD_FPT_READS_SCOPING_V1.md section 8b.
// FoxPro/VFP tables with an .fpt only, this step:
//   M  -> the memo bytes as stored
//   W  -> the blob's bytes as stored (DQ-0242)
//   G  -> the file inside the OLE object: PBrush -> BMP, Package -> the
//         original file; any other class refuses and names it
//   RAW -> the stored block exactly (G, P, M or W)
// Refuses an existing target unless OVERWRITE, as COPY FILE does. Writes the
// target only; never the table or the .fpt.
//
// x64 BLOB (W) fields, DQ-0084 phase B1 (ruling B-j, 2026-12-18 PT):
//   COPY MEMO <blob> TO <file> [OVERWRITE]
//       writes the BLOB's bytes exactly. The empty BLOB writes a 0-byte
//       file; a NULL BLOB writes nothing and says so (B-g: NULL is not the
//       empty BLOB). RAW means nothing more for a BLOB: its stored value is
//       already the bytes. Reports the byte count and the SHA-256.
//   APPEND MEMO <blob> FROM <file> [OVERWRITE]
//       the pair. As in VFP, the file's bytes go on the END of the current
//       value; OVERWRITE replaces it. The new value is a new Binary object in
//       the table's .dtx (copy-on-write, the old version is tombstoned by the
//       store), and the slot is written through xbase::cli::replaceFieldStored,
//       the same funnel REPLACE uses -- locks, TABLE buffering, the journal
//       note, the rules gate. Refused above SET BLOBMAX (xbase/x64_blob_limits
//       .hpp). A NULL BLOB takes the bytes and is no longer NULL; an empty file
//       with OVERWRITE leaves the EMPTY BLOB, not NULL.
//   x64 text memos (M) and FoxPro/VFP tables are refused by both in this
//   step: an x64 M takes REPLACE, and FoxPro memo writes are lane AIF-180.

#include "cli/cmd_copy_memo.hpp"

#include "cli/command_output.hpp"
#include "cli/memo_field_store.hpp"
#include "cli/null_display.hpp"
#include "memo/memo_text_strict.hpp"
#include "security/token_crypto.hpp"   // sha256_hex, as DDL SEED reports a source
#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase_cli.hpp"
#include "xbase/x64_blob_limits.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "xbase/fpt_reader.hpp"
#include "xbase/ole_unwrap.hpp"
#include "xbase_field_getters.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

std::string up(std::string s) {
    for (auto& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

void say(const std::string& detail) {
    ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopyDetailText,
                                 {{"detail", "COPY MEMO: " + detail}});
}

using dottalk::helpdata::MessageId;

void say_append(MessageId id, const std::unordered_map<std::string, std::string>& vars = {}) {
    ::cli::cmdout::print_prefixed_message("APPEND MEMO", id, vars);
}

std::string append_size(std::uint64_t n) {
    return ::cli::cmdout::message_text(n == 1 ? MessageId::AppendMemoByte : MessageId::AppendMemoBytes,
        {{"count", std::to_string(n)}});
}

std::string blob_limit_text(std::uint64_t size, std::uint64_t limit) {
    return ::cli::cmdout::message_text(MessageId::AppendMemoLimit,
        {{"size", append_size(size)}, {"limit", append_size(limit)}});
}

std::string bytes_word(std::uint64_t n) {
    return std::to_string(n) + (n == 1 ? " byte" : " bytes");
}

dottalk::memo::MemoStore* blob_store(xbase::DbArea& a) {
    return dottalk::cli::memo_field_store::memo_store_for_area(a);
}

// The BLOB's current bytes. False (reason filled) when the store cannot
// answer. A NULL cell is reported through *is_null and reads as empty.
bool current_blob_bytes(xbase::DbArea& a, int field1, std::string& out,
                        bool* is_null, std::string& reason) {
    out.clear();
    reason.clear();
    const bool nul = ::cli::nulldisp::is_null_cell(a, field1);
    if (is_null) *is_null = nul;
    if (nul) return true;
    return dottalk::memo::read_blob_strict_by_id(
               blob_store(a), xbase::parse_u64_or_zero(a.get(field1)), out, reason) ==
           dottalk::memo::StrictBlobAnswer::Bytes;
}

void copy_blob(xbase::DbArea& a, int field1, const std::string& name,
               const std::filesystem::path& dst, bool overwrite) {
    bool is_null = false;
    std::string bytes, why;
    if (!current_blob_bytes(a, field1, bytes, &is_null, why)) {
        say("refused: " + why);
        return;
    }
    if (is_null) {
        say("field '" + name + "' is NULL in this record; nothing written");
        return;
    }
    std::error_code ec;
    if (std::filesystem::exists(dst, ec) && !overwrite) {
        say("destination exists (use OVERWRITE): " + dst.string());
        return;
    }
    if (dst.has_parent_path()) std::filesystem::create_directories(dst.parent_path(), ec);
    std::ofstream o(dst, std::ios::binary | std::ios::trunc);
    o.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    o.close();
    if (!o) { say("could not write " + dst.string()); return; }
    say("wrote " + bytes_word(bytes.size()) + ", BLOB " + name + " (sha256 " +
        dottalk::security::sha256_hex(bytes) + "), to " + dst.string());
}

} // namespace

namespace cli {

void copy_memo(xbase::DbArea& a, const std::vector<std::string>& tok, bool overwrite)
{
    // tok = MEMO <field> TO <file> [RAW]
    bool raw = false;
    std::vector<std::string> t;
    for (const auto& s : tok) {
        if (up(s) == "RAW") raw = true;
        else t.push_back(s);
    }
    if (t.size() != 4 || up(t[2]) != "TO") {
        say("usage: COPY MEMO <field> TO <file> [RAW] [OVERWRITE]");
        return;
    }
    if (!a.isOpen()) { say("no table is open"); return; }
    if (a.recno64() == 0 || a.recno64() > a.recCount64()) {
        say("no current record");
        return;
    }
    const int idx0 = xfg::resolve_field_index_std(a, t[1]);
    if (idx0 < 0) { say("unknown field '" + t[1] + "'"); return; }
    const auto& f = a.fields().at(static_cast<std::size_t>(idx0));

    if (a.versionByte() == xbase::DBF_VERSION_64) {
        if (xbase::is_x64_blob_field(a, idx0 + 1)) {
            copy_blob(a, idx0 + 1, f.name, t[3], overwrite);
            return;
        }
        say("x64 text memos are not supported yet; COPY MEMO reads x64 BLOB (W) fields and FoxPro/VFP .fpt memos");
        return;
    }
    const char type = char(std::toupper(static_cast<unsigned char>(f.type)));
    if (type != 'M' && type != 'W' && type != 'G' && type != 'P') {
        say("field '" + f.name + "' is not a memo, Blob, General or Picture field");
        return;
    }
    if (type == 'P' && !raw) {
        say("Picture fields copy only with RAW");
        return;
    }
    if (a.memoKind() != xbase::DbArea::MemoKind::FPT) {
        say("no FoxPro/VFP .fpt memo file beside the table");
        return;
    }

    const auto r = xbase::fpt::read_memo(a.memoPath(), type, f.length, a.get(idx0 + 1));
    if (r.status == xbase::fpt::ReadStatus::Error) { say("refused: " + r.error); return; }
    if (r.status == xbase::fpt::ReadStatus::Null) {
        say("field '" + f.name + "' is empty in this record; nothing written");
        return;
    }

    std::string out = r.bytes;
    std::string what = raw ? "stored block" : (type == 'M' ? "memo text" : type == 'W' ? "blob" : "");
    if (type == 'G' && !raw) {
        const auto u = xbase::ole::unwrap_general(r.bytes);
        if (!u.ok) { say("refused: " + u.error); return; }
        out = u.bytes;
        what = u.kind + " from " + u.class_name +
               (u.file_name.empty() ? std::string() : " (" + u.file_name + ")");
    }

    const std::filesystem::path dst = t[3];
    std::error_code ec;
    if (std::filesystem::exists(dst, ec) && !overwrite) {
        say("destination exists (use OVERWRITE): " + dst.string());
        return;
    }
    if (dst.has_parent_path()) std::filesystem::create_directories(dst.parent_path(), ec);
    std::ofstream o(dst, std::ios::binary | std::ios::trunc);
    o.write(out.data(), static_cast<std::streamsize>(out.size()));
    o.close();
    if (!o) { say("could not write " + dst.string()); return; }
    say("wrote " + std::to_string(out.size()) + " bytes, " + what + ", to " + dst.string());
}

// DQ-0084 B2b: the one place BLOB bytes become a stored object for a W slot
// (APPEND MEMO and REPLACE <blob> WITH <blob value>). The slot's live object,
// if any, is the copy-on-write parent; a blank, NULL or never-written slot
// starts fresh. `stored_out` is the slot text: "" for the empty BLOB (object
// id 0), else the new id. SET BLOBMAX is checked here.
bool blob_object_for_bytes(xbase::DbArea& a, int field1, const std::string& bytes,
                           std::string& stored_out, std::string& err_out)
{
    stored_out.clear();
    err_out.clear();
    const std::uint64_t limit = xbase::x64_blob_max_bytes();
    if (static_cast<std::uint64_t>(bytes.size()) > limit) {
        err_out = blob_limit_text(bytes.size(), limit);
        return false;
    }
    std::uint64_t old_id = xbase::parse_u64_or_zero(a.get(field1));
    if (::cli::nulldisp::is_null_cell(a, field1)) old_id = 0;
    std::string why;
    switch (dottalk::memo::store_blob_bytes(blob_store(a), old_id, bytes, limit, stored_out, why)) {
        case dottalk::memo::BlobStoreAnswer::Stored: return true;
        case dottalk::memo::BlobStoreAnswer::OverLimit: break;   // checked above
        case dottalk::memo::BlobStoreAnswer::NoStore:
        case dottalk::memo::BlobStoreAnswer::WriteFailed: err_out = why; return false;
    }
    err_out = ::cli::cmdout::message_text(MessageId::AppendMemoStoreFailed);
    return false;
}

void append_memo(xbase::DbArea& a, const std::vector<std::string>& tok)
{
    // tok = MEMO <field> FROM <file> [OVERWRITE]
    bool overwrite = false;
    std::vector<std::string> t;
    for (const auto& s : tok) {
        if (up(s) == "OVERWRITE") overwrite = true;
        else t.push_back(s);
    }
    if (t.size() != 4 || up(t[2]) != "FROM") {
        say_append(MessageId::AppendMemoUsage);
        return;
    }
    if (!a.isOpen()) {
        say_append(MessageId::AppendMemoNoTable);
        return;
    }
    if (a.recno64() == 0 || a.recno64() > a.recCount64()) {
        say_append(MessageId::AppendMemoNoRecord);
        return;
    }
    const int idx0 = xfg::resolve_field_index_std(a, t[1]);
    if (idx0 < 0) {
        say_append(MessageId::AppendMemoUnknownField, {{"field", t[1]}});
        return;
    }
    const int field1 = idx0 + 1;
    const std::string name = a.fields().at(static_cast<std::size_t>(idx0)).name;

    if (a.versionByte() != xbase::DBF_VERSION_64) {
        say_append(MessageId::AppendMemoUnsupported);
        return;
    }
    if (!xbase::is_x64_blob_field(a, field1)) {
        say_append(MessageId::AppendMemoWrongField, {{"field", name}});
        return;
    }
    auto* store = blob_store(a);
    if (!store) {
        say_append(MessageId::AppendMemoNoStore);
        return;
    }

    const std::filesystem::path src = t[3];
    std::error_code ec;
    if (!std::filesystem::is_regular_file(src, ec)) {
        say_append(MessageId::AppendMemoMissing, {{"path", src.string()}});
        return;
    }
    const std::uintmax_t file_bytes = std::filesystem::file_size(src, ec);
    if (ec) {
        say_append(MessageId::AppendMemoSize, {{"path", src.string()}});
        return;
    }

    std::string bytes;
    if (!overwrite) {
        std::string why;
        if (!current_blob_bytes(a, field1, bytes, nullptr, why)) {
            say_append(MessageId::AppendMemoRefused, {{"detail", why}});
            return;
        }
    }
    const std::uint64_t limit = xbase::x64_blob_max_bytes();
    const std::uint64_t total = static_cast<std::uint64_t>(bytes.size()) +
                                static_cast<std::uint64_t>(file_bytes);
    if (total > limit) {
        say_append(MessageId::AppendMemoRefused, {{"detail", blob_limit_text(total, limit)}});
        return;
    }

    {
        std::ifstream in(src, std::ios::binary);
        if (!in) {
            say_append(MessageId::AppendMemoOpen, {{"path", src.string()}});
            return;
        }
        const std::size_t base = bytes.size();
        bytes.resize(base + static_cast<std::size_t>(file_bytes));
        if (file_bytes > 0)
            in.read(bytes.data() + base, static_cast<std::streamsize>(file_bytes));
        if (static_cast<std::uintmax_t>(in.gcount()) != file_bytes && file_bytes > 0) {
            say_append(MessageId::AppendMemoRead, {{"path", src.string()}});
            return;
        }
    }

    std::string stored;   // "" = the empty BLOB (object id 0)
    {
        std::string err;
        if (!blob_object_for_bytes(a, field1, bytes, stored, err)) {
            say_append(MessageId::AppendMemoRefused, {{"detail", err}});
            return;
        }
    }

    std::string werr;
    bool ok = false;
    try {
        ok = xbase::cli::replaceFieldStored(a, field1, stored, &werr);
    } catch (const std::exception& e) {
        werr = e.what();
        ok = false;
    }
    if (!ok) {
        say_append(MessageId::AppendMemoWrite,
            {{"detail", werr.empty() ? ::cli::cmdout::message_text(MessageId::AppendMemoWriteFailed) : werr}});
        return;
    }
    say_append(MessageId::AppendMemoStored,
        {{"size", append_size(bytes.size())}, {"field", name}, {"recno", std::to_string(a.recno64())},
         {"hash", dottalk::security::sha256_hex(bytes)}, {"detail", werr.empty() ? "" : "; " + werr}});
}

} // namespace cli
