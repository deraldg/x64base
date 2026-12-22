// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_index.cpp
//
// INDEX ON <field|#n> TAG <name> [ASC|DESC] [1INX|2INX]
//   - Default direction: ASC
//   - Default output format: 2INX (matches REINDEX).
//   - Optional direction token selects ASC or DESC.
//   - Optional format token selects 1INX or 2INX.
//
// Notes:
//   - Deleted records are excluded (matches REINDEX).
//   - 2INX uses fixed-length keys (field length), uppercased for character fields,
//     and includes a pos-by-recno table for fast navigation.
//
// Examples:
//   INDEX ON LNAME TAG students
//   INDEX ON LNAME TAG students DESC
//   INDEX ON #2 TAG students ASC 1INX
//   INDEX ON LNAME TAG students DESC 2INX

// @dottalk.usage v1
// owner: DOT|INDEX
// command: INDEX
// category: index
// status: supported
// noargs: usage
// effect: create
// mutates: index-file filesystem order-metadata
// usage-access: INDEX USAGE
// summary:
//   Build an INX index file from the current table using a field key,
//   tag/file name, optional direction, and optional INX format.
//
// usage:
//   INDEX USAGE
//   INDEX ON <field> TAG <name>
//   INDEX ON <field> TAG <name> ASC
//   INDEX ON <field> TAG <name> DESC
//   INDEX ON <field> TAG <name> 1INX
//   INDEX ON <field> TAG <name> 2INX
//   INDEX ON <field> TAG <name> ASC 1INX
//   INDEX ON <field> TAG <name> DESC 2INX
//
// examples:
//   INDEX ON LNAME TAG students
//   INDEX ON LNAME TAG students DESC
//   INDEX ON LNAME TAG students ASC 1INX
//   INDEX ON LNAME TAG students DESC 2INX
//
// notes:
//   INDEX requires an open table except for INDEX USAGE, INDEX HELP, and INDEX question-mark.
//   Deleted records are excluded.
//   Default direction is ASC.
//   Default output format is 2INX, matching REINDEX.
//   Optional direction and format tokens may appear in either order.
//   Field-number tokens are also accepted by the parser, but omitted from mineable usage rows because hash syntax is a source-comment marker.
//   2INX uses fixed-length keys, uppercases character fields, and writes a pos-by-recno table.
//   TAG must name an INX file target; non-.inx extensions are refused.
//   On a true x64 table (owner ruling 2026-12-06) INDEX ON adds the tag to the
//     table's structural CDX, creating it if missing, runs BUILDLMDB and sets
//     the order to that tag; TAG must equal the field name and 1INX/2INX are
//     refused. On the RAM disk it runs REINDEX CDX instead of BUILDLMDB.
//   INDEX writes an index file through the INDEXES path resolver and does not mutate table records.
//   A bare TAG name lands in the INDEXES path slot, NOT beside the table: a SETPATH
//     DBF alone leaves INDEXES where it was, so set SETPATH INDEXES too when the
//     table lives in its own folder (2026-12-21, model-test finding 4: by design,
//     SET INDEX, SET ORDER and the LMDB env all look in the same slot).
//
// risk:
//   reads_table_records: yes
//   writes_index_file: yes
//   overwrites_index_file: depends on output stream/backend behavior for existing target
//   excludes_deleted_records: yes
//   mutates_table_data: no
//   requires_open_table: yes
//   default_format: 2INX
//   default_direction: ASC
//
// related:
//   REINDEX
//   SET INDEX
//   SET ORDER
//   CDX
//   CNX
//

#include "xbase.hpp"
#include "textio.hpp"
#include "cli/command_output.hpp"
#include "cli/path_resolver.hpp"
#include "cli/cmd_setpath.hpp"
#include "cli/index_utils.hpp"          // shared index utilities & abstractions
#include "cli/inx_key.hpp"
#include "help/helpdata_messages.hpp"
#include "cli/order_state.hpp"
#include "cdx/cdx.hpp"
#include "xbase/ramfs.hpp"
#include "xbase_64.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using xbase::DbArea;

// INDEX ON for an x64 table runs these handlers (see index_on_x64_cdx).
void cmd_CDX(xbase::DbArea& area, std::istringstream& args);
void cmd_SETORDER(xbase::DbArea& area, std::istringstream& args);
#if DOTTALK_WITH_INDEX
void cmd_BUILDLMDB(xbase::DbArea& area, std::istringstream& args);
void cmd_REINDEX(xbase::DbArea& area, std::istringstream& args);
#endif

