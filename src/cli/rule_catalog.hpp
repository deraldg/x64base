// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// rule_catalog.hpp
// DotTalk++ RULE catalog resolver.
//
// Public term: RULE.
// Internal purpose: resolve reusable validation rules and table field bindings
// into FieldConstraint objects consumed by field_constraints.cpp.
//
// AIF-184 (2026-12-08, owner rulings R-a..R-o in
// docs/maintenance/FIELD_RULES_PER_DATABASE_SCOPING_V1.md):
//
//   A DATABASE is a folder that owns a `schemas/` (or `SCHEMAS/`) folder. The
//   chain for a table is every such folder found walking up from the table's
//   folder, NEAREST FIRST. The nearest is the table's own database. For a
//   table under the data root (SET PATH DATA) the walk stops AT the data root:
//   no database lives above it, and a stray SCHEMAS folder in the user profile
//   or a drive root must not add rules (2026-12-17 PT, DQ-0072: the unbounded
//   walk cost 48 file calls per write on Windows). A table outside the data
//   root walks to the filesystem root as before. Windows probes one spelling.
//
//   Each database has ONE rule source (R-c):
//     CATALOG  <db>/schemas/SYSRULE.dbf + SYSRULEBIND.dbf, x64 tables, when
//              SYSRULEBIND.dbf exists;
//     TEXT     <db>/schemas/rules.meta + <db>/schemas/tables/*.rules otherwise
//              (the seed and EXPORT format).
//
//   BINDINGS come from the table's own database only. Rule DEFINITIONS are
//   looked up nearest first through the whole chain (R-m: inheritance runs
//   downward only; a child may shadow a parent's name). A binding's own
//   overrides beat the definition (R-d); an override of "-" clears that
//   property, a blank one inherits.
//
//   Loaded databases are cached per process and re-validated on every lookup
//   by a cheap file stamp (size + mtime of every file the source reads), so a
//   change made by another process is seen at its next write (R-h). No parse
//   happens while the stamp holds.
//
// This layer is read-only. Writers live in rule_catalog_write.hpp (CLI only;
// this file is also compiled into the ODBC driver's SQL core).

#pragma once

#include "cli/field_constraints.hpp"
#include "xbase.hpp"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace dottalk::constraints::rules {

// One property override as stored: absent = inherit, "-" = clear, else value.
struct Overrides {
    std::optional<std::string> min_value;
    std::optional<std::string> max_value;
    std::optional<std::string> enum_csv;
    std::optional<std::string> pattern;
    std::optional<std::string> message;
    std::optional<std::string> required;   // "T"/"F"/"-"
    std::optional<std::string> default_value;   // RD3: this table's own DEFAULT
    bool any() const noexcept {
        return min_value || max_value || enum_csv || pattern || message || required || default_value;
    }
};

struct RuleDef {
    std::string name;            // upper-case
    FieldConstraint c;
    std::string descr;
    std::string origin;          // provenance only (ORIGIN column), never resolved
    std::vector<std::string> skipped;   // properties the catalog does not carry
};

struct Binding {
    std::string table;           // upper-case
    std::string field;           // upper-case
    std::string rule;            // upper-case; may be empty
    Overrides ov;
    bool unique = false;         // P4: UNIQUE_FLG / text token UNIQUE; not a value constraint
};

enum class SourceKind { None, Catalog, Text };

struct Database {
    std::string schemas_dir;     // absolute
    SourceKind kind = SourceKind::None;
    std::map<std::string, RuleDef> rules;                                   // by name
    std::map<std::string, std::map<std::string, Binding>> bindings;         // table -> field -> binding
    std::vector<std::string> warnings;                                      // parse problems, verbatim
};

// Every schemas folder from the table's folder upward, nearest first.
std::vector<std::string> schemas_chain_for_area(const xbase::DbArea& A);
std::vector<std::string> schemas_chain_for_dir(const std::string& dir);

