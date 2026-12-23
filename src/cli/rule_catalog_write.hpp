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

#include <cstdint>
#include <string>
#include <vector>

namespace dottalk::constraints::rules::write {

// The longest DEFAULT the catalog holds (SYSRULE.DEF_VAL, SYSRULEBIND.DEF_VAL).
inline constexpr std::uint32_t kMaxDefaultLen = 40;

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

// P4 (R-f). Set or clear UNIQUE_FLG on TABLE.FIELD's binding in `schemas_dir`,
// keeping its rule and overrides. Clearing the flag on a binding that holds
// nothing else retires the row. `changed` reports a write.
bool set_unique(const std::string& schemas_dir, const std::string& table, const std::string& field,
                bool on, bool& changed, std::string& err);

// P4 (R-o, R142 "it inherits if measurable"). A copy of SRC_TABLE (in
// src_dir) written as DST_TABLE (in dst_dir) takes SRC_TABLE's bindings into
// the destination database's catalog, renamed to DST_TABLE. A named rule the
// destination cannot see is copied in, ORIGIN naming where it came from.
// Carries only into a database that keeps SYSRULE/SYSRULEBIND: anything else
// is reported in `why` with `skipped` set and nothing written.
struct CarryResult {
    int bindings = 0;            // bindings written at the destination
    int rules = 0;               // definitions copied in
    bool source_has_rules = false;
    bool source_is_catalog = false;
    bool skipped = false;
    std::string dest_dir;        // the destination's schemas folder, when there is one
    std::string why;             // why nothing was carried
};
bool carry_rules(const std::string& src_table, const std::string& src_dir,
                 const std::string& dst_table, const std::string& dst_dir,
                 CarryResult& out, std::string& err);

// Run carry_rules for a copy and print its one-line outcome. Prints nothing
// when the source has no rules, and nothing for a skip whose source keeps
// text rules (today's behaviour, pending the owner's ruling on text
// databases). Never fails the copy: the table was already written.
void carry_rules_and_report(const char* verb, const std::string& src_table, const std::string& src_dir,
                            const std::string& dst_table, const std::string& dst_dir,
                            bool without_rules = false);

// P4 (owner 2026-12-09, with ruling A). A copy would DROP rules when the
// source's own database keeps them in SYSRULE/SYSRULEBIND, binds SRC_TABLE,
// and the destination sits in no database at all. The copy verbs refuse that
// before writing anything unless WITHOUT RULES was given. A text-ruled source
// behaves as it always has (ruling A).
bool copy_would_drop_rules(const std::string& src_table, const std::string& src_dir,
                           const std::string& dst_dir);

// The folder carry_rules would write this table's bindings into, or "" when it
// would carry none (no bindings, no database there, or one that keeps text rules).
std::string carry_destination(const std::string& src_table, const std::string& src_dir,
                              const std::string& dst_dir);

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