namespace {

// ────────────────────────────────────────────────
// Binary write helpers – placed FIRST so they are visible to write_1inx / write_2inx
// ────────────────────────────────────────────────
void wr_u16(std::ofstream& out, uint16_t v) {
    unsigned char b[2] = {
        static_cast<unsigned char>(v & 0xFF),
        static_cast<unsigned char>((v >> 8) & 0xFF)
    };
    out.write(reinterpret_cast<const char*>(b), 2);
}

void wr_u32(std::ofstream& out, uint32_t v) {
    unsigned char b[4] = {
        static_cast<unsigned char>( v        & 0xFF),
        static_cast<unsigned char>((v >> 8)  & 0xFF),
        static_cast<unsigned char>((v >> 16) & 0xFF),
        static_cast<unsigned char>((v >> 24) & 0xFF)
    };
    out.write(reinterpret_cast<const char*>(b), 4);
}

void wr_i32(std::ofstream& out, int32_t v) {
    wr_u32(out, static_cast<uint32_t>(v));
}

// ────────────────────────────────────────────────
// Parsing & validation helpers
// ────────────────────────────────────────────────

bool parse_fmt_token(const std::string& tok, dottalk::InxFmt& fmt_out) {
    const std::string t = dottalk::canon(tok);
    if (t == "1INX" || t == "1" || t == "V1") { fmt_out = dottalk::InxFmt::V1_1INX; return true; }
    if (t == "2INX" || t == "2" || t == "V2") { fmt_out = dottalk::InxFmt::V2_2INX; return true; }
    return false;
}

// ASC/DESC support added here.
// This keeps direction parsing local to INDEX so the command can be self-contained.
bool parse_dir_token(const std::string& tok, bool& descending_out) {
    const std::string t = dottalk::canon(tok);
    if (t == "ASC" || t == "ASCEND" || t == "ASCENDING") {
        descending_out = false;
        return true;
    }
    if (t == "DESC" || t == "DESCEND" || t == "DESCENDING") {
        descending_out = true;
        return true;
    }
    return false;
}

// Parse:
//   INDEX ON <field|#n> TAG <filename> [ASC|DESC] [1INX|2INX]
//
// Defaults:
//   direction = ASC
//   format    = 2INX
//
// Notes:
//   - Preferred syntax is [ASC|DESC] [1INX|2INX].
//   - For robustness, this parser accepts the two optional tokens in either order,
//     but only one direction token and one format token may appear.
bool parse_args(std::istringstream& in,
                std::string& field,
                std::string& tag,
                bool& descending_out,
                dottalk::InxFmt& fmt_out) {
    descending_out = false;                    // default ASC
    fmt_out = dottalk::InxFmt::V2_2INX;        // default 2INX

    std::string onTok;
    if (!(in >> onTok)) return false;
    if (dottalk::canon(onTok) != "ON") return false;

    if (!(in >> field) || field.empty()) return false;

    std::string tagTok;
    if (!(in >> tagTok)) return false;
    if (dottalk::canon(tagTok) != "TAG") return false;

    if (!(in >> tag) || tag.empty()) return false;

    bool saw_dir = false;
    bool saw_fmt = false;

    std::string opt;
    while (in >> opt) {
        bool parsed = false;

        if (!saw_dir) {
            bool desc_tmp = false;
            if (parse_dir_token(opt, desc_tmp)) {
                descending_out = desc_tmp;
                saw_dir = true;
                parsed = true;
            }
        }

        if (!parsed && !saw_fmt) {
            dottalk::InxFmt fmt_tmp = fmt_out;
            if (parse_fmt_token(opt, fmt_tmp)) {
                fmt_out = fmt_tmp;
                saw_fmt = true;
                parsed = true;
            }
        }

        if (!parsed) {
            return false;
        }
    }

    return true;
}

bool tag_token_allowed(const std::string& tagTok) {
    fs::path p(tagTok);
    if (p.is_absolute()) return true;
    if (!p.has_parent_path()) return true;  // bare name is fine

    auto it = p.begin();
    if (it == p.end()) return false;
    const std::string first = dottalk::lower_copy(it->string());
    return (first == "dbf" || first == "indexes");
}

// ────────────────────────────────────────────────
// Index file writers
// ────────────────────────────────────────────────

bool write_1inx(const fs::path& outPath, const std::string& exprTok, const std::vector<dottalk::Entry>& ents) {
    std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
    if (!out) return false;

    out.write("1INX", 4);
    wr_u16(out, 1);
    wr_u16(out, static_cast<uint16_t>(exprTok.size()));
    out.write(exprTok.data(), static_cast<std::streamsize>(exprTok.size()));
    wr_u32(out, static_cast<uint32_t>(ents.size()));
    for (const auto& e : ents) {
        const uint16_t klen = static_cast<uint16_t>(std::min<std::size_t>(e.key.size(), 0xFFFFu));
        wr_u16(out, klen);
        out.write(e.key.data(), klen);
        wr_u32(out, e.recno);
    }
    out.flush();
    return true;
}

bool write_2inx(const fs::path& outPath,
                const std::string& exprTok,
                uint16_t version,
                uint16_t keylen,
                int32_t recCountSnapshot,
                const std::vector<dottalk::Entry>& ents) {
    std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
    if (!out) return false;

    // Build pos-by-recno table: int32[recCount+1]
    std::vector<int32_t> pos_by_recno(static_cast<std::size_t>(recCountSnapshot) + 1u, -1);
    for (uint32_t i = 0; i < static_cast<uint32_t>(ents.size()); ++i) {
        const uint32_t rn = ents[i].recno;
        if (rn <= static_cast<uint32_t>(recCountSnapshot)) {
            pos_by_recno[rn] = static_cast<int32_t>(i);
        }
    }

    out.write("2INX", 4);
    wr_u16(out, version);   // inxkey::version_for: 3, or 4 over a T field
    wr_u16(out, keylen);
    wr_u16(out, static_cast<uint16_t>(exprTok.size()));
    out.write(exprTok.data(), static_cast<std::streamsize>(exprTok.size()));
    wr_u32(out, static_cast<uint32_t>(ents.size()));
    wr_u32(out, static_cast<uint32_t>(recCountSnapshot));

    for (const auto& e : ents) {
        out.write(e.key.data(), static_cast<std::streamsize>(e.key.size()));
        wr_u32(out, e.recno);
    }
    for (std::size_t i = 0; i < pos_by_recno.size(); ++i) {
        wr_i32(out, pos_by_recno[i]);
    }

    out.flush();
    return true;
}


static std::string trim_local(std::string s) {
    auto issp = [](unsigned char c){ return std::isspace(c)!=0; };
    while (!s.empty() && issp(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && issp(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

static bool is_index_usage_request(const std::string& raw) {
    std::string t = dottalk::canon(trim_local(raw));

    // Some command paths pass the whole raw command line ("INDEX USAGE")
    // instead of only the command tail ("USAGE").  Accept both.
    if (t.rfind("INDEX ", 0) == 0) {
        t = dottalk::canon(trim_local(t.substr(6)));
    }

    return t.empty() || t == "USAGE" || t == "HELP" || t == "?";
}

static void print_index_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::IndexUsageText);
}

// ────────────────────────────────────────────────
// INDEX ON for a true x64 table -> the structural CDX
// ────────────────────────────────────────────────
//
// Owner ruling 2026-12-06 (option A, the dBASE/VFP practice): on an x64 table
// `INDEX ON <field> TAG <t>` adds the tag to the table's structural CDX,
// creating the container when it is missing, builds it, and makes it the
// controlling order -- as VFP's INDEX ON ... TAG does.
//
// WHY. Until then INDEX ON wrote <t>.inx on every flavor, and an x64 table
// refuses an INX (SetIndexV64RequiresCdxText), so the user was left with a file
// nothing would attach: SET INDEX TO t.inx refused, SET ORDER TO TAG t looked
// for <table>.cdx, and the only working route was four other commands
// (user-manual proof run 2026-12-06).
//
// HOW. This runs EXACTLY those four commands, through their own handlers, so
// there is one tested path and not a second implementation of it:
//   CDX CREATE (only when the container is missing) -> CDX ADDTAG <field>
//   (only when the tag is missing) -> BUILDLMDB YES -> SET ORDER TO TAG <field>.
// cmd_reindex.cpp calls cmd_BUILDLMDB the same way.
//
// IN RAM (DQ-0253). LMDB must map a real file, so BUILDLMDB cannot build a
// container on the RAM disk. REINDEX CDX already builds one there with the
// native CDX-V64 backend, so a RAM container takes that step instead.
//
// LIMITS, refused rather than guessed: a CDX tag here IS a field name
// (cmd_cdx.cpp ADDTAG), so TAG <t> must name the indexed field; 1INX/2INX are
// INX formats and mean nothing to a CDX.
static bool is_x64_cdx_area(const DbArea& A) {
    return A.versionByte() == xbase::DBF_VERSION_64 ||
           A.kind() == xbase::AreaKind::V128;
}

static bool cdx_path_exists(const fs::path& p) {
    if (xbase::ramfs::is_virtual(p.string())) return xbase::ramfs::exists(p.string());
    std::error_code ec;
    return fs::exists(p, ec);
}

// The same container cmd_cdx.cpp default_cdx_path() picks, so the existence
// test here and CDX CREATE/ADDTAG below name one file.
static fs::path structural_cdx_path(DbArea& A) {
    if (orderstate::hasOrder(A) && orderstate::isCdx(A)) {
        const std::string active = orderstate::orderName(A);
        if (!active.empty()) return fs::path(active);
    }
    std::string stem = A.dbfBasename();
    if (stem.empty()) stem = A.logicalName();
    if (stem.empty()) stem = fs::path(A.name()).stem().string();
    if (stem.empty()) stem = "table";
    fs::path p = dottalk::paths::resolve_index(stem);
    if (!p.has_extension()) p.replace_extension(".cdx");
    return p;
}

static bool cdx_has_tag(const fs::path& p, const std::string& tagU) {
    cdxfile::CDXHandle* h = nullptr;
    if (!cdxfile::open(p.string(), h)) return false;
    std::vector<cdxfile::TagInfo> tags;
    const bool ok = cdxfile::read_tagdir(h, tags);
    cdxfile::close(h);
    if (!ok) return false;
    for (const auto& t : tags) {
        if (dottalk::canon(t.name) == tagU) return true;
    }
    return false;
}

static bool index_on_x64_cdx(DbArea& A,
                             const std::string& fieldName,
                             const std::string& tag,
                             bool descending,
                             const std::string& raw_args)
{
    const std::string fieldU = dottalk::canon(fieldName);

    if (dottalk::canon(tag) != fieldU) {
        cli::cmdout::print_line(
            "INDEX: on an x64 table the index is a CDX tag, and a CDX tag is named after its field.");
        cli::cmdout::print_line("  Use: INDEX ON " + fieldU + " TAG " + fieldU + (descending ? " DESC" : ""));
        return false;
    }
    {
        std::istringstream probe(raw_args);
        for (std::string t; probe >> t; ) {
            const std::string u = dottalk::canon(t);
            if (u == "1INX" || u == "2INX") {
                cli::cmdout::print_line(
                    "INDEX: " + u + " is an INX file format; an x64 table indexes into its CDX. Drop " + u + ".");
                return false;
            }
        }
    }

#if DOTTALK_WITH_INDEX
    cli::cmdout::print_line("INDEX: x64 table -- adding tag " + fieldU + " to the structural CDX.");

    const fs::path cdx = structural_cdx_path(A);
    if (!cdx_path_exists(cdx)) {
        std::istringstream s("CREATE");
        cmd_CDX(A, s);
        if (!cdx_path_exists(cdx)) return false;   // CDX CREATE printed why
    }
    if (!cdx_has_tag(cdx, fieldU)) {
        std::istringstream s("ADDTAG " + fieldU);
        cmd_CDX(A, s);
        if (!cdx_has_tag(cdx, fieldU)) return false;   // ADDTAG printed why
    }
    if (xbase::ramfs::is_virtual(cdx.string())) {
        std::istringstream s("CDX");
        cmd_REINDEX(A, s);
    } else {
        std::istringstream s("YES");
        cmd_BUILDLMDB(A, s);
    }
    {
        std::istringstream s("TO TAG " + fieldU + (descending ? " DESC" : ""));
        cmd_SETORDER(A, s);
    }
    return orderstate::hasOrder(A) && orderstate::isCdx(A) &&
           dottalk::canon(orderstate::activeTag(A)) == fieldU;
#else
    (void)cdx_has_tag; (void)cdx_path_exists; (void)structural_cdx_path;
    cli::cmdout::print_line(
        "INDEX: x64 tables index through a CDX, and this build has no LMDB index support.");
    return false;
#endif
}

} // anonymous namespace

void cmd_INDEX(DbArea& A, std::istringstream& in)
{
    const std::string raw_args = in.str();
    if (is_index_usage_request(raw_args)) {
        print_index_usage();
        return;
    }

    if (!A.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::NoOpenTable);
        return;
    }

    // INDEX STATUS reports the controlling order -- the same report a bare
    // SET ORDER prints. It used to fall through to the ON parser and print
    // the INDEX ON usage block (user-manual proof run 2026-12-06).
    {
        std::istringstream probe(raw_args);
        std::string first;
        probe >> first;
        if (dottalk::canon(first) == "INDEX") probe >> first;
        if (dottalk::canon(first) == "STATUS") {
            std::istringstream none;
            cmd_SETORDER(A, none);
            return;
        }
    }

    std::string fieldTok, tag;
    bool descending = false;                          // ASC default
    dottalk::InxFmt fmt = dottalk::InxFmt::V2_2INX;  // 2INX default

    if (!parse_args(in, fieldTok, tag, descending, fmt)) {
        print_index_usage();
        return;
    }

    // If you later want INDEX with no explicit ASC/DESC token to inherit the
    // current global/session ASCEND/DESCEND mode, this is the place to do it.
    //
    // Example future hook:
    //   if (!explicit_dir_supplied) descending = current_session_descending();
    //
    // Right now, the command default is self-contained:
    //   no direction token => ASC

    if (!tag_token_allowed(tag)) {
        cli::cmdout::print_prefixed_message(
            "INDEX", dottalk::helpdata::MessageId::IndexInvalidTagPathText,
            {{"tag", tag}});
        cli::cmdout::print_message(dottalk::helpdata::MessageId::IndexUseBareNameHintText);
        cli::cmdout::print_line("  TAG indexes/students   or   TAG dbf/students");
        return;
    }

    const int fldIdx = dottalk::resolve_field_index(A, fieldTok);
    if (fldIdx < 1) {
        cli::cmdout::print_prefixed_message(
            "INDEX", dottalk::helpdata::MessageId::IndexUnknownFieldText,
            {{"field", fieldTok}});
        cli::cmdout::print_message(dottalk::helpdata::MessageId::IndexAvailableFieldsTitle);
        const auto& Fs = A.fields();
        for (std::size_t i = 0; i < Fs.size(); ++i) {
            cli::cmdout::print_line("  " + Fs[i].name);
        }
        cli::cmdout::print_message(dottalk::helpdata::MessageId::IndexTipFieldNumberText);
        return;
    }

    // x64 tables index through the structural CDX (owner ruling 2026-12-06,
    // option A). See index_on_x64_cdx above.
    if (is_x64_cdx_area(A)) {
        const std::string fieldName = A.fields()[static_cast<std::size_t>(fldIdx - 1)].name;
        (void)index_on_x64_cdx(A, fieldName, tag, descending, raw_args);
        return;
    }

    uint16_t keylen = 0;
    char ftype = 0;
    std::vector<dottalk::Entry> ents = dottalk::create_sorted_entries(
        A, fldIdx, fmt, keylen, ftype
        // sorter defaults to std_sort_algo
    );

    // ASC/DESC support added here.
    // create_sorted_entries() returns ascending order, so DESC is applied by reversal.
    // This keeps the shared entry-builder simple and makes DESC a command-level choice.
    if (descending) {
        std::reverse(ents.begin(), ents.end());
    }

    fs::path outPath = dottalk::paths::resolve_index(tag);
    outPath = dottalk::paths::ensure_ext(outPath, ".inx");

    if (outPath.has_extension() && dottalk::lower_copy(outPath.extension().string()) != ".inx") {
        cli::cmdout::print_prefixed_message(
            "INDEX", dottalk::helpdata::MessageId::IndexTagMustNameInxText);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::IndexGotPathText,
            {{"path", outPath.string()}});
        return;
    }

