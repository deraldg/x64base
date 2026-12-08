// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// rule_catalog_write.hpp
// Writers for the per-database RULE catalog (AIF-184): SYSRULE and SYSRULEBIND,
// two x64 tables in <db>/schemas, plus RULE IMPORT (text -> tables) and RULE
// EXPORT (tables -> text). CLI only: the ODBC driver compiles the reader
// (rule_catalog.hpp) and never this file.
//
// HISTORY IS A SUPERSEDE CHAIN (R-l). A change never edits a row: the live row
// gets ACTIVE = F and a new row is appended with ACTIVE = T. Writing a value
// identical to the live row writes nothing. Every mutation holds the table's
// FLOCK (cli::fence::TableFence) for its whole read-decide-write.

#pragma once

#include "cli/rule_catalog.hpp"

#include <string>
#include <vector>

namespace dottalk::constraints::rules::write {

struct Report {
    int rules_written = 0;
    int rules_unchanged = 0;
    int bindings_written = 0;
    int bindings_unchanged = 0;
    std::vector<std::string> notes;     // printed by the caller, in order
};

// Create SYSRULE.dbf / SYSRULEBIND.dbf in `schemas_dir` when absent.
bool ensure_catalog(const std::string& schemas_dir, std::string& err);

// Supersede-or-append one rule definition (by name). `changed` reports a write.
bool put_rule(const std::string& schemas_dir, const RuleDef& r, bool& changed, std::string& err);

// Retire a rule. Refused while an active binding in this database names it.
bool drop_rule(const std::string& schemas_dir, const std::string& name, std::string& err);

// Supersede-or-append one binding (by table + field).
bool put_binding(const std::string& schemas_dir, const Binding& b, bool& changed, std::string& err);

// Retire a binding. `found` is false when there was none.
bool drop_binding(const std::string& schemas_dir, const std::string& table,
                  const std::string& field, bool& found, std::string& err);

// RULE IMPORT: read this database's rules.meta and tables/*.rules and write
// them into its catalog. Re-running is a no-op for unchanged rows.
bool import_text(const std::string& schemas_dir, Report& rep, std::string& err);

// RULE EXPORT: write the catalog's active rows as rules.meta and one
// <TABLE>.rules per table under `out_schemas_dir` (lossless: overrides are
// written inline, R-e). Refuses to replace an existing file unless `confirm`.
bool export_text(const std::string& schemas_dir, const std::string& out_schemas_dir,
                 bool confirm, Report& rep, std::string& err);

// P3 (R-n). Write into `out_schemas_dir` (a scratch folder the caller owns)
// the FLAT catalog for `tables`: every live binding each table has in its own
// database, plus every rule those bindings name, copied from wherever in the
// chain it is defined, ORIGIN naming that folder. No history. Writes nothing
// when no table has a binding (rep.bindings_written stays 0).
struct FlatSource {
    std::string table;       // logical table name, any case
    std::string table_dir;   // folder the table lives in (start of its chain)
};
bool derive_flat_catalog(const std::vector<FlatSource>& tables, const std::string& out_schemas_dir,
                         Report& rep, std::string& err);

} // namespace dottalk::constraints::rules::write