// Load one database (cached, stamp-validated). Never null; kind None when the
// folder has neither source.
std::shared_ptr<const Database> load_database(const std::string& schemas_dir);

// Drop every cached database (writers call this after they change a source).
void invalidate_cache();

// ONE RULE SNAPSHOT FOR ONE BULK COMMAND (OI-077, 2026-12-09). Without a scope
// every field write re-walks the folder chain and re-stamps every rule source:
// two weakly_canonical() calls, a stat per level and a stat per rule file, per
// CELL. IMPORTSQL measured 75% of its time there on Linux (ACDOCA, 13,746 rows
// x 23 fields) and about 27 ms a row on Windows, where each stat costs more.
// While a scope is alive on this thread, schemas_chain_for_dir() and
// load_database() answer each folder from the first lookup made inside the
// scope: the bulk command sees one consistent rule set, the same contract a
// transaction gives. A writer in this process (invalidate_cache()) drops the
// snapshot too. Outside any scope nothing changes. Scopes nest; the outermost
// one owns the snapshot.
class SnapshotScope {
public:
    SnapshotScope();
    ~SnapshotScope();
    SnapshotScope(const SnapshotScope&) = delete;
    SnapshotScope& operator=(const SnapshotScope&) = delete;
private:
    bool owner_ = false;
};

// RAM residence (P3). A path under a mounted RAM root is virtual; its files
// live in xbase::ramfs and a RAM table's chain is SEALED at the mount root.
bool path_is_virtual(const std::string& path);
bool rule_file_exists(const std::string& path);   // VFS-aware

// P4 (R-f). UNIQUE declarations held by the table's own database: the fields
// whose binding carries the unique flag, upper-case. Empty when the database
// holds none or has no rule source.
std::vector<std::string> unique_fields_for_area(const xbase::DbArea& A);
// True when the table's own database keeps its rules in SYSRULE/SYSRULEBIND,
// the only source an ordinary command writes into implicitly.
bool own_database_is_catalog(const xbase::DbArea& A);
// The folder a table's rule chain starts from (its DBF directory).
std::string table_dir_for_area(const xbase::DbArea& A);

struct Resolved {
    FieldConstraint c;
    std::string rule;            // bound rule name, may be empty
    std::string source;          // CATALOG | FILE
    std::string defined_in;      // schemas folder the rule definition came from
    bool overridden = false;
};

// Resolve A.<field1> through the chain. nullopt when the field has no binding
// in its own database (the caller may then fall back to the bootstrap catalog).
std::optional<Resolved> resolve_field(const xbase::DbArea& A, int field1);

// Resolve the constraint bound to A.<field1>, if any.
std::optional<FieldConstraint> constraint_for_field(const xbase::DbArea& A,
                                                    int field1);

// Apply a binding's overrides to a definition. A value override on a rule whose
// MESSAGE is not also overridden gets a message composed from the effective
// values, so the refusal never quotes a limit that no longer applies.
FieldConstraint apply_overrides(const FieldConstraint& base,
                                const Overrides& ov,
                                const std::string& field_upper);

// Text-format readers, shared with RULE IMPORT.
std::map<std::string, RuleDef> parse_rules_meta(const std::string& path,
                                                std::vector<std::string>* warnings = nullptr);
// Every [TABLE t] section of every *.rules file under `tables_dir`.
std::map<std::string, std::map<std::string, Binding>>
parse_table_rules_dir(const std::string& tables_dir,
                      std::vector<std::string>* warnings = nullptr);

// Human-readable location helpers for diagnostics. They do not create files.
std::string rules_catalog_path_for_area(const xbase::DbArea& A);   // <own>/rules.meta
std::string table_rules_path_for_area(const xbase::DbArea& A);     // <own>/tables/<T>.rules
std::string own_schemas_dir_for_area(const xbase::DbArea& A);      // nearest; may not exist
std::string table_name_for_area(const xbase::DbArea& A);           // upper-case

} // namespace dottalk::constraints::rules
