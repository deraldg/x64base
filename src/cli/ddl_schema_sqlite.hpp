// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: experimental

#pragma once
// DDL SCHEMA FROM SQLITE <db> TABLE <t> TO <schema.json> [OVERWRITE]
// (data formats lane M3, step S2). Writes a schema_json_v1 file for one
// SQLite table or view, read through a read-only connection.

#include <filesystem>
#include <string>

namespace cli_ddl {

// Returns true when the schema file was written. Prints its own report
// ("DDL SCHEMA: OK" or "DDL SCHEMA: REFUSED" plus one line per problem).
bool ddl_schema_from_sqlite(const std::filesystem::path& db,
                            const std::string& table,
                            const std::filesystem::path& out,
                            bool overwrite);

} // namespace cli_ddl
