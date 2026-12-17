// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: SYSODBCSRC SYSODBCIMP
// project: project.x64base.odbc
// lane: AIF-205
// owner: member.derald
// status: supported

// odbc_catalog.hpp
// The ODBC client's two catalog tables (AIF-205, scoping doc section 8), kept in
// the current database's SCHEMAS folder like SYSRULE / SYSRULEBIND:
//
//   SYSODBCSRC  saved connections (ODBC CONNECT ... SAVE, ODBC FORGET). History
//               is a supersede chain: a change never edits a row; the live row
//               gets ACTIVE = F and a new row is appended with ACTIVE = T.
//               Saving a value identical to the live row writes nothing.
//   SYSODBCIMP  import history: one row per ODBC IMPORT that reached a live
//               connection, OK or REFUSED. Append-only.
//
// NO SECRETS IN EITHER TABLE. Keywords are the non-secret KEY=value pairs
// CONNECT already accepted (a secret key is refused before this is reached);
// a password stays in the OS credential store and only its target name is kept.
//
// The tables are created on first use through the engine's own DDL: the
// schema_json_v1 text below is written as <TABLE>.schema.json beside the table
// and DDL CREATE DBF X64 ... FROM it runs (dogfooding; one definition).
// Every write holds the table's FLOCK (cli::fence::TableFence).
//
// CLI only (the EXTERNAL component): the x64base ODBC driver never compiles it.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace dottalk::odbc_catalog {

struct SavedSource {
    std::string alias;
    std::string form;        // DSN or DRIVER
    std::string name;        // the DSN or driver name
    std::vector<std::pair<std::string, std::string>> keywords;  // non-secret only
    std::string cred_target; // credential-store target name, or empty
    bool entra = false;      // AUTH ENTRA
};

struct ImportRecord {
    std::string alias;
    std::string source_table;   // empty for a QUERY import
    std::string query;          // the SELECT, for a QUERY import (memo)
    std::string target;         // the x64 table path
    std::string mode;           // CREATE or APPEND
    std::uint64_t rows = 0;     // rows landed (APPEND: rows added)
    int columns = 0;
    bool ok = false;
    std::string message;        // refusal / failure text, or empty
    std::string load_json;      // <T>.load.json path when one was written
};

// The schema_json_v1 text of each table (also what --print shows in docs).
const char* sysodbcsrc_schema_json();
const char* sysodbcimp_schema_json();

// Create the table in `schemas_dir` through DDL CREATE when absent.
bool ensure_table(xbase::DbArea& area, const std::string& schemas_dir, const char* table, std::string& err);

// SYSODBCSRC: supersede-or-append the saved row for s.alias. `changed` = a row was written.
bool save_source(xbase::DbArea& area, const std::string& schemas_dir, const SavedSource& s,
                 bool& changed, std::string& err);

// SYSODBCSRC: the live saved row for `alias`. `found` false when none (or no table).
bool load_source(const std::string& schemas_dir, const std::string& alias, SavedSource& out,
                 bool& found, std::string& err);

// SYSODBCSRC: retire the live row for `alias`. `found` false when there was none.
bool forget_source(const std::string& schemas_dir, const std::string& alias, bool& found, std::string& err);

// SYSODBCIMP: append one history row.
bool record_import(xbase::DbArea& area, const std::string& schemas_dir, const ImportRecord& r, std::string& err);

} // namespace dottalk::odbc_catalog
