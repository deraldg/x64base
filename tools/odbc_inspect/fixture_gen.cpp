// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: ODBC inspection harness fixture generator
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
//
// Writes the disposable X64 tables the ODBC inspection probe matrix reads.
// Usage: odbc_inspect_fixture <empty-output-dir>
//        odbc_inspect_fixture --cnx-order <table.dbf> <index.cnx> <TAG> <FIELD>
//        odbc_inspect_fixture --crash-write <data-root> <sql>
//          (WM-9) one autocommit write through the driver's session layer,
//          read-write. With X64BASE_ODBC_TEST_CRASH_AT set it dies at that
//          point (exit 86); if it returns, prints "SURVIVED" and exits 0.
//          (WM-8b) --cnx-order prints FIELD's values in TAG's order as read from the CNX
//          file: "ORDER v1,v2,...", or "DIRTY" when the container's dirty mark
//          is set (an interrupted save; an opener rebuilds it, so the order
//          read here would not be the one the writer left).
// One line per table on stdout: "OK <table>" or "SKIP <table>: <reason>".
// A type the engine cannot create or write is SKIPPED, never fatal, so the
// matrix reports it as a missing fixture instead of hiding every other probe.
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "memo/memostore.hpp"
#include "cnx/cnx.hpp"
#include "xindex/attach.hpp"
#include "xindex/index_manager.hpp"
#include "session/session.hpp"
#include <sstream>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using xbase::dbf_create::FieldSpec;
using Row = std::vector<std::string>;  // "\x01" marks a stored NULL

static const std::string kNull = "\x01";

// --keyed (AIF-196 step 5): the SQL server writes only a table with a declared
// primary key (XWP 7.11), so each x64 table without one gets a last field ROW_KEY,
// numbered 1, 2, 3 and stamped PRIMARY. The other fields and the rows are the same.
static bool g_keyed = false;

// primary: 1-based field to stamp as the table's durable PRIMARY key, 0 = none.
static bool make(const fs::path& dir, const std::string& name, std::vector<FieldSpec> fields,
                 std::vector<Row> rows, int primary = 0,
                 xbase::dbf_create::Flavor flavor = xbase::dbf_create::Flavor::X64) {
    if (g_keyed && !primary && flavor == xbase::dbf_create::Flavor::X64) {
        for (std::size_t i = 0; i < rows.size(); ++i) {
            rows[i].resize(fields.size());
            rows[i].push_back(std::to_string(i + 1));
        }
        fields.push_back({"ROW_KEY", 'N', 10, 0});
        primary = static_cast<int>(fields.size());
    }
    std::string error;
    const auto path = (dir / (name + ".dbf")).string();
    try {
        if (!xbase::dbf_create::create_dbf(path, fields, flavor, error)) {
            std::cout << "SKIP " << name << ": create failed: " << error << "\n";
            return false;
        }
        xbase::DbArea a;
        a.open(path);
        dottalk::memo::MemoStore memo;
        for (const auto& row : rows) {
            if (!a.appendBlank()) throw std::runtime_error("appendBlank");
            for (int i = 0; i < static_cast<int>(row.size()); ++i) {
                if (row[i] == kNull) { if (!a.setFieldNull(i + 1)) throw std::runtime_error("setFieldNull " + fields[i].name); }
                else if (fields[i].type=='M' && !row[i].empty()) {
                    if(!memo.is_open() && !memo.open((dir/(name+".dtx")).string(),dottalk::memo::OpenMode::TruncateAndCreate).ok)
                        throw std::runtime_error("memo sidecar create");
                    const auto id=memo.put_text_id(row[i]);
                    std::string check;
                    if(!id || !memo.get_text_id(id,check) || check!=row[i] || !a.set(i+1,std::to_string(id)))
                        throw std::runtime_error("memo payload readback/reference");
                }
                else if (fields[i].type=='W' && !row[i].empty()) {
                    // DQ-0084: a native BLOB value is a Binary DTX object.
                    if(!memo.is_open() && !memo.open((dir/(name+".dtx")).string(),dottalk::memo::OpenMode::TruncateAndCreate).ok)
                        throw std::runtime_error("memo sidecar create");
                    std::uint64_t id=0;
                    std::string check;
                    dottalk::memo::MemoPayloadKind kind=dottalk::memo::MemoPayloadKind::Unknown;
                    if(!memo.update_binary_id(0,row[i],id,nullptr) || !id ||
                       !memo.get_payload_id(id,check,&kind) || check!=row[i] ||
                       kind!=dottalk::memo::MemoPayloadKind::Binary || !a.set(i+1,std::to_string(id)))
                        throw std::runtime_error("blob payload readback/reference");
                }
                else if (!row[i].empty() && !a.set(i + 1, row[i])) throw std::runtime_error("set " + fields[i].name);
            }
            if (!a.writeCurrent()) throw std::runtime_error("writeCurrent");
        }
        std::string perr;
        if (primary && !a.setFieldPrimaryDurable(primary, true, &perr)) throw std::runtime_error("primary: " + perr);
        a.close();
    } catch (const std::exception& e) {
        std::cout << "SKIP " << name << ": write failed: " << e.what() << "\n";
        return false;
    }
    std::cout << "OK " << name << "\n";
    return true;
}

