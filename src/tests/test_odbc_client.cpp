// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: odbc_client
// owner: member.derald
// status: experimental
//
// AIF-205 C0: the ODBC client adapter (src/odbc_client).
//   Portable checks (always): connection-string parsing/masking/secret keys,
//   the read-only statement check (OC-c) and the SQL -> x64 type map (OC-d).
//   Live checks (only when this build links a driver manager AND a SQLite
//   ODBC driver is installed): connect read-only to a copy of the tracked
//   Chinook.db, list tables and columns, run SELECTs, refuse a DELETE before
//   it reaches the driver. Prints SKIPPED otherwise -- never a fake pass.

#include "odbc_client/odbc_client.hpp"

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace odbc_client;

static int g_fail = 0;
static void check(bool ok, const std::string& what)
{
    std::cout << (ok ? "PASS " : "FAIL ") << what << "\n";
    if (!ok) ++g_fail;
}

static void portable()
{
    std::vector<ConnPair> p;
    std::string err;
    check(parse_conn_string("DRIVER={SQL Server; x};SERVER=s1;PWD={a;b}}c};UID=u", p, err) && p.size() == 4,
          "parse: braces keep ';' and '}}'");
    check(p.size() == 4 && p[0].value == "SQL Server; x" && p[2].value == "a;b}c", "parse: brace values");
    check(!parse_conn_string("DRIVER={x", p, err), "parse: unterminated brace refused");
    const std::string m = mask_conn_string("DRIVER=x;UID=u;PWD=hunter2;Client_Secret=zz;AccessToken=t;");
    check(m.find("hunter2") == std::string::npos && m.find("zz") == std::string::npos &&
          m.find("=t;") == std::string::npos && m.find("UID=u") != std::string::npos, "mask: every secret becomes ***");
    check(is_secret_key("pwd") && is_secret_key("Password") && is_secret_key("client_secret") &&
          is_secret_key("AccessToken") && !is_secret_key("UID") && !is_secret_key("DATABASE"), "secret keys");
    check(is_persisting_key("SaveFile") && !is_persisting_key("DBQ"), "SAVEFILE is a persisting key");
    std::vector<ConnPair> j{{"DRIVER", "x64base ODBC (experimental)"}, {"DATABASE", "C:\\a b;c"}};
    std::vector<ConnPair> back;
    check(parse_conn_string(join_conn_string(j), back, err) && back.size() == 2 && back[1].value == "C:\\a b;c",
          "join -> parse round trip");
    check(driver_reads_local_files("SQLite3") && driver_reads_local_files("Microsoft Access Driver (*.mdb, *.accdb)") &&
          driver_reads_local_files("x64base ODBC (experimental)") && !driver_reads_local_files("ODBC Driver 18 for SQL Server") &&
          !driver_reads_local_files("PostgreSQL Unicode") && !driver_reads_local_files(""), "local-file drivers (fail-safe)");

    std::string why;
    check(read_only_statement("SELECT * FROM t", why), "ro: plain SELECT");
    check(read_only_statement("  with x as (select 1 a) select a from x;", why), "ro: WITH + trailing ;");
    check(read_only_statement("SELECT 'DROP TABLE t; DELETE' AS s, [update] FROM \"insert\" -- delete\n", why), "ro: words in quotes/comments ignored");
    check(!read_only_statement("DELETE FROM t", why), "ro: DELETE refused");
    check(!read_only_statement("SELECT * INTO t2 FROM t", why), "ro: SELECT INTO refused");
    check(!read_only_statement("SELECT 1; DROP TABLE t", why), "ro: second statement refused");
    check(!read_only_statement("WITH d AS (DELETE FROM t RETURNING *) SELECT * FROM d", why), "ro: data-modifying CTE refused");
    check(!read_only_statement("SELECT * FROM t FOR UPDATE", why), "ro: FOR UPDATE refused");
    check(!read_only_statement("EXEC sp_who", why), "ro: EXEC refused");
    check(!read_only_statement("SELECT 'abc", why), "ro: unterminated quote refused");
    check(!read_only_statement("   ", why), "ro: empty refused");

    check(land_type(12, 40, 0, "VARCHAR").text() == "C(40)", "map: VARCHAR(40) -> C(40)");
    check(land_type(-9, 300, 0, "NVARCHAR").text() == "M", "map: NVARCHAR(300) -> M");
    check(land_type(-9, 0, 0, "NVARCHAR").text() == "M", "map: NVARCHAR(MAX) -> M");
    check(land_type(-7, 1, 0, "BIT").text() == "L", "map: BIT -> L");
    check(land_type(5, 5, 0, "SMALLINT").text() == "N(6,0)", "map: SMALLINT -> N(6,0)");
    check(land_type(4, 10, 0, "INTEGER").text() == "I", "map: INTEGER -> I");
    check(land_type(-5, 19, 0, "BIGINT").text() == "N(20,0)", "map: BIGINT -> N(20,0)");
    check(land_type(3, 10, 2, "DECIMAL").text() == "N(12,2)", "map: DECIMAL(10,2) -> N(12,2)");
    check(land_type(3, 20, 6, "DECIMAL").text() == "N(20,6)", "map: DECIMAL(20,6) -> N(20,6) capped (x64base driver width)");
    check(!land_type(3, 38, 2, "DECIMAL").ok, "map: DECIMAL(38,2) refused");
    check(land_type(3, 19, 4, "money").text() == "Y", "map: money -> Y");
    check(land_type(8, 15, 0, "NUMERIC(10,2)").text() == "N(12,2)", "map: declared NUMERIC(10,2) wins over DOUBLE");
    check(land_type(8, 15, 0, "FLOAT").text() == "B", "map: DOUBLE -> B");
    check(land_type(91, 10, 0, "DATE").text() == "D", "map: DATE -> D");
    check(land_type(93, 23, 3, "DATETIME2").text() == "T", "map: TIMESTAMP -> T");
    check(land_type(93, 23, 3, "DATETIME2").note.rfind("milliseconds", 0) == 0, "map: TIMESTAMP keeps milliseconds");
    check(land_type(-155, 34, 7, "DATETIMEOFFSET").text() == "T", "map: DATETIMEOFFSET -> T (UTC)");
    check(land_type(-11, 36, 0, "UNIQUEIDENTIFIER").text() == "C(36)", "map: GUID -> C(36)");
    check(land_type(-3, 16, 0, "VARBINARY").text() == "W", "map: VARBINARY -> W");
    check(!land_type(-151, 0, 0, "geography").ok, "map: unknown type refused");

    check(valid_cred_target("pg-demo.1") && !valid_cred_target("a b") && !valid_cred_target(""), "cred target names");
    std::string s = "secret";
    wipe(s);
    check(s.empty(), "wipe clears");

    // C1: drivers that print a number without its leading zero (".5")
    check(tidy_number_text(".5") == "0.5" && tidy_number_text("-.25") == "-0.25", "tidy: leading zero added");
    check(tidy_number_text("12.5") == "12.5" && tidy_number_text("") == "" && tidy_number_text("0") == "0",
          "tidy: other text unchanged");
    check(is_numeric_sql_type(3) && is_numeric_sql_type(-5) && is_numeric_sql_type(8) &&
          !is_numeric_sql_type(12) && !is_numeric_sql_type(93), "numeric SQL types");
}