    const std::string exprTok = fieldTok; // store original token (e.g. "LNAME" or "#2")
    const int32_t recSnap = A.recCount();

    // DQ-0076: a fresh clone has no indexes/sandbox folder, and the file cannot
    // be opened until something makes it. A folder that cannot be made shows as
    // the "cannot write file" message below.
    if (outPath.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(outPath.parent_path(), ec);
    }

    bool ok = false;
    if (fmt == dottalk::InxFmt::V1_1INX) {
        ok = write_1inx(outPath, exprTok, ents);
    } else {
        ok = write_2inx(outPath, exprTok,
                        dottalk::inxkey::version_for(A.fields()[static_cast<std::size_t>(fldIdx - 1)]),
                        keylen, recSnap, ents);
    }

    if (!ok) {
        cli::cmdout::print_prefixed_message(
            "INDEX", dottalk::helpdata::MessageId::IndexCannotWriteFileText,
            {{"path", outPath.string()}});
        return;
    }

    cli::cmdout::print_prefixed_message(
        "INDEX",
        dottalk::helpdata::MessageId::IndexWrittenText,
        {
            {"file", outPath.filename().string()},
            {"format", (fmt == dottalk::InxFmt::V1_1INX ? "1INX" : "2INX")},
            {"expr", fieldTok},
            {"direction", (descending ? "DESC" : "ASC")}
        });
}