// D7 (ODBC-018). No engine path writes a binary memo, so make() writes the
// payload as ordinary DTX text; this then sets the VFP binary flag (0x04) on
// the NOTES descriptor and flips the table's only DTX object to Binary.
static void mark_binary_memo(const fs::path& dir, const std::string& name) {
    try {
        const auto dbf = dir / (name + ".dbf");
        std::string bytes;
        { std::ifstream in(dbf, std::ios::binary); bytes.assign(std::istreambuf_iterator<char>(in), {}); }
        const auto at = bytes.find(std::string("NOTES") + '\0', 32);
        if (at == std::string::npos) throw std::runtime_error("NOTES descriptor");
        auto patch = [](const fs::path& p, std::size_t offset, unsigned char value) {
            std::fstream f(p, std::ios::in | std::ios::out | std::ios::binary);
            f.seekp(static_cast<std::streamoff>(offset)); f.put(static_cast<char>(value));
            if (!f) throw std::runtime_error("patch " + p.filename().string());
        };
        patch(dbf, at + 18, static_cast<unsigned char>(bytes[at + 18] | 0x04));
        patch(dir / (name + ".dtx"), dottalk::memo::dtx::kHeaderBytes + 6,
              static_cast<unsigned char>(dottalk::memo::dtx::PayloadKind::Binary));
        xbase::DbArea a; a.open(dbf.string(), xbase::DbArea::OpenMode::ReadOnly);
        dottalk::memo::MemoStore memo;
        if (a.fieldExtras().size() < 2 || !a.fieldExtras()[1].binary ||
            !memo.open_read_only((dir / (name + ".dtx")).string()).ok ||
            memo.stat(memo.ref_from_object_id(1)).kind != dottalk::memo::MemoPayloadKind::Binary)
            throw std::runtime_error("binary readback");
        std::cout << "OK " << name << " binary\n";
    } catch (const std::exception& e) {
        std::cout << "SKIP " << name << ": binary marking failed: " << e.what() << "\n";
        std::error_code ec; fs::remove(dir / (name + ".dbf"), ec);
    }
}

// WM-7c (s10): a table left with a table-buffer journal beside it, as a
// crash would leave one. `body` follows the header; the shapes are the ones
// src/tests/test_journal_version_gate.cpp forges. NAME is field 2, C(10).
static void with_journal(const fs::path& dir, const std::string& name, const std::string& header,
                         const std::string& body) {
    if (!make(dir, name, {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}}, {{"1", "before"}})) return;
    std::ofstream out(dir / (name + ".dbf.tbj"), std::ios::binary);
    out << header << "\n" << body;
    std::cout << (out ? "OK " : "SKIP ") << name << " journal\n";
}
static std::string hex_of(const std::string& raw) {
    static const char* const H = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : raw) { out.push_back(H[(c >> 4) & 0xF]); out.push_back(H[c & 0xF]); }
    return out;
}

// WM-8b (s7.3): a table with a CNX beside it, tags NAME and ID, built the
// way the CLI's CNX CREATE / ADDTAG / REBUILD builds one.
static void with_cnx(const fs::path& dir, const std::string& name) {
    if (!make(dir, name, {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}},
              {{"1", "delta"}, {"2", "alpha"}, {"3", "charlie"}})) return;
    const std::string cnx = (dir / (name + ".cnx")).string();
    bool ok = false;
    std::ostringstream quiet;   // the CNX code reports on stdout, for the CLI
    std::streambuf* prior = std::cout.rdbuf(quiet.rdbuf());
    try {
        cnxfile::CNXHandle* h = nullptr;
        if (cnxfile::open(cnx, h) && h) {
            ok = cnxfile::add_tag(h, "NAME") && cnxfile::add_tag(h, "ID");
            cnxfile::close(h);
        }
        if (ok) {
            xbase::DbArea a;
            a.open((dir / (name + ".dbf")).string());
            auto& im = xindex::ensure_manager(a);
            ok = im.openCnx(cnx, "NAME") && im.backend();
            if (ok) im.backend()->rebuild();
            a.close();
        }
    } catch (...) { ok = false; }
    std::cout.rdbuf(prior);
    std::cout << (ok ? "OK " : "SKIP ") << name << " cnx\n";
}