static void live(const char* chinook)
{
    if (!available()) { std::cout << "SKIPPED live: " << driver_manager_name() << "\n"; return; }
    std::vector<DriverEntry> drivers;
    std::string err;
    check(list_drivers(drivers, err), "live: list drivers");
    std::string sqlite;
    for (const auto& d : drivers)
        // unixODBC packages name it "SQLite3"; the Windows installer (sqliteodbc_w64.exe)
        // registers "SQLite3 ODBC Driver". Either is the same driver.
        if (d.name == "SQLite3" || d.name == "SQLite3 ODBC Driver") sqlite = d.name;
    if (sqlite.empty()) { std::cout << "SKIPPED live: no SQLite3 ODBC driver installed\n"; return; }
    std::error_code ec;
    const fs::path db = fs::temp_directory_path() / "odbc_client_test_chinook.db";
    fs::copy_file(chinook, db, fs::copy_options::overwrite_existing, ec);
    if (ec) { std::cout << "SKIPPED live: cannot copy " << chinook << ": " << ec.message() << "\n"; return; }

    Connection c;
    check(c.open("DRIVER={" + sqlite + "};DATABASE=" + db.string() + ";", err), "live: connect " + err);
    std::vector<TableEntry> t;
    check(c.tables("", "%", t, err) && t.size() == 11, "live: Chinook has 11 tables");
    std::vector<ColumnEntry> cols;
    check(c.columns("", "Invoice", cols, err) && cols.size() == 9, "live: Invoice has 9 columns");
    bool trunc = false;
    std::vector<Row> rows;
    check(c.query("SELECT count(*), sum(Total) FROM Invoice", 0, nullptr,
                  [&](const Row& r) { rows.push_back(r); }, trunc, err) && rows.size() == 1 &&
          rows[0][0].text == "412" && rows[0][1].text.rfind("2328.6", 0) == 0,
          "live: 412 invoices totalling 2328.60");
    rows.clear();
    check(c.query("SELECT Name FROM Artist WHERE ArtistId = 6", 0, nullptr,
                  [&](const Row& r) { rows.push_back(r); }, trunc, err) && rows.size() == 1 &&
          rows[0][0].text == "Ant\xC3\xB4nio Carlos Jobim", "live: UTF-8 text survives");
    rows.clear();
    check(c.query("SELECT InvoiceId FROM Invoice", 3, nullptr, [&](const Row& r) { rows.push_back(r); }, trunc, err) &&
          rows.size() == 3 && trunc, "live: row cap reports truncation");
    rows.clear();
    check(c.query("SELECT BillingState FROM Invoice WHERE InvoiceId = 404", 0, nullptr,
                  [&](const Row& r) { rows.push_back(r); }, trunc, err) && rows.size() == 1 && rows[0][0].null,
          "live: NULL is NULL, not blank");
    check(!c.query("DELETE FROM Invoice", 0, nullptr, nullptr, trunc, err) && err.find("read-only") != std::string::npos,
          "live: DELETE refused before the driver");
    rows.clear();
    check(c.query("SELECT count(*) FROM Invoice", 0, nullptr, [&](const Row& r) { rows.push_back(r); }, trunc, err) &&
          rows.size() == 1 && rows[0][0].text == "412", "live: still 412 rows after the refused DELETE");
    std::vector<std::string> pk;
    check(c.primary_keys("", "Invoice", pk, err) && pk.size() == 1 && pk[0] == "InvoiceId",
          "live: Invoice primary key is InvoiceId");
    std::vector<IndexEntry> ix;
    check(c.indexes("", "Invoice", ix, err) && !ix.empty(), "live: Invoice has indexes");
    check(c.quote_identifier("Invoice", err).size() > 7, "live: identifier quoted");
    rows.clear();
    check(c.query("SELECT CAST(0.5 AS NUMERIC) FROM Invoice WHERE InvoiceId = 1", 0, nullptr,
                  [&](const Row& r) { rows.push_back(r); }, trunc, err) && rows.size() == 1 &&
          !rows[0][0].text.empty() && rows[0][0].text[0] != '.', "live: no bare leading dot");
    c.close();
    fs::remove(db, ec);
}

int main(int argc, char** argv)
{
    portable();
    live(argc > 1 ? argv[1] : "dottalkpp/data/systems/chinook/sqlite/Chinook.db");
    std::cout << (g_fail ? "FAILED " : "OK ") << g_fail << " failure(s)\n";
    return g_fail ? 1 : 0;
}
