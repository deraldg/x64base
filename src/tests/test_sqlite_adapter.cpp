// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: dottalkpp_sqlite_adapter_test
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: experimental
//
// Data formats lane M3, step S1: the typed half of sqlite_adapter (read-only
// open, storage classes, declared types, bound parameters, transactions).
// Works in a scratch folder under the system temp directory and keeps it.

#include "sqlite/sqlite_adapter.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace dottalk::sqlite;

namespace {

int g_fail = 0;
std::string err;   // last adapter error; printed only when a check fails

void check(bool cond, const std::string& what)
{
    if (!cond) { ++g_fail; std::cout << "FAIL " << what << " [" << err << "]\n"; }
    else { std::cout << "ok   " << what << "\n"; }
}

fs::path scratch_dir()
{
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path dir = fs::temp_directory_path() / ("sqlite-adapter-test-" + std::to_string(stamp));
    fs::create_directories(dir);
    return dir;
}

} // namespace

int main()
{
    const fs::path dir = scratch_dir();
    std::cout << "work folder: " << dir.string() << "\n";

    // T1: read-only open of a missing file fails and creates nothing.
    {
        SqliteDb db;
        const fs::path missing = dir / "missing.sqlite";
        const bool ok = sqlite_open_mode(db, missing.string(), OpenMode::ReadOnly, err);
        check(!ok, "T1 read-only open of a missing file fails");
        check(!fs::exists(missing), "T1 no file was created");
        const bool ok2 = sqlite_open_mode(db, missing.string(), OpenMode::ReadWrite, err);
        check(!ok2 && !fs::exists(missing), "T1 read-write (no create) open of a missing file fails");
    }

    const fs::path dbpath = dir / "typed.sqlite";

    // T2: create, insert with bound values inside a transaction.
    {
        SqliteDb db;
        check(sqlite_open_mode(db, dbpath.string(), OpenMode::ReadWriteCreate, err), "T2 create ");
        check(sqlite_exec(db,
            "CREATE TABLE t(a INTEGER, b REAL, c TEXT, d BLOB, e NUMERIC(10,2), f)", err),
            "T2 create table ");
        SqliteStmt ins;
        check(sqlite_prepare(db, "INSERT INTO t VALUES (?1, ?2, ?3, ?4, ?5, ?6)", ins, err),
              "T2 prepare ");
        check(sqlite_param_count(ins) == 6, "T2 six parameters");
        check(sqlite_begin(db, err), "T2 begin ");
        const std::string blob("a\0b", 3);
        const std::string utf8 = "caf\xc3\xa9 \"q\" 'x'";
        check(sqlite_run_bound(ins, {Cell::integer(9007199254740993LL), Cell::real(2.5),
                                     Cell::text_value(utf8), Cell::blob(blob),
                                     Cell::text_value("12.50"), Cell::null()}, err),
              "T2 row 1 ");
        check(sqlite_run_bound(ins, {Cell::null(), Cell::null(), Cell::text_value(""),
                                     Cell::null(), Cell::null(), Cell::integer(-1)}, err),
              "T2 row 2 ");
        const bool mismatch = sqlite_run_bound(ins, {Cell::null()}, err);
        check(!mismatch && err.find("6 parameter") != std::string::npos,
              "T2 wrong value count refused");
        check(sqlite_commit(db, err), "T2 commit ");
        sqlite_finalize(ins);
        check(ins.handle == nullptr, "T2 finalize clears the handle");

        // T5: a rolled-back insert leaves the table as it was.
        check(sqlite_begin(db, err), "T5 begin ");
        check(sqlite_exec(db, "INSERT INTO t(a) VALUES (99)", err), "T5 insert ");
        check(sqlite_rollback(db, err), "T5 rollback ");
        long long n = -1;
        sqlite_query_typed(db, "SELECT count(*) FROM t", {},
            [&](const TypedCols&, const TypedRow& r) { n = r[0].i; return true; }, err);
        check(n == 2, "T5 two rows after rollback (got " + std::to_string(n) + ")");
        sqlite_close(db);
    }

    // T3: typed reads on a read-only connection.
    {
        SqliteDb db;
        check(sqlite_open_mode(db, dbpath.string(), OpenMode::ReadOnly, err), "T3 open read-only ");
        std::vector<TypedRow> rows;
        TypedCols cols;
        check(sqlite_query_typed(db, "SELECT a, b, c, d, e, f FROM t WHERE c IS NOT NULL ORDER BY rowid", {},
            [&](const TypedCols& c, const TypedRow& r) { cols = c; rows.push_back(r); return true; }, err),
            "T3 query ");
        check(rows.size() == 2, "T3 two rows");
        check(cols.size() == 6 && cols[0].name == "a" && cols[0].decltype_text == "INTEGER" &&
              cols[1].decltype_text == "REAL" && cols[4].decltype_text == "NUMERIC(10,2)" &&
              cols[5].decltype_text.empty(), "T3 declared types read back");
        if (rows.size() == 2) {
            const TypedRow& r = rows[0];
            check(r[0].kind == CellKind::Integer && r[0].i == 9007199254740993LL &&
                  r[0].text == "9007199254740993", "T3 64-bit integer exact");
            check(r[1].kind == CellKind::Real && r[1].r == 2.5 && r[1].text == "2.5", "T3 real + its text");
            check(r[2].kind == CellKind::Text && r[2].text == "caf\xc3\xa9 \"q\" 'x'", "T3 UTF-8 text exact");
            check(r[3].kind == CellKind::Blob && r[3].text == std::string("a\0b", 3), "T3 blob bytes with NUL");
            // NUMERIC affinity turns the text '12.50' into REAL 12.5 (SQLite rule).
            check(r[4].kind == CellKind::Real && r[4].text == "12.5", "T3 NUMERIC affinity applied");
            check(r[5].kind == CellKind::Null, "T3 NULL is NULL, not empty text");
            const TypedRow& r2 = rows[1];
            check(r2[0].kind == CellKind::Null && r2[2].kind == CellKind::Text && r2[2].text.empty(),
                  "T3 empty text differs from NULL");
            check(r2[5].kind == CellKind::Integer && r2[5].i == -1, "T3 untyped column keeps INTEGER");
        }

        // T4: a write on the read-only connection is refused.
        const bool wrote = sqlite_exec(db, "INSERT INTO t(a) VALUES (1)", err);
        check(!wrote && err.find("readonly") != std::string::npos, "T4 write refused read-only");

        // T6: bound parameters on a query; early stop.
        int seen = 0;
        check(sqlite_query_typed(db, "SELECT a FROM t WHERE f = ?1", {Cell::integer(-1)},
            [&](const TypedCols&, const TypedRow&) { ++seen; return true; }, err) && seen == 1,
            "T6 bound query parameter ");
        seen = 0;
        check(sqlite_query_typed(db, "SELECT a FROM t", {},
            [&](const TypedCols&, const TypedRow&) { ++seen; return false; }, err) && seen == 1,
            "T6 on_row false stops after one row");

        // T7: a row-returning statement is refused by sqlite_run_bound.
        SqliteStmt sel;
        check(sqlite_prepare(db, "SELECT 1", sel, err), "T7 prepare select ");
        check(!sqlite_run_bound(sel, {}, err) && err.find("returned rows") != std::string::npos,
              "T7 select refused by run_bound");
        sqlite_finalize(sel);
        sqlite_close(db);
    }

    // T8: identifier quoting and storage-class names.
    check(sqlite_quote_ident("a\"b") == "\"a\"\"b\"", "T8 quote_ident doubles quotes");
    check(std::string(cell_kind_name(CellKind::Blob)) == "BLOB", "T8 cell_kind_name");

    std::cout << (g_fail == 0 ? "SQLITE ADAPTER: PASS" : "SQLITE ADAPTER: FAIL")
              << " -- " << g_fail << " failure(s)\n";
    return g_fail == 0 ? 0 : 1;
}