static int cnx_order(const std::string& dbf, const std::string& cnx, const std::string& tag,
                     const std::string& field) {
    cnxfile::CNXHandle* h = nullptr;
    if (!cnxfile::open(cnx, h) || !h) { std::cout << "ERROR open\n"; return 1; }
    cnxfile::CNXHeader hdr{};
    const bool read = cnxfile::read_header(h, hdr);
    cnxfile::close(h);
    if (!read) { std::cout << "ERROR header\n"; return 1; }
    if (hdr.flags & cnxfile::CNX_HDRF_DIRTY) { std::cout << "DIRTY\n"; return 0; }
    std::ostringstream quiet;
    std::streambuf* prior = std::cout.rdbuf(quiet.rdbuf());
    std::string out;
    bool ok = false;
    try {
        xbase::DbArea a;
        a.open(dbf, xbase::DbArea::OpenMode::ReadOnly);
        auto& im = xindex::ensure_manager(a);
        std::string err;
        if (im.openCnx(cnx, tag, &err)) {
            int f = 0;
            const auto defs = a.fields();
            for (std::size_t i = 0; i < defs.size(); ++i)
                if (defs[i].name == field) f = static_cast<int>(i) + 1;
            auto cur = im.scan(xindex::Key{}, xindex::Key{});
            xindex::Key k;
            xindex::RecNo rn = 0;
            ok = f > 0 && cur;
            for (bool more = ok && cur->first(k, rn); more; more = cur->next(k, rn)) {
                if (!a.gotoRec64(rn) || !a.readCurrent()) { ok = false; break; }
                std::string v = a.get(f);
                while (!v.empty() && v.back() == ' ') v.pop_back();
                while (!v.empty() && v.front() == ' ') v.erase(v.begin());
                if (!out.empty()) out += ",";
                out += v;
            }
        }
        a.close();
    } catch (...) { ok = false; }
    std::cout.rdbuf(prior);
    std::cout << (ok ? "ORDER " + out : std::string("ERROR read")) << "\n";
    return ok ? 0 : 1;
}

