// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: the DUCKDB command (optional DuckDB library, loaded at run time)
// project: project.x64base.runtime
// lane: duckdb_optional
// owner: member.derald
// status: experimental

// src/cli/cmd_duckdb.cpp
// DotTalk++: DUCKDB command, the counterpart of SQLITE for DuckDB
// (https://duckdb.org, MIT, Stichting DuckDB Foundation).
//
// DuckDB is optional to build (DOTTALK_WITH_DUCKDB) and optional to download:
// nothing links to it, and without the library this command says how to get it.
// SQLSEL does not use it; DuckDB stays the independent check on SQLSEL.

// @dottalk.usage v1
// owner: DOT|DUCKDB
// command: DUCKDB
// category: sql
// status: experimental
// noargs: report
// effect: mixed
// mutates: duckdb-connection external-duckdb-db external-files
// usage-access: DUCKDB USAGE
// summary:
//   Optional DuckDB command: open a DuckDB database or an in-memory one, look
//   at its tables, run queries (also over CSV, Parquet and JSON files), and
//   run statements. Needs the DuckDB library, a separate download.
//
// usage:
//   DUCKDB
//   DUCKDB USAGE
//   DUCKDB STATUS
//   DUCKDB VERSION
//   DUCKDB OPEN <file> [READONLY]
//   DUCKDB OPEN :memory:
//   DUCKDB DB <file> [READONLY]
//   DUCKDB TABLES
//   DUCKDB COLUMNS <table>
//   DUCKDB SCHEMA [table-or-view]
//   DUCKDB LIST <table> [limit]
//   DUCKDB SELECT <sql>
//   DUCKDB EXEC <sql>
//   DUCKDB CLOSE
//
// notes:
//   DUCKDB with no arguments reports the library and connection status.
//   The library is not part of the dottalkpp download. STATUS says whether it is installed and where it is looked for; tools/duckdb/Get-DuckDB.ps1 (Windows) or get_duckdb.sh (Linux, macOS) fetches the pinned release and checks its SHA-256.
//   DOTTALK_DUCKDB_LIB=<full path> uses another copy of the library.
//   OPEN creates the file if needed; READONLY never does.
//   SELECT shows at most 200 rows and reads no more than it shows. NULL prints as NULL.
//   SELECT takes one row-returning statement: SELECT, WITH, FROM, VALUES, DESCRIBE, SHOW or SUMMARIZE. "DUCKDB SELECT * FROM t" and "DUCKDB SELECT SELECT * FROM t" are the same.
//   EXEC runs one or more statements and stops at the first that fails.
//   Extensions are off: DuckDB downloads and loads nothing, so http and s3 addresses are refused. INSTALL and LOAD are refused.
//   DuckDB's memory limit is set to the engine memory budget (SET MEMORY) when OPEN runs.
//   SQLSEL never uses DuckDB.
//
// examples:
//   DUCKDB OPEN :memory:
//   DUCKDB SELECT * FROM 'sales.parquet' LIMIT 10
//   DUCKDB EXEC CREATE TABLE s AS SELECT * FROM read_csv('sales.csv')
//   DUCKDB SELECT region, sum(amount) FROM s GROUP BY region
//
// risk:
//   loads_library: every verb except USAGE (DuckDB, from the program folder or DOTTALK_DUCKDB_LIB)
//   opens_duckdb_db: OPEN DB
//   closes_duckdb_db: CLOSE
//   reads_duckdb_db: SELECT TABLES SCHEMA LIST COLUMNS
//   reads_files: SELECT and EXEC, for files named in the SQL
//   writes_duckdb_db: EXEC depending on SQL
//   writes_files: EXEC with COPY TO or EXPORT DATABASE
//   network_access: no
//   mutates_native_table_data: no
//
// related:
//   SQLITE
//   ODBC
//   SQLSEL
//   EXPORT
//

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "cli/memory_budget.hpp"
#include "duckdb/duckdb_adapter.hpp"
#include "textio.hpp"
#include "xbase.hpp"

