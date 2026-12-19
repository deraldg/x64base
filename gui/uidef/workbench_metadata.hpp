// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: Workbench Metadata page model (metadata viewer M3, DQ-0093)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
#pragma once
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace dottalk::workbench {

// One dictionary folder the page can show: a dated harvest snapshot
// (DATA/datadict/harvest/<date>, newest first) or the live dictionary
// (DATA/datadict). Only folders that hold dictionary tables are listed.
struct MetadataSource {
    std::string label;
    std::filesystem::path folder;
    bool snapshot{};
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
};
struct MetaFamily {
    std::string id, name, category, kind, lives, licence;
    std::string register_groups;   // a house catalog's dogfood register groups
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

}
