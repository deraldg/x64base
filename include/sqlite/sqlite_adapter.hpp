// @dottalk.file v1
// subsystem: sqlite
// layer: header
// owns: SQLite adapter: read-only open, typed cells, parameter binding, transactions (data formats M3)
// project: project.x64base.runtime
// lane: AIF-206
// owner: member.derald
// status: supported

#pragma once
// sqlite_adapter.hpp
// Minimal SQLite wrapper for DotTalk++.
//
// Goals:
//  - Keep SQLite C headers out of most translation units.
//  - Provide a small, stable surface for cmd_sqlite.cpp and future import/export.
//  - Avoid exceptions across module boundaries; return bool + error string.
//
// Build flag:
//   - Define DOTTALK_SQLITE_AVAILABLE=1 when sqlite3 is linked.

#include <functional>
#include <string>
#include <vector>

namespace dottalk::sqlite {

struct SqliteDb {
    void* handle{nullptr}; // sqlite3*
};

using Row  = std::vector<std::string>;
using Cols = std::vector<std::string>;

// Open/Close
bool sqlite_open(SqliteDb& db, const std::string& path, std::string& err);
void sqlite_close(SqliteDb& db) noexcept;

// Execute a non-SELECT statement (CREATE/INSERT/UPDATE/DELETE, etc.)
bool sqlite_exec(SqliteDb& db, const std::string& sql, std::string& err);

// Query rows. Calls on_row for each row. Returns false on any SQLite error.
//
// Notes:
//  - The Cols vector is stable across all callbacks for a single query.
//  - Values are returned as UTF-8 text via sqlite3_column_text().
//    NULL -> empty string.
bool sqlite_query_cols(
    SqliteDb& db,
    const std::string& sql,
    const std::function<void(const Cols& cols, const Row& row)>& on_row,
    std::string& err);

// Back-compat (no columns)
bool sqlite_query(
    SqliteDb& db,
    const std::string& sql,
    const std::function<void(const Row& row)>& on_row,
    std::string& err);

// Introspection
bool sqlite_is_open(const SqliteDb& db) noexcept;
std::string sqlite_version();

// ---------------------------------------------------------------------------
// Typed access (data formats lane M3, step S1). Added for IMPORTSQL FORMAT
// SQLITE, DDL SCHEMA FROM SQLITE and EXPORT TYPE SQLITE; the text-only calls
// above keep their behaviour for SQLITE, BIBLETALK and ERP.
// ---------------------------------------------------------------------------

// How sqlite_open_mode opens the file.
//   ReadOnly        : SQLITE_OPEN_READONLY. A missing file is an error, never
//                     an empty new database (an import path typo must fail).
//   ReadWrite       : an existing file only.
//   ReadWriteCreate : what sqlite_open does (creates the file if needed).
enum class OpenMode { ReadOnly, ReadWrite, ReadWriteCreate };

bool sqlite_open_mode(SqliteDb& db, const std::string& path, OpenMode mode,
                      std::string& err);

// SQLite's five storage classes (sqlite3_column_type).
enum class CellKind { Null, Integer, Real, Text, Blob };

const char* cell_kind_name(CellKind k) noexcept;   // "NULL", "INTEGER", ...

// One typed value, read from a row or bound to a statement.
//   Integer : i holds the value; text holds its decimal form.
//   Real    : r holds the value; text holds SQLite's own text rendering
//             (sqlite3_column_text) so callers never reformat a double.
//   Text    : text holds the UTF-8 bytes exactly (embedded NULs kept).
//   Blob    : text holds the raw bytes.
//   Null    : nothing.
struct Cell {
    CellKind kind{CellKind::Null};
    long long i{0};
    double r{0.0};
    std::string text;

    static Cell null() { return Cell{}; }
    static Cell integer(long long v);
    static Cell real(double v);
    static Cell text_value(std::string v);
    static Cell blob(std::string bytes);
};

using TypedRow = std::vector<Cell>;

// Result columns: name and declared type (sqlite3_column_decltype; "" for an
// expression column or a column declared without a type).
struct ColumnInfo {
    std::string name;
    std::string decltype_text;
};
using TypedCols = std::vector<ColumnInfo>;

// Run one statement with optional bound parameters (?1, ?2, ...) and pass
// each row to on_row. on_row returns false to stop early (not an error).
// The statement is stepped one row at a time; nothing is buffered here.
bool sqlite_query_typed(
    SqliteDb& db,
    const std::string& sql,
    const std::vector<Cell>& params,
    const std::function<bool(const TypedCols& cols, const TypedRow& row)>& on_row,
    std::string& err);

// A prepared statement kept open for repeated execution (export INSERTs).
struct SqliteStmt {
    void* handle{nullptr};   // sqlite3_stmt*
    void* db{nullptr};       // sqlite3*
};

bool sqlite_prepare(SqliteDb& db, const std::string& sql, SqliteStmt& stmt,
                    std::string& err);
int  sqlite_param_count(const SqliteStmt& stmt) noexcept;
// Bind every parameter (values.size() must equal sqlite_param_count), step the
// statement to completion (a row-returning statement is an error), then reset
// it and clear its bindings for the next call.
bool sqlite_run_bound(SqliteStmt& stmt, const std::vector<Cell>& values,
                      std::string& err);
void sqlite_finalize(SqliteStmt& stmt) noexcept;

// Transactions. begin uses BEGIN IMMEDIATE so a writer learns about a lock
// at the start, not at COMMIT.
bool sqlite_begin(SqliteDb& db, std::string& err);
bool sqlite_commit(SqliteDb& db, std::string& err);
bool sqlite_rollback(SqliteDb& db, std::string& err);

// "name" with embedded double quotes doubled (SQL standard identifier quoting).
std::string sqlite_quote_ident(const std::string& name);

} // namespace dottalk::sqlite
