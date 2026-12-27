// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: duplicate-key refusal over the ODBC session seam (DQ-0149 K4)
// project: project.x64base.odbc
// lane: composite-keys
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
// DQ-0149 K4 (2026-12-23 PT). The SQL core the driver and x64base_sqld are
// built from runs the key check COMMIT runs in the CLI, so an INSERT or an
// UPDATE that would repeat a UNIQUE key of several fields is refused with
// 23000 and writes nothing, the way the CLI refuses it. The key comes from the
// table's own database (schemas/SYSKEY + SYSKEYFLD), written here by hand
// because the catalog writer is a CLI command. Checks, in order:
//   K1 an INSERT that repeats a stored pair is refused, nothing written
//   K2 an INSERT of a free pair lands
//   K3 an UPDATE that moves a row onto a held pair is refused
//   K4 a second connection sees the first one's new row (no stale copy)
//   K5 a write made outside the session (another program) is seen too
//   K6 one INSERT of two rows that repeat each other is refused
//   K7 a NULL part leaves the row out of the key (two land)
// AUTOINC plan, x64 step (0.3.14): the one-field PRIMARY key's header counter:
//   K8 an INSERT without the key draws the next number and puts the counter in use
//   K9 a counter ahead of the rows (as after PACK) is obeyed: no number comes back
//   K10 a table whose counter is in use can be read and updated
//   K11 an INSERT of two rows moves the counter past both
// Foreign keys (DQ-0279 FK2, 2026-12-27): schemas/SYSFKEY + SYSFKEYFLD, by hand too:
//   K12 an INSERT whose reference names no parent record is refused, one that does lands
//   K13 a DELETE of a parent that still has a child is refused, of one without lands
//   K14 a second connection's new parent can be named at once
// With --bench N it also times INSERTs into an N-row table (first and later).
#include "session/session.hpp"
#include "sqlsel/dml_context.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
namespace fs = std::filesystem;
using xbase::dbf_create::FieldSpec;