namespace {

namespace ddb = dottalk::duckdb;

constexpr std::size_t kMaxRows = 200;
constexpr std::size_t kMaxMetaRows = 500;

struct Session {
    ddb::DuckDb db;
    std::string path;
    bool read_only{false};
    // QUIT with a database open still checkpoints it, so no .wal file is left.
    ~Session() { ddb::close(db); }
};

Session& session()
{
    static Session s;
    return s;
}

void close_session()
{
    Session& s = session();
    ddb::close(s.db);
    s.path.clear();
    s.read_only = false;
}

std::string rest_of(std::istringstream& args)
{
    std::string rest;
    std::getline(args, rest);
    return textio::trim(rest);
}

// Takes READONLY off the end of an OPEN argument. A file name with spaces is
// kept whole: only a separate last word counts.
bool take_readonly(std::string& s)
{
    const auto pos = s.find_last_of(" \t");
    if (pos == std::string::npos || textio::up(s.substr(pos + 1)) != "READONLY") return false;
    s = textio::trim(s.substr(0, pos));
    return true;
}

void print_usage()
{
    std::cout <<
        "DUCKDB\n"
        "  Optional DuckDB integration (https://duckdb.org, MIT license).\n\n"
        "Usage:\n"
        "  DUCKDB                              library and connection status\n"
        "  DUCKDB USAGE | STATUS | VERSION\n"
        "  DUCKDB OPEN <file> [READONLY]       open a database (created if needed)\n"
        "  DUCKDB OPEN :memory:\n"
        "  DUCKDB TABLES\n"
        "  DUCKDB COLUMNS <table>\n"
        "  DUCKDB SCHEMA [table-or-view]\n"
        "  DUCKDB LIST <table> [limit]\n"
        "  DUCKDB SELECT <sql>                 at most " << kMaxRows << " rows are shown\n"
        "  DUCKDB EXEC <sql>\n"
        "  DUCKDB CLOSE\n\n"
        "Examples:\n"
        "  DUCKDB OPEN :memory:\n"
        "  DUCKDB SELECT * FROM 'sales.parquet' LIMIT 10\n"
        "  DUCKDB EXEC CREATE TABLE s AS SELECT * FROM read_csv('sales.csv')\n"
        "  DUCKDB SELECT region, sum(amount) FROM s GROUP BY region\n\n"
        "Notes:\n"
        "  - The DuckDB library is a separate download. DUCKDB STATUS shows whether it is installed.\n"
        "  - Extensions and network addresses are off.\n"
        "  - SQLSEL never uses DuckDB.\n";
}

void print_get_it()
{
    std::cout << "  To install DuckDB " << ddb::kPinnedVersion << ":\n"
#if defined(_WIN32)
              << "    unzip the DuckDB add-on from the x64base release page over your x64base folder, or\n"
              << "    run tools\\duckdb\\Get-DuckDB.ps1 from the source tree.\n"
#else
              << "    run tools/duckdb/get_duckdb.sh from the source tree.\n"
#endif
              << "  Everything else in DotTalk++ works without it.\n";
}

bool need_library(const char* verb)
{
    std::string err;
    if (ddb::load_library(err)) return true;
    std::cout << "DUCKDB " << verb << ": " << err << "\n";
    if (ddb::built_in()) print_get_it();
    return false;
}

void print_status()
{
    std::string err;
    if (!ddb::load_library(err)) {
        std::cout << "DUCKDB: " << err << "\n";
        if (ddb::built_in()) print_get_it();
        return;
    }
    std::cout << "DUCKDB: DuckDB " << ddb::library_version() << " from " << ddb::library_path() << "\n";
    if (ddb::library_version() != ddb::kPinnedVersion) {
        std::cout << "  note: this build was tested with " << ddb::kPinnedVersion << "\n";
    }
    const Session& s = session();
    if (ddb::is_open(s.db)) {
        std::cout << "  open: " << s.path << (s.read_only ? " (read-only)" : "") << "\n";
    } else {
        std::cout << "  no database is open (DUCKDB OPEN <file>|:memory:)\n";
    }
}

bool need_open(const std::string& verb)
{
    if (ddb::is_open(session().db)) return true;
    if (!need_library(verb.c_str())) return false;
    std::cout << "DUCKDB " << verb << ": no database is open (DUCKDB OPEN <file>|:memory:)\n";
    return false;
}

const std::string& shown(const ddb::Cell& c)
{
    static const std::string kNull = "NULL";
    return c.is_null ? kNull : c.text;
}

void print_table(const ddb::TextResult& t, std::size_t max_rows)
{
    if (t.rows.empty()) {
        std::cout << "(no rows)\n";
        return;
    }
    std::vector<std::size_t> w;
    for (const auto& c : t.cols) w.push_back(c.size());
    for (const auto& r : t.rows)
        for (std::size_t i = 0; i < w.size(); ++i) w[i] = std::max(w[i], shown(r[i]).size());

    const auto line = [&](auto&& cell) {
        for (std::size_t i = 0; i < w.size(); ++i) {
            if (i) std::cout << " | ";
            std::cout << std::left << std::setw(static_cast<int>(w[i])) << cell(i);
        }
        std::cout << "\n";
    };
    line([&](std::size_t i) { return t.cols[i]; });
    for (std::size_t i = 0; i < w.size(); ++i) std::cout << (i ? "-+-" : "") << std::string(w[i], '-');
    std::cout << "\n";
    for (const auto& r : t.rows) line([&](std::size_t i) { return shown(r[i]); });
    if (t.truncated) std::cout << "... (truncated at " << max_rows << " rows)\n";
}

void run_query(const std::string& verb, const std::string& sql, std::size_t max_rows)
{
    if (!need_open(verb)) return;
    ddb::TextResult t;
    std::string err;
    if (!ddb::select_text(session().db, sql, max_rows, t, err)) {
        std::cout << "DUCKDB " << verb << " failed: " << err << "\n";
        if (err == "not a row-returning query") std::cout << "  use DUCKDB EXEC for it\n";
        return;
    }
    print_table(t, max_rows);
}

// "DUCKDB SELECT <sql>": the SQL may start with its own verb (as SQLITE SELECT
// takes it) or carry on from the word SELECT.
std::string select_sql(const std::string& rest)
{
    std::string first;
    for (char c : rest) {
        if (!std::isalpha(static_cast<unsigned char>(c))) break;
        first += c;
    }
    first = textio::up(first);
    for (const char* v : {"SELECT", "WITH", "FROM", "VALUES", "DESCRIBE", "SHOW", "SUMMARIZE"})
        if (first == v) return rest;
    return "SELECT " + rest;
}

void run_open(std::istringstream& args)
{
    std::string path = rest_of(args);
    const bool read_only = take_readonly(path);
    path = textio::unquote(path);
    if (path.empty()) {
        std::cout << "Usage: DUCKDB OPEN <file> [READONLY] | :memory:\n";
        return;
    }
    if (!need_library("OPEN")) return;

    ddb::OpenOptions opt;
    opt.read_only = read_only;
    opt.memory_limit_bytes = cli::membudget::budget_bytes();

    Session& s = session();
    close_session();
    std::string err;
    if (!ddb::open(s.db, path, opt, err)) {
        std::cout << "DUCKDB OPEN failed: " << err << "\n";
        return;
    }
    s.path = path;
    s.read_only = read_only;
    std::cout << "DUCKDB: opened " << path << (read_only ? " (read-only)" : "") << "\n";
}

void run_list(std::istringstream& args)
{
    std::string table = rest_of(args);
    std::size_t limit = 20;
    const auto pos = table.find_last_of(" \t");
    if (pos != std::string::npos) {
        const std::string last = table.substr(pos + 1);
        if (last.size() < 10 && std::all_of(last.begin(), last.end(), [](unsigned char c) { return std::isdigit(c); })) {
            limit = std::clamp<std::size_t>(std::stoul(last), 1, kMaxRows);
            table = textio::trim(table.substr(0, pos));
        }
    }
    table = textio::unquote(table);
    if (table.empty()) {
        std::cout << "Usage: DUCKDB LIST <table> [limit]\n";
        return;
    }
    run_query("LIST", "SELECT * FROM " + ddb::quote_ident(table) + " LIMIT " + std::to_string(limit), limit);
}

} // namespace

