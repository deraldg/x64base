// @dottalk.file v1
// subsystem: datadict
// layer: service
// owns: harvest snapshot schema model shared by the Workbench Metadata page and DDICT (metadata viewer M3/M4, DQ-0093/DQ-0094)
// project: project.x64base.runtime
// lane: AIF-201
// owner: member.derald
// status: candidate
#pragma once
#include <cstddef>
#include <filesystem>
#include <utility>
#include <string>
#include <vector>

namespace dottalk::datadict {

// One dictionary folder the page can show: a dated harvest snapshot
// (DATA/datadict/harvest/<date>, newest first) or the live dictionary
// (DATA/datadict). Only folders that hold dictionary tables are listed.
struct MetadataSource {
    std::string label;
    std::filesystem::path folder;
    bool snapshot{};
    // M5b (DQ-0095): a running x64base_sqld (host:port/database) instead of a
    // folder; the Workbench reads it over XWP META. Empty for a folder.
    std::string server;
};
std::vector<MetadataSource> metadata_sources(const std::filesystem::path& data_root);

struct MetaField {
    std::string ordinal, name, type, width, decimals;
    // M3b (DQ-0093): what the field's database STORES for its display
    // (SYSDISPFLD / SYSDISPDOM, through DESCRIBE DATABASE), and the rule bound
    // to it (SYSRULE / SYSRULEBIND or text rules). Empty = nothing stored.
    std::string caption, msgid, format, hidden, help, domain, display_source;
    std::string rule, rule_unique, rule_constraint, rule_defined_in;
    bool has_display() const { return !(caption.empty() && msgid.empty() && format.empty() && hidden.empty() &&
                                        help.empty() && domain.empty()); }
    bool has_rule() const { return !rule.empty() || !rule_constraint.empty() || rule_unique == "T"; }
};
struct MetaTag { std::string name, on, unique, container, format; };
struct MetaRelation { std::string direction, table, family; };
struct MetaEvidence { std::string kind, confidence, source, detail; };
// A relation as the table declared it (M4): column pairs child=parent, and the
// table names the family does not hold (a dangling relation has no edge).
struct DeclaredRelation {
    std::string parent, child;
    std::vector<std::pair<std::string, std::string>> on;   // {child column, parent column}
    std::vector<std::string> missing;
};
struct MetaTable {
    std::string id, name, family, profile, kind, rows, flavor, primary_key, where, run;
    std::string rules_source;   // where the rule bindings came from (M3b)
    // A house catalog's register line (labtalk/registries/dogfood_tables.csv).
    std::string lane, seed, schema_doc, about;
    std::size_t family_index{};
    std::vector<MetaField> fields;
    std::vector<MetaTag> tags;
    std::vector<MetaRelation> relations;
    std::vector<MetaEvidence> evidence;
    std::vector<DeclaredRelation> declared;   // M4: from the relations_on attribute
};
struct MetaFamily {
    std::string id, name, category, kind, lives, licence;
    std::string register_groups;   // a house catalog's dogfood register groups
    std::string dbf_dir;           // M4: the DBF folder it was measured from (measured_from)
    std::string copy_of;           // M4c: the family this one is an x64 copy of (its key), if any
    std::vector<std::size_t> tables;   // indexes into MetadataModel::tables
    std::vector<MetaEvidence> evidence;   // how the harvest measured this family
};

// The dictionary graph read through the same reader DDICT uses
// (dottalk::datadict::read_catalog_view), so the page and DDICT FROM agree.
// Read-only: it opens the DBFs for reading and writes nothing. Structure
// follows the graph's edges (HAS_TABLE, HAS_FIELD, HAS_INDEX_TAG,
// REFERENCES), not owner names, so same-named tables in two families stay
// apart. Never reads master-data rows (ruling V-a).
struct MetadataModel {
    std::filesystem::path folder;
    std::vector<MetaFamily> families;
    std::vector<MetaTable> tables;
    std::vector<std::string> diagnostics;
    std::size_t objects{}, attributes{}, edges{};
    std::string error;
    bool ok() const { return error.empty(); }
};
MetadataModel inspect_metadata(const std::filesystem::path& folder);

// Search: families whose name matches, or that hold a table whose name
// matches (case-insensitive substring). Empty text keeps every family.
// kind: "" every family, "schema" test/benchmark/sample schemas, "catalog" the
// house's own system catalogs (M3b).
std::vector<std::size_t> metadata_family_matches(const MetadataModel&, const std::string& text,
                                                 const std::string& kind = {});
// The house's security catalogs (dogfood GROUP identity) are never harvested
// (owner ruling 2026-12-16, V-g: shown locally to the owner or a MAINTAINER only).
inline constexpr const char* kIdentityNote =
    "Identity and security catalogs are not harvested; they are shown only to the owner or a MAINTAINER "
    "on this machine (ruling V-g).";
// The family's tables, filtered the same way unless the family name itself matches.
std::vector<std::size_t> metadata_table_matches(const MetadataModel&, std::size_t family, const std::string& text);

// ---- M4 (DQ-0094): diff and anomalies over the same model ----------------
// The family's registry id ("dataset.mcc.x64"): its name up to the shown
// title ("dataset.mcc.x64  (MCC x64)").
std::string family_key(const MetaFamily&);
// Index of the family whose key or full name is `name` (case-insensitive), or npos.
std::size_t find_family(const MetadataModel&, const std::string& name);

// One difference. change: added / removed / changed. object: family, table,
// field, tag, relation, display, rule, rows (rows = measured count, information
// only). before/after are short texts ("N(5,2)", "on SID unique").
struct SchemaChange { std::string change, object, family, table, name, before, after; };
struct SchemaDiff {
    std::string error;
    std::vector<SchemaChange> changes;
    // Information, not differences (owner 2026-12-19 PT): DIFF COPY puts the
    // tags x64 adds on a table's key fields (primary key, relation columns)
    // here, one note per table, instead of one "added tag" change per tag.
    std::vector<SchemaChange> notes;
    std::size_t families_compared{}, tables_compared{};
    bool ok() const { return error.empty(); }
};
// a -> b. With no family names, families are matched by key. With family_a and
// family_b, only those two are compared (they may be in the same model: MCC
// x64 against x32). Tables match by name, case-insensitive. Read-only.
SchemaDiff diff_metadata(const MetadataModel& a, const MetadataModel& b,
                         const std::string& family_a = {}, const std::string& family_b = {});

// ---- M4c: an x64 copy against the SQLite database it was converted from ----
// The family's partner through copy_of: the original for a copy, the copy for
// an original (the first one, by family order). npos when it has none.
std::size_t copy_partner(const MetadataModel&, std::size_t family);
// The type class a declared type belongs to: number, text, date, logical,
// binary, or any (SQLite: no declared type). x64 one-letter codes (N, C, D,
// L, M, ...) by their meaning; SQLite declared types by its affinity rules
// (sqlite.org/datatype3.html, section 3.1: INT, then CHAR/CLOB/TEXT, then
// BLOB or none, then REAL/FLOA/DOUB, else NUMERIC), refined the house way:
// a declared type naming DATE or TIME is a date, BOOL a logical.
std::string type_class(const std::string& type);
// original -> copy (`family` may name either). Tables match by name, or a
// copy's prefixed name (CASCADE_AP_Invoices) to the original's (AP_Invoices)
// by "_" suffix. Fields compare by type class, not exact type, so INTEGER ->
// N(20) is no change and TEXT -> N is one; widths are the copy's own choice.
// Indexes compare by key field (names differ between engines). A primary key,
// relation or index the copy does not carry is a "removed" change. Read-only.
SchemaDiff diff_copy(const MetadataModel&, const std::string& family);

// One review item (never a failure: like schema_audit, an anomaly is debt).
// Rules, with credit where the idea came from:
//   NO_FIELDS, ONE_FIELD, NO_INDEX           SchemaSpy anomalies page
//   NO_PRIMARY_KEY                           SchemaSpy, tbls requirePrimaryKey idea
//   RELATION_TO_MISSING_TABLE, RELATION_FIELD_MISSING
//   RELATION_FIELD_NO_INDEX                  tbls lint requireForeignKeyIndex
//   DUPLICATE_RELATION                       tbls lint duplicateRelations
//   FLAVOR_MISMATCH                          house: flavor differs from its dbf/<flavor> folder
struct SchemaAnomaly { std::string rule, family, table, detail; };
std::vector<SchemaAnomaly> metadata_anomalies(const MetadataModel&, const std::string& family = {});
// One plain sentence per rule, for reports.
std::string anomaly_rule_text(const std::string& rule);

}
