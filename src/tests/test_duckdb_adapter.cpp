// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: dottalkpp_duckdb_adapter_test
// project: project.x64base.runtime
// lane: duckdb_optional
// owner: member.derald
// status: experimental
//
// The DuckDB adapter, with and without the DuckDB library. The refusals are
// graded everywhere. The rest needs the library (DOTTALK_DUCKDB_LIB, or beside
// this program); without it the test returns 77, which ctest shows as skipped.
// Works in a scratch folder under the system temp directory and removes it.

#include "duckdb/duckdb_adapter.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
using namespace dottalk::duckdb;

namespace {

int g_fail = 0;
std::string err;

void check(bool cond, const std::string& what)
{
    if (!cond) { ++g_fail; std::cout << "FAIL " << what << " [" << err << "]\n"; }
    else { std::cout << "ok   " << what << "\n"; }
}

void set_lib(const std::string& v)
{
#if defined(_WIN32)
    _putenv_s("DOTTALK_DUCKDB_LIB", v.c_str());
#else
    if (v.empty()) unsetenv("DOTTALK_DUCKDB_LIB"); else setenv("DOTTALK_DUCKDB_LIB", v.c_str(), 1);
#endif
}

// First cell of the answer, "NULL", or "!<error>".
std::string one(DuckDb& db, const std::string& sql)
{
    TextResult t;
    if (!select_text(db, sql, 10, t, err)) return "!" + err;
    if (t.rows.empty()) return "(no rows)";
    return t.rows[0][0].is_null ? "NULL" : t.rows[0][0].text;
}

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

} // namespace

int main()
{
    const fs::path dir = fs::temp_directory_path() /
        ("duckdb-adapter-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    const char* given = std::getenv("DOTTALK_DUCKDB_LIB");
    const std::string lib = given ? given : "";
    DuckDb db;
    std::uint64_t n = 0;

    // ---- no usable library: an error, never a crash, never another copy
    set_lib((dir / "absent.dll").string());
    check(!open(db, ":memory:", {}, err) && has(err, "did not load") && !library_loaded(), "a missing file is refused");
    { std::ofstream(dir / "text.dll") << "not a library"; }
    set_lib((dir / "text.dll").string());
    check(!load_library(err) && has(err, "did not load"), "a file that is no library is refused");
    set_lib("duckdb.dll");
    check(!load_library(err) && has(err, "full path"), "a relative path is refused");
    TextResult t;
    check(!select_text(db, "SELECT 1", 1, t, err) && !exec(db, "SELECT 1", n, err), "no query without a database");
    check(quote_ident("a\"b") == "\"a\"\"b\"" && quote_literal("a'b") == "'a''b'", "quoting");

    set_lib(lib);
    if (!load_library(err)) {
        std::cout << "SKIPPED the rest: " << err << "\n";
        fs::remove_all(dir);
        return g_fail ? 1 : 77;
    }
    std::cout << "DuckDB " << library_version() << " from " << library_path() << "\n";

    // ---- queries
    OpenOptions opt;
    opt.memory_limit_bytes = 512ull * 1024 * 1024;
    check(open(db, ":memory:", opt, err), "open :memory:");
    check(one(db, "SELECT current_setting('memory_limit')") == "512.0 MiB", "memory limit is applied");
    check(one(db, "SELECT NULL") == "NULL", "NULL");
    check(one(db, "SELECT ''").empty(), "empty text is not NULL");
    check(one(db, "SELECT CAST(1.10 AS DECIMAL(9,2))") == "1.10", "decimal text");
    check(one(db, "SELECT [1,2] -- note") == "[1, 2]", "nested type and a trailing comment");
    check(one(db, "SELECT 'a long enough text to leave the string header';") == "a long enough text to leave the string header",
          "long text and a trailing semicolon");
    check(one(db, "WITH q AS (SELECT 7 AS v) SELECT v FROM q") == "7", "WITH");
    check(select_text(db, "SELECT i FROM range(5000) t(i) ORDER BY i DESC", 5000, t, err) && t.rows.size() == 5000 &&
          !t.truncated && t.rows[0][0].text == "4999" && t.rows[4999][0].text == "0", "many chunks, order kept, not truncated");
    check(select_text(db, "SELECT i FROM range(11) t(i)", 10, t, err) && t.rows.size() == 10 && t.truncated, "truncated at the cap");
    check(select_text(db, "SELECT 1 AS r, 2 AS r", 1, t, err) && t.cols.size() == 2 && t.rows[0][1].text == "2", "two columns of one name");
    check(has(one(db, "SELECT nosuch"), "nosuch"), "a bad column is named");
    check(one(db, "SELECT 1; SELECT 2") == "!one statement at a time", "two statements are refused");
    check(one(db, "CREATE TABLE x(i INT)") == "!not a row-returning query", "CREATE is not a query");
    check(one(db, "SELECT count(*) FROM duckdb_tables()") == "0", "and it did not run");

    // ---- statements
    check(exec(db, "CREATE TABLE s(i INT); INSERT INTO s VALUES (1),(2),(3)", n, err) && n == 3, "exec, two statements");
    check(!exec(db, "INSERT INTO s VALUES (4); SELECT nosuch; INSERT INTO s VALUES (5)", n, err) &&
          has(err, "statement 2 of 3") && one(db, "SELECT count(*) FROM s") == "4", "exec stops at the first failure");

    // ---- files
    const std::string csv = quote_literal((dir / "s.csv").generic_string());
    const std::string pq = quote_literal((dir / "s.parquet").generic_string());
    check(exec(db, "COPY s TO " + csv + " (HEADER)", n, err) && exec(db, "COPY s TO " + pq, n, err), "write CSV and Parquet");
    check(one(db, "SELECT sum(i) FROM " + csv) == "10" && one(db, "SELECT sum(i) FROM " + pq) == "10", "read CSV and Parquet");

    // ---- nothing from the network
    check(!exec(db, "INSTALL httpfs", n, err) && has(err, "extensions are off"), "INSTALL is refused");
    check(!exec(db, "LOAD httpfs", n, err) && has(err, "extensions are off"), "LOAD is refused");
    check(!exec(db, "SET autoload_known_extensions = true", n, err), "autoload cannot be turned back on");
    check(!exec(db, "SET lock_configuration = false", n, err), "the lock cannot be removed");
    check(!exec(db, "SET extension_directory = '" + dir.generic_string() + "'", n, err), "the extension folder cannot be changed");
    check(one(db, "SELECT * FROM 'https://example.invalid/x.parquet'")[0] == '!' && has(err, "httpfs"), "an https address is refused");
    check(exec(db, "SET threads = 2", n, err), "threads stays changeable");
    close(db);
    check(!is_open(db), "close");

    // ---- read-only
    OpenOptions ro;
    ro.read_only = true;
    const std::string file = (dir / "t.duckdb").string();
    check(!open(db, file, ro, err) && !fs::exists(file), "READONLY does not create a file");
    check(open(db, file, {}, err) && exec(db, "CREATE TABLE k AS SELECT 42 AS v", n, err), "write a database file");
    close(db);
    check(open(db, file, ro, err) && one(db, "SELECT v FROM k") == "42" && !exec(db, "DROP TABLE k", n, err), "READONLY reads and does not write");
    close(db);

    fs::remove_all(dir);
    std::cout << (g_fail ? "FAILED " : "PASSED ") << g_fail << "\n";
    return g_fail ? 1 : 0;
}