static void require(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
static std::string all_text(const sqlsel::StatementResult& r) {
    std::string s; for (const auto& d : r.diagnostics) s += d.text + "\n"; return s;
}
static bool refused_23000(const sqlsel::StatementResult& r) {
    if (!r.has_error()) return false;
    for (const auto& d : r.diagnostics)
        if (d.code == sqlsel::DiagnosticCode::ConstraintViolation && d.text.find("23000") != std::string::npos) return true;
    return false;
}
static std::uint64_t rows_of(const fs::path& dbf) {
    xbase::DbArea a; a.open(dbf.string());
    const auto n = a.recCount64(); a.close(); return n;
}
static void make(const fs::path& p, const char* table, const std::vector<FieldSpec>& f) {
    std::string err;
    require(xbase::dbf_create::create_dbf(p.string(), table, f, xbase::dbf_create::Flavor::X64, err),
            "create " + p.string() + ": " + err);
}
static void put_row(xbase::DbArea& a, const std::vector<std::pair<int, std::string>>& v) {
    require(a.appendBlank(), "append");
    for (const auto& [f, s] : v) require(a.set(f, s), "set");
    require(a.writeCurrent(), "write");
}
// db/dbf/KPU.dbf (LINE_ID, PO_ID, LINE_NO), db/schemas: key UQ_PO_LINE (PO_ID, LINE_NO).
static fs::path fixture(const fs::path& root, std::uint64_t rows) {
    const fs::path dbf = root / "db" / "dbf", sch = root / "db" / "schemas";
    fs::create_directories(dbf); fs::create_directories(sch);
    make(dbf / "KPU.dbf", "KPU", {{"LINE_ID", 'N', 10, 0}, {"PO_ID", 'N', 10, 0, "", true}, {"LINE_NO", 'N', 6, 0, "", true}});
    make(sch / "SYSKEY.dbf", "SYSKEY", {{"KEY_ID", 'N', 10, 0}, {"TABLE_NAME", 'C', 64, 0}, {"KEY_NAME", 'C', 32, 0},
        {"KEY_KIND", 'C', 8, 0}, {"NULLS", 'C', 1, 0}, {"ORIGIN", 'C', 254, 0}, {"ACTIVE", 'C', 1, 0},
        {"VER_AT", 'C', 20, 0}, {"BY_MEMBER", 'C', 48, 0}});
    make(sch / "SYSKEYFLD.dbf", "SYSKEYFLD", {{"KFLD_ID", 'N', 10, 0}, {"TABLE_NAME", 'C', 64, 0}, {"KEY_NAME", 'C', 32, 0},
        {"KEY_SEQ", 'N', 2, 0}, {"FIELD_NAME", 'C', 32, 0}, {"ACTIVE", 'C', 1, 0}, {"VER_AT", 'C', 20, 0},
        {"BY_MEMBER", 'C', 48, 0}});
    { xbase::DbArea k; k.open((sch / "SYSKEY.dbf").string());
      put_row(k, {{1, "1"}, {2, "KPU"}, {3, "UQ_PO_LINE"}, {4, "UNIQUE"}, {5, "Y"}, {6, "keys_test"}, {7, "T"}}); k.close(); }
    { xbase::DbArea f; f.open((sch / "SYSKEYFLD.dbf").string());
      put_row(f, {{1, "1"}, {2, "KPU"}, {3, "UQ_PO_LINE"}, {4, "1"}, {5, "PO_ID"}, {6, "T"}});
      put_row(f, {{1, "2"}, {2, "KPU"}, {3, "UQ_PO_LINE"}, {4, "2"}, {5, "LINE_NO"}, {6, "T"}}); f.close(); }
    xbase::DbArea t; t.open((dbf / "KPU.dbf").string());
    if (rows == 0) {
        put_row(t, {{1, "1"}, {2, "100"}, {3, "1"}});
        put_row(t, {{1, "2"}, {2, "100"}, {3, "2"}});
        put_row(t, {{1, "3"}, {2, "101"}, {3, "1"}});
    } else {
        for (std::uint64_t i = 1; i <= rows; ++i)
            put_row(t, {{1, std::to_string(i)}, {2, std::to_string(i / 10)}, {3, std::to_string(i % 10)}});
    }
    t.close();
    return dbf;
}
// dbf/OWN.dbf (ID PRIMARY, NAME) with rows 1..3, its counter not in use yet.
static fs::path own_fixture(const fs::path& root) {
    const fs::path dir = root / "own" / "dbf";
    fs::create_directories(dir);
    make(dir / "OWN.dbf", "OWN", {{"ID", 'N', 10, 0}, {"NAME", 'C', 10, 0}});
    xbase::DbArea a; a.open((dir / "OWN.dbf").string());
    std::string err;
    require(a.setFieldPrimaryDurable(1, true, &err), "primary: " + err);
    for (int i = 1; i <= 3; ++i) put_row(a, {{1, std::to_string(i)}, {2, "row"}});
    a.close();
    return dir;
}
// fk/dbf: HEAD (ID PRIMARY, NAME) 1..2, ITEM (HEAD_ID, TXT) one row for HEAD 1.
static fs::path fkey_fixture(const fs::path& root) {
    const fs::path dbf = root / "fk" / "dbf", sch = root / "fk" / "schemas";
    fs::create_directories(dbf); fs::create_directories(sch);
    make(dbf / "HEAD.dbf", "HEAD", {{"ID", 'N', 10, 0}, {"NAME", 'C', 10, 0}});
    make(dbf / "ITEM.dbf", "ITEM", {{"HEAD_ID", 'N', 10, 0}, {"TXT", 'C', 10, 0}});
    { xbase::DbArea a; a.open((dbf / "HEAD.dbf").string());
      std::string err; require(a.setFieldPrimaryDurable(1, true, &err), "primary: " + err);
      put_row(a, {{1, "1"}, {2, "one"}}); put_row(a, {{1, "2"}, {2, "two"}}); a.close(); }
    { xbase::DbArea a; a.open((dbf / "ITEM.dbf").string()); put_row(a, {{1, "1"}, {2, "child"}}); a.close(); }
    make(sch / "SYSFKEY.dbf", "SYSFKEY", {{"FKEY_ID", 'N', 10, 0}, {"TABLE_NAME", 'C', 64, 0}, {"TABLE_DIR", 'C', 128, 0},
        {"FKEY_NAME", 'C', 64, 0}, {"PARENT_NAME", 'C', 64, 0}, {"PARENT_KEY", 'C', 32, 0}, {"ON_DELETE", 'C', 8, 0},
        {"ON_UPDATE", 'C', 8, 0}, {"ENFORCE", 'C', 4, 0}, {"ORIGIN", 'C', 254, 0}, {"ACTIVE", 'C', 1, 0},
        {"VER_AT", 'C', 20, 0}, {"BY_MEMBER", 'C', 48, 0}});
    make(sch / "SYSFKEYFLD.dbf", "SYSFKEYFLD", {{"FKFLD_ID", 'N', 10, 0}, {"TABLE_NAME", 'C', 64, 0}, {"TABLE_DIR", 'C', 128, 0},
        {"FKEY_NAME", 'C', 64, 0}, {"KEY_SEQ", 'N', 2, 0}, {"FIELD_NAME", 'C', 32, 0}, {"ACTIVE", 'C', 1, 0},
        {"VER_AT", 'C', 20, 0}, {"BY_MEMBER", 'C', 48, 0}});
    { xbase::DbArea k; k.open((sch / "SYSFKEY.dbf").string());
      put_row(k, {{1, "1"}, {2, "ITEM"}, {3, "../dbf"}, {4, "FK_ITEM_HEAD"}, {5, "HEAD"}, {6, "PRIMARY"}, {7, "NONE"},
                  {8, "NONE"}, {9, "HARD"}, {10, "keys_test"}, {11, "T"}}); k.close(); }
    { xbase::DbArea f; f.open((sch / "SYSFKEYFLD.dbf").string());
      put_row(f, {{1, "1"}, {2, "ITEM"}, {3, "../dbf"}, {4, "FK_ITEM_HEAD"}, {5, "1"}, {6, "HEAD_ID"}, {7, "T"}}); f.close(); }
    return dbf;
}
static std::uint64_t counter_of(const fs::path& dbf) {   // 0 = not in use
    xbase::DbArea a; a.open(dbf.string());
    std::uint64_t next = 0; bool live = false;
    require(a.readAutoQNext64(next, live), "read the counter"); a.close();
    return live ? next : 0;
}
static std::string last_id(const fs::path& dbf) {
    xbase::DbArea a; a.open(dbf.string());
    require(a.gotoRec64(a.recCount64()) && a.readCurrent(), "last row");
    std::string v = a.get(1); a.close();
    v.erase(0, v.find_first_not_of(' '));
    return v.substr(0, v.find(' '));
}
static double ms_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
static int bench(const fs::path& root, std::uint64_t n) {
    const auto t0 = std::chrono::steady_clock::now();
    const fs::path dbf = fixture(root, n);
    std::cout << "bench: " << n << " rows built in " << ms_since(t0) << " ms\n";
    x64odbc::Session s(dbf, true);
    for (int i = 0; i < 5; ++i) {
        const auto t = std::chrono::steady_clock::now();
        const auto r = s.execute_dml("INSERT INTO KPU (LINE_ID, PO_ID, LINE_NO) VALUES (" + std::to_string(n + 1 + i) +
                                     ", -1, " + std::to_string(i) + ")");
        require(!r.has_error(), "bench insert: " + all_text(r));
        std::cout << "bench: INSERT " << (i + 1) << " " << ms_since(t) << " ms\n";
    }
    const auto t = std::chrono::steady_clock::now();
    const auto r = s.execute_dml("INSERT INTO KPU (LINE_ID, PO_ID, LINE_NO) VALUES (0, -1, 0)");
    require(refused_23000(r), "bench repeat not refused: " + all_text(r));
    std::cout << "bench: refused repeat " << ms_since(t) << " ms\n";
    return 0;
}
int main(int argc, char** argv) {
    const fs::path root = fs::temp_directory_path() /
        ("odbc-keys-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    int rc = 0;
    try {
        if (argc == 3 && std::string(argv[1]) == "--bench") {
            rc = bench(root, std::strtoull(argv[2], nullptr, 10));
        } else {
            const fs::path dbf = fixture(root, 0);
            x64odbc::Session a(dbf, true);
            auto k1 = a.execute_dml("INSERT INTO KPU (LINE_ID, PO_ID, LINE_NO) VALUES (4, 100, 1)");
            require(refused_23000(k1), "K1 repeated pair not refused: " + all_text(k1));
            require(rows_of(dbf / "KPU.dbf") == 3, "K1 a refused INSERT wrote a row");
            auto k2 = a.execute_dml("INSERT INTO KPU (LINE_ID, PO_ID, LINE_NO) VALUES (4, 100, 3)");
            require(!k2.has_error() && k2.affected == 1, "K2 free pair: " + all_text(k2));
            auto k3 = a.execute_dml("UPDATE KPU SET LINE_NO = 2 WHERE LINE_ID = 4");
            require(refused_23000(k3), "K3 UPDATE onto a held pair not refused: " + all_text(k3));
            x64odbc::Session b(dbf, true);
            auto k4 = b.execute_dml("INSERT INTO KPU (LINE_ID, PO_ID, LINE_NO) VALUES (5, 100, 3)");
            require(refused_23000(k4), "K4 second connection missed the first one's row: " + all_text(k4));
            { xbase::DbArea t; t.open((dbf / "KPU.dbf").string()); put_row(t, {{1, "6"}, {2, "200"}, {3, "1"}}); t.close(); }
            auto k5 = a.execute_dml("INSERT INTO KPU (LINE_ID, PO_ID, LINE_NO) VALUES (7, 200, 1)");
            require(refused_23000(k5), "K5 a write outside the session was missed: " + all_text(k5));
            auto k6 = a.execute_dml("INSERT INTO KPU (LINE_ID, PO_ID, LINE_NO) VALUES (8, 300, 1), (9, 300, 1)");
            require(refused_23000(k6), "K6 two new rows that repeat each other not refused: " + all_text(k6));
            auto k7 = a.execute_dml("INSERT INTO KPU (LINE_ID, PO_ID, LINE_NO) VALUES (10, 400, NULL), (11, 400, NULL)");
            require(!k7.has_error() && k7.affected == 2, "K7 NULL parts: " + all_text(k7));
            require(rows_of(dbf / "KPU.dbf") == 7, "rows after K1..K7");

            const fs::path own_dir = own_fixture(root), own = own_dir / "OWN.dbf";
            require(counter_of(own) == 0, "K8 the counter is in use before any INSERT");
            {
                x64odbc::Session o(own_dir, true);
                auto k8 = o.execute_dml("INSERT INTO OWN (NAME) VALUES ('new')");
                require(!k8.has_error() && k8.affected == 1, "K8 INSERT: " + all_text(k8));
            }
            require(last_id(own) == "4" && counter_of(own) == 5,
                    "K8 key " + last_id(own) + ", counter " + std::to_string(counter_of(own)));
            { xbase::DbArea t; t.open(own.string()); require(t.storeAutoQNext64(10), "K9 set the counter"); t.close(); }
            x64odbc::Session o(own_dir, true);
            auto k9 = o.execute_dml("INSERT INTO OWN (NAME) VALUES ('after')");
            require(!k9.has_error() && last_id(own) == "10" && counter_of(own) == 11,
                    "K9 key " + last_id(own) + ": " + all_text(k9));
            auto k10 = o.execute_dml("UPDATE OWN SET NAME = 'edited' WHERE ID = 10");
            require(!k10.has_error() && k10.affected == 1, "K10 UPDATE: " + all_text(k10));
            auto k11 = o.execute_dml("INSERT INTO OWN (NAME) VALUES ('two'), ('more')");
            require(!k11.has_error() && k11.affected == 2 && last_id(own) == "12" && counter_of(own) == 13 && rows_of(own) == 7,
                    "K11 key " + last_id(own) + ", counter " + std::to_string(counter_of(own)) + ": " + all_text(k11));

            const fs::path fk = fkey_fixture(root);
            x64odbc::Session p(fk, true), q(fk, true);
            auto k12 = p.execute_dml("INSERT INTO ITEM (HEAD_ID, TXT) VALUES (99, 'orphan')");
            require(refused_23000(k12) && rows_of(fk / "ITEM.dbf") == 1, "K12 orphan not refused: " + all_text(k12));
            k12 = p.execute_dml("INSERT INTO ITEM (HEAD_ID, TXT) VALUES (1, 'second')");
            require(!k12.has_error() && k12.affected == 1, "K12 a named parent: " + all_text(k12));
            auto k13 = p.execute_dml("DELETE FROM HEAD WHERE ID = 1");
            require(refused_23000(k13), "K13 a parent with children not refused: " + all_text(k13));
            k13 = p.execute_dml("DELETE FROM HEAD WHERE ID = 2");
            require(!k13.has_error() && k13.affected == 1, "K13 a parent without children: " + all_text(k13));
            auto k14 = q.execute_dml("INSERT INTO HEAD (NAME) VALUES ('three')");
            require(!k14.has_error(), "K14 new parent: " + all_text(k14));
            k14 = p.execute_dml("INSERT INTO ITEM (HEAD_ID, TXT) VALUES (3, 'third')");
            require(!k14.has_error() && k14.affected == 1, "K14 the new parent was missed: " + all_text(k14));
            std::cout << "odbc_keys: PASS -- K1..K14\n";
        }
    } catch (const std::exception& e) {
        std::cerr << "odbc_keys: FAIL -- " << e.what() << "\n";
        rc = 1;
    }
    std::error_code ec;
    fs::remove_all(root, ec);
    return rc;
}
