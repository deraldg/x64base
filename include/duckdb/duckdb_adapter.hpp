// @dottalk.file v1
// subsystem: duckdb
// layer: header
// owns: DuckDB adapter: run-time loading of the DuckDB library, open/close, capped text queries, statements
// project: project.x64base.runtime
// lane: duckdb_optional
// owner: member.derald
// status: experimental

#pragma once
// duckdb_adapter.hpp
// Minimal DuckDB wrapper for DotTalk++, the counterpart of sqlite_adapter.hpp.
//
// OPTIONAL TWICE (owner 2026-12-22 PT: "it can be build optional"; "sqlite and
// bibletalk are build optional/download optional"):
//   build    : DOTTALK_WITH_DUCKDB=OFF compiles the stubs only
//              (DOTTALK_DUCKDB_AVAILABLE=0). The ON build needs one vendored
//              header (third_party/duckdb/duckdb.h) and no DuckDB library.
//   download : nothing links to DuckDB. The library is loaded the first time
//              it is needed, so dottalkpp starts and runs without it.
//
// NOT A SQLSEL BACKEND. SQLSEL never calls this adapter. DuckDB is the
// independent check on SQLSEL's answers, and it stays independent.
//
// Goals (as sqlite_adapter.hpp): keep DuckDB's C header out of every other
// translation unit; return bool + error string, never throw.

#include <cstdint>
#include <string>
#include <vector>

namespace dottalk::duckdb {

// The DuckDB release the vendored header and tools/duckdb/Get-DuckDB.* name.
inline constexpr const char* kPinnedVersion = "v2.0.1";

struct DuckDb {
    void* database{nullptr};     // duckdb_database
    void* connection{nullptr};   // duckdb_connection
};

struct OpenOptions {
    bool read_only{false};
    std::uint64_t memory_limit_bytes{0};   // 0 = DuckDB's own default
};

// A cell is text (DuckDB's own VARCHAR cast) or SQL NULL.
struct Cell {
    bool is_null{true};
    std::string text;
};
using Row = std::vector<Cell>;

struct TextResult {
    std::vector<std::string> cols;
    std::vector<Row> rows;
    bool truncated{false};       // more rows existed than max_rows
};

// False when this build was made with DOTTALK_WITH_DUCKDB=OFF.
bool built_in() noexcept;

// Load the library (once; a later call returns the first answer, except that a
// failed load is tried again). Order: DOTTALK_DUCKDB_LIB (a full path), then
// the folder of the running program, then (not on Windows) the system loader.
bool load_library(std::string& err);
bool library_loaded() noexcept;
std::string library_path();      // where it was loaded from; "" = not loaded
std::string library_version();   // "v2.0.1"; "" = not loaded
std::string expected_library_file();  // <program folder>/duckdb.dll, for messages

// path is a file or ":memory:". read_only never creates a file.
// Every connection is opened with extension download, autoload and community
// extensions off and the configuration locked: DuckDB reaches no network from
// here. memory_limit, threads and a few harmless settings stay changeable.
bool open(DuckDb& db, const std::string& path, const OpenOptions& opt, std::string& err);
void close(DuckDb& db) noexcept;
bool is_open(const DuckDb& db) noexcept;

// One row-returning statement (SELECT, WITH, FROM, VALUES, DESCRIBE, SHOW,
// SUMMARIZE). Anything else, or a second statement, is refused before it runs.
// At most max_rows rows are read.
bool select_text(DuckDb& db, const std::string& sql, std::size_t max_rows,
                 TextResult& out, std::string& err);

// One or more statements, each checked and then run in order; it stops at the
// first failure. INSTALL, LOAD and other extension statements are refused.
// rows_changed is the last statement's count.
bool exec(DuckDb& db, const std::string& sql, std::uint64_t& rows_changed, std::string& err);

std::string quote_ident(const std::string& name);     // "a""b"
std::string quote_literal(const std::string& value);  // 'a''b'

} // namespace dottalk::duckdb