void cmd_DUCKDB(xbase::DbArea& /*A*/, std::istringstream& args)
{
    std::string sub;
    if (!(args >> sub)) {
        print_status();
        return;
    }
    sub = textio::up(sub);

    if (sub == "USAGE" || sub == "HELP" || sub == "?") {
        print_usage();
    } else if (sub == "STATUS") {
        print_status();
    } else if (sub == "VERSION") {
        if (need_library("VERSION")) std::cout << "DuckDB: " << ddb::library_version() << "\n";
    } else if (sub == "OPEN" || sub == "DB") {
        run_open(args);
    } else if (sub == "CLOSE") {
        close_session();
        std::cout << "DUCKDB: closed\n";
    } else if (sub == "TABLES") {
        run_query("TABLES",
                  "SELECT table_schema AS schema, table_name AS name, table_type AS type "
                  "FROM information_schema.tables ORDER BY 1, 2", kMaxMetaRows);
    } else if (sub == "COLUMNS" || sub == "COLS") {
        const std::string table = textio::unquote(rest_of(args));
        if (table.empty()) std::cout << "Usage: DUCKDB COLUMNS <table>\n";
        else run_query("COLUMNS", "DESCRIBE " + ddb::quote_ident(table), kMaxMetaRows);
    } else if (sub == "SCHEMA") {
        const std::string name = textio::unquote(rest_of(args));
        const std::string where =
            name.empty() ? "" : " AND lower(name) = lower(" + ddb::quote_literal(name) + ")";
        run_query("SCHEMA",
                  "SELECT type, name, sql FROM (SELECT 'table' AS type, table_name AS name, sql, internal FROM duckdb_tables() "
                  "UNION ALL SELECT 'view', view_name, sql, internal FROM duckdb_views()) "
                  "WHERE NOT internal" + where + " ORDER BY type, name", kMaxMetaRows);
    } else if (sub == "LIST") {
        run_list(args);
    } else if (sub == "SELECT") {
        const std::string sql = rest_of(args);
        if (sql.empty()) std::cout << "Usage: DUCKDB SELECT <sql>\n";
        else run_query("SELECT", select_sql(sql), kMaxRows);
    } else if (sub == "EXEC") {
        const std::string sql = rest_of(args);
        if (sql.empty()) {
            std::cout << "Usage: DUCKDB EXEC <sql>\n";
            return;
        }
        if (!need_open("EXEC")) return;
        std::uint64_t changed = 0;
        std::string err;
        if (!ddb::exec(session().db, sql, changed, err)) {
            std::cout << "DUCKDB EXEC failed: " << err << "\n";
            return;
        }
        std::cout << "OK";
        if (changed) std::cout << " (" << changed << (changed == 1 ? " row" : " rows") << " changed)";
        std::cout << "\n";
    } else {
        std::cout << "DUCKDB: unknown subcommand: " << sub << " (see DUCKDB USAGE)\n";
    }
}
