// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: IMPORTSQL entry points shared with DDL SEED and ODBC IMPORT
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace xbase
{
    class DbArea;
}

void cmd_IMPORTSQL(xbase::DbArea& area, std::istringstream& iss);
// True when the last cmd_IMPORTSQL call was a FILE import that ended in
// "IMPORT: OK" (AIF-206; read by DDL CREATE ... SEED CSV).
bool importsql_last_file_ok();
void cmd_EXPORTSQL(xbase::DbArea& area, std::istringstream& iss);

// EXTERNAL ROW SOURCES (AIF-205 C1, ODBC client lane, 2026-12-16 PT). A
// component that is not always built (the ODBC command lives in the EXTERNAL
// component) plugs a row reader into IMPORTSQL FILE ... FORMAT <NAME> instead
// of writing rows itself, so its rows go through the one writer: pass one,
// per-value typing, the primary-key policy, all-or-nothing, memo and index
// upkeep (ruling OC-b: "land like IMPORTSQL, never a second writer").
//   IMPORTSQL FILE <source> TO <table> FORMAT <NAME> <spec ...>
// <spec> is the rest of the line after the format name (FORMAT must be the
// last option). Columns map to fields by name, exactly as FORMAT SQLITE does;
// a column that matches no field is refused; NULL into a field not declared
// NULL is stored blank and counted (ruling S-c).
namespace importsql_ext
{
    struct Rows
    {
        std::vector<std::string> columns;
        std::vector<std::vector<std::optional<std::string>>> rows;   // nullopt = NULL
        // DQ-0084 B3b: one flag per column; true = the column is binary and its
        // cells hold the raw bytes. A binary column goes only into a BLOB field
        // (W), and a W field takes only a binary column (text is not bytes).
        // Empty = no column is binary.
        std::vector<bool> binary;
    };
    // Returns false with `error` set to refuse the whole import.
    using Reader = bool (*)(const std::string& source, const std::string& spec,
                            Rows& out, std::string& error);
    // What the source is, for provenance (<T>.load.json source{} under DDL
    // CREATE ... SEED). Never a secret: the ODBC describer masks passwords.
    using Describer = std::vector<std::pair<std::string, std::string>> (*)(const std::string& source);
    void register_format(const std::string& name, Reader reader, Describer describer = nullptr);
    bool format_registered(const std::string& name);
    // Empty when the format has no describer or is not registered.
    std::vector<std::pair<std::string, std::string>> describe_source(const std::string& name,
                                                                     const std::string& source);
}
