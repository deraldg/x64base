// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: supported

// src/cli/export_sqlite.hpp -- EXPORT ... SQLITE TABLE <t> (lane M3, step S4).
#pragma once

#include <string>

namespace xbase { class DbArea; }

namespace cli_export {

// Write the rows of `area` into table `table` of the SQLite database at
// `db_path`. Rulings S-a..S-e (AIF-206 section 4a): one table per call; each
// x64 field gets a declared type that DDL SCHEMA FROM SQLITE maps back; blank
// N/F/I/B/Y/D/L/T and NULL become SQLite NULL; memo fields export their text
// (strict); an existing table is refused unless `replace`. All or nothing: a
// new database file is written under a side name and renamed into place, an
// existing one is changed inside one transaction and rolled back on refusal.
// Prints its own result lines. Returns true when rows were written.
bool export_area_to_sqlite(xbase::DbArea& area,
                           const std::string& db_path,
                           const std::string& table,
                           bool replace,
                           bool restore_cursors);

} // namespace cli_export
