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

struct MetaField { std::string ordinal, name, type, width, decimals; };
struct MetaTag { std::string name, on, unique, container, format; };
struct MetaRelation { std::string direction, table, family; };
struct MetaEvidence { std::string kind, confidence, source, detail; };
struct MetaTable {
    std::string id, name, family, profile, kind, rows, flavor, primary_key, where, run;
    std::size_t family_index{};
    std::vector<MetaField> fields;
    std::vector<MetaTag> tags;
    std::vector<MetaRelation> relations;
    std::vector<MetaEvidence> evidence;
};
struct MetaFamily {
    std::string id, name, category, kind, lives, licence;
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
std::vector<std::size_t> metadata_family_matches(const MetadataModel&, const std::string& text);
// The family's tables, filtered the same way unless the family name itself matches.
std::vector<std::size_t> metadata_table_matches(const MetadataModel&, std::size_t family, const std::string& text);

}