int main(int argc, char** argv) {
    if (argc == 6 && std::string(argv[1]) == "--cnx-order") return cnx_order(argv[2], argv[3], argv[4], argv[5]);
    if (argc == 4 && std::string(argv[1]) == "--crash-write") {
        std::ostringstream quiet;
        std::streambuf* prior = std::cout.rdbuf(quiet.rdbuf());
        int rc = 0;   // 0 clean, 1 error, 2 warning (a decided commit that did not finish)
        try {
            x64odbc::Session s(argv[2], true);
            const auto r = s.execute_dml(argv[3]);
            if (r.has_error()) rc = 1;
            else for (const auto& d : r.diagnostics)
                if (d.severity == sqlsel::DiagnosticSeverity::Warning) rc = 2;
            s.disconnect();
        } catch (...) { rc = 1; }
        std::cout.rdbuf(prior);
        std::cout << (rc == 1 ? "SURVIVED with an error\n" : rc == 2 ? "SURVIVED with a warning\n" : "SURVIVED\n");
        return rc;
    }
    if (argc == 3 && std::string(argv[2]) == "--keyed") g_keyed = true;
    else if (argc != 2) { std::cerr << "usage: odbc_inspect_fixture <output-dir> [--keyed]\n"; return 2; }
    const fs::path dir = argv[1];
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir) || !fs::is_empty(dir)) { std::cerr << "output dir must be new or empty\n"; return 2; }

    // Mini ERP set for WHERE / ORDER BY / JOIN / subquery probes.
    make(dir, "customers",
         {{"CUST_ID", 'N', 10, 0}, {"NAME", 'C', 24, 0}, {"STATE", 'C', 2, 0}, {"CREDIT", 'N', 12, 2}},
         {{"1", "Alpha Robotics", "WA", "75000.00"},
          {"2", "Blue River Pumps", "OR", "55000.00"},
          {"3", "Columbia Process", "OR", "90000.00"},
          {"4", "Dynatek Marine", "WA", "40000.00"}});
    make(dir, "orders",
         {{"ORDER_ID", 'N', 10, 0}, {"CUST_ID", 'N', 10, 0}, {"STATUS", 'C', 10, 0}, {"TOTAL", 'N', 14, 2}},
         {{"101", "1", "CONFIRMED", "2040.00"},
          {"102", "2", "PICKING", "1286.50"},
          {"103", "1", "SHIPPED", "898.25"}});
    make(dir, "lines",
         {{"ORDER_ID", 'N', 10, 0}, {"ITEM_ID", 'N', 10, 0}, {"QTY", 'N', 8, 0}},
         {{"101", "1", "2"}, {"101", "2", "1"}, {"102", "2", "5"}});
    make(dir, "items",
         {{"ITEM_ID", 'N', 10, 0}, {"SKU", 'C', 12, 0}},
         {{"1", "PDU-100"}, {"2", "SERV-CAL"}});

    // NULL vs blank, long text, and a value above 32-bit range.
    make(dir, "nulls",
         {{"ID", 'N', 18, 0}, {"LABEL", 'C', 12, 0, "", true}},
         {{"1", "abcdef"}, {"2", kNull}, {"4294967296", ""}});

    // One table per column type, so a refused type cannot hide the others.
    make(dir, "t_decimal", {{"ID", 'N', 4, 0}, {"AMOUNT", 'N', 20, 4}}, {{"1", "12345678901234.5678"}});
    make(dir, "t_date", {{"ID", 'N', 4, 0}, {"DAY", 'D', 8, 0}}, {{"1", "20240229"}});
    make(dir, "t_date_blank", {{"ID", 'N', 4, 0}, {"DAY", 'D', 8, 0}}, {{"1", ""}});
    make(dir, "t_logical", {{"ID", 'N', 4, 0}, {"FLAG", 'L', 1, 0}}, {{"1", "T"}, {"2", "F"}});
    // Owner ruling 2026-12-05: blank N and F read as NULL (Cascade's blank REPORTS_TO, LIST_PRICE).
    make(dir, "t_numeric_blank", {{"ID", 'N', 4, 0}, {"QTY", 'N', 20, 0}, {"RATE", 'N', 10, 2}, {"SMALL", 'N', 4, 0}, {"RATIO", 'F', 12, 3}},
         {{"1", "", "", "", ""}, {"2", "7", "1.50", "3", "2.500"}});
    make(dir, "t_integer", {{"ID", 'N', 4, 0}, {"QTY", 'I', 4, 0}}, {{"1", "42"}});
    make(dir, "t_currency", {{"ID", 'N', 4, 0}, {"PRICE", 'Y', 8, 4}}, {{"1", "1234.5678"}});
    make(dir, "t_float", {{"ID", 'N', 4, 0}, {"RATIO", 'F', 12, 3}}, {{"1", "2.500"}});
    make(dir, "t_double", {{"ID", 'N', 4, 0}, {"VALUE", 'B', 8, 4}}, {{"1", "3.1416"}});
    make(dir, "t_memo", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}}, {{"1", "memo text"}});
    // MW-0 disposable concurrency fixtures; no production/catalog tables.
    make(dir, "t_mw_pack", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}},
         {{"1", "pack original one"}, {"2", "pack deleted two"}, {"3", "pack survivor three"}});
    make(dir, "t_mw_null", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0, "", true}}, {{"1", "nullable original"}});
    make(dir, "t_mw_zap", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}}, {{"1", "zap original"}});
    make(dir, "t_memo_long", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}}, {{"1", std::string(10000,'x')+"memo end"}});
    // A memo column that the probe does NOT select.
    make(dir, "t_memo_side", {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}, {"NOTES", 'M', 8, 0}},
         {{"1", "visible", "hidden memo"}});
    // WM-10: a memo whose current object is an engine container (a MiniDB
    // header), which SQL may read and must not replace.
    make(dir, "t_memo_minidb", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}},
         {{"1", "MINIDB 1\nPOSTURE 0\nEND\n"}});
    // D7 binary memo (ODBC-018): one small payload for hex and .NET, one long
    // payload (byte i = i % 256, so it holds NUL bytes) for chunked SQL_C_BINARY.
    {
        std::string longBlob;
        for (int i = 0; i < 1000; ++i) longBlob.push_back(static_cast<char>(i % 256));
        if (make(dir, "t_blob", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}}, {{"1", longBlob}})) mark_binary_memo(dir, "t_blob");
        if (make(dir, "t_blob_small", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}}, {{"1", std::string("\x00\x01\xAB\xFF", 4)}}))
            mark_binary_memo(dir, "t_blob_small");
    }
    // DQ-0084 B2: a native BLOB column (x64 W): bytes with NULs and 0xFF in
    // row 1, a NULL in row 2.
    make(dir, "t_wblob", {{"ID", 'N', 4, 0}, {"PIC", 'W', 8, 0, "", true}},
         {{"1", std::string("\x00\x01\xAB\xFF", 4)}, {"2", kNull}});
    // D7 General (ODBC-018): no flavour creates G and x64 has no G storage, so
    // a C(8) descriptor is retyped in place. It describes as LONGVARBINARY and
    // is refused only when selected.
    if (make(dir, "t_general", {{"ID", 'N', 4, 0}, {"PIC", 'C', 8, 0}}, {{"1", ""}})) {
        const auto dbf = dir / "t_general.dbf";
        std::string bytes;
        { std::ifstream in(dbf, std::ios::binary); bytes.assign(std::istreambuf_iterator<char>(in), {}); }
        const auto at = bytes.find(std::string("PIC") + '\0', 32);
        std::fstream f(dbf, std::ios::in | std::ios::out | std::ios::binary);
        if (at != std::string::npos) { f.seekp(static_cast<std::streamoff>(at + 11)); f.put('G'); }
        f.close();
        std::cout << (at != std::string::npos && f ? "OK t_general retyped\n" : "SKIP t_general: retype failed\n");
        if (at == std::string::npos || !f) { std::error_code ec; fs::remove(dbf, ec); }
    }
    // T fields for the timestamp write probes; both stored values are blank.
    make(dir, "t_stamp", {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}, {"STAMP", 'T', 8, 0}},
         {{"1", "first", ""}, {"2", "second", ""}});
    // DQ-0250 step 5: T values read as timestamps, with and without milliseconds.
    make(dir, "t_moment", {{"ID", 'N', 4, 0}, {"MOMENT", 'T', 8, 0}},
         {{"1", "20240115120000.250"}, {"2", "20240115120000"}, {"3", "20231231235959.999"}});
    // A durable PRIMARY designation on a field that is NOT the first one, so a
    // driver that guesses "first column" cannot pass SQLPrimaryKeys.
    // Text that a parameter must match exactly: an apostrophe and a backslash
    // (ODBC-012). Bound values reach SQLsel as literals with neither character.
    make(dir, "t_text", {{"ID", 'N', 4, 0}, {"NAME", 'C', 16, 0}},
         {{"1", "O'Brien"}, {"2", "back\\slash"}, {"3", "plain"},
          // ODBC 0.3.8: Windows-1252 bytes for "Caf\u00E9 \u20AC" -- an accented
          // C field for SQL_C_WCHAR reads (0.3.7) and wide WHERE parameters.
          {"4", "Caf\xE9 \x80"}});
    make(dir, "t_primary", {{"CODE", 'C', 8, 0}, {"ID", 'N', 6, 0}}, {{"A", "1"}, {"B", "2"}}, 2);
    // WM-7 (OW10): tables in the other products' formats. Readable over ODBC;
    // DML on them is refused 0A000, and their bytes must not change.
    make(dir, "t_dbase", {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}}, {{"1", "dbase"}}, 0,
         xbase::dbf_create::Flavor::MSDOS);
    make(dir, "t_vfp", {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}}, {{"1", "vfp"}}, 0,
         xbase::dbf_create::Flavor::VFP);
    // WM-7c (s10): committed and not applied (C marker); prepared and never
    // decided (P marker, no group-log row: presumed abort); committed but in a
    // journal version this build refuses (kept, never replayed).
    const std::string after = "U 1 1 S 2:" + hex_of("after     ") + "\n";
    with_journal(dir, "t_recover", "TBJ1 FIXTURE", after + "C 1\n");
    with_journal(dir, "t_prepared", "TBJ2 FIXTURE", after + "P wm7c-never-decided 1\n");
    with_journal(dir, "t_badlog", "TBJ9 FIXTURE", after + "C 1\n");
    // WM-8b (s7.3): an x64 table with a bound CNX, and one whose CNX is not a
    // CNX container at all (it cannot be opened, so it cannot be maintained).
    with_cnx(dir, "t_ix");
    if (make(dir, "t_ixbad", {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}}, {{"1", "delta"}})) {
        std::ofstream bad(dir / "t_ixbad.cnx", std::ios::binary);
        bad << "this is not a CNX container";
        std::cout << (bad ? "OK " : "SKIP ") << "t_ixbad cnx\n";
    }
    // WM-8c (s7.4): a table indexed in LMDB. Only the .cdx is needed: it is the
    // bound tag directory, and its LMDB env is what this build cannot open.
    if (make(dir, "t_ixlmdb", {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}}, {{"1", "delta"}})) {
        std::ofstream cdx(dir / "t_ixlmdb.cdx", std::ios::binary);
        cdx << "CDX tag directory stand-in";
        std::cout << (cdx ? "OK " : "SKIP ") << "t_ixlmdb cdx\n";
    }
    return 0;
}
