// @dottalk.file v1
// subsystem: datadict
// layer: header
// project: project.x64base.runtime
// owner: member.derald
// status: supported
#pragma once
#include "datadict/ddict_dbf_reader.hpp"
#include <iosfwd>
namespace dottalk::datadict {
struct CatalogTableState {
    std::string physical_name, logical_name, family;
    TableReadState state;
    std::size_t rows{};
    std::vector<FieldDef> fields;
};
struct CatalogView {
    std::unordered_map<std::string, std::vector<DDictRow>> tables;
    std::vector<CatalogTableState> physical_tables;
    std::vector<std::string> diagnostics;
    const std::vector<DDictRow>& rows(const std::string& logical_table) const;
};
// WHICH FAMILY IS THE DICTIONARY (owner ruling 2026-12-22 PT, DQ-0097): the long
// names. The DATA_DICTIONARY_* tables are the official set; the DD* tables are a
// read-only record of the older set, whose rows were moved across.
//   Official  the DATA_DICTIONARY_* rows only. A folder that has no
//             DATA_DICTIONARY_OBJECTS table is an old catalog: its DD* rows are
//             read instead, so nothing that has only the old set goes blank.
//   Legacy    the DD* rows only (DDICT OBJECTS FAMILY LEGACY, ddict_export --legacy).
//   Both      the union, for comparing the two (ddict_export --both).
// physical_tables always lists both families, whichever rows were asked for.
enum class CatalogScope { Official, Legacy, Both };
// Read-only. Original long fields survive; _DD_FAMILY, _DD_TABLE and _DD_ID carry
// provenance. x64: keys isolate long-name identities from DD* ones. Source
// artifacts use a separate domain (x64:artifact:).
CatalogView read_catalog_view(const std::filesystem::path& directory,
                              CatalogScope scope = CatalogScope::Official);
// The scope read_catalog_view really uses for a folder: Official answers Legacy
// for a folder that holds only the older set.
CatalogScope resolved_scope(const std::filesystem::path& directory, CatalogScope scope);
// Deterministic, unbounded, read-only JSON projection. No filesystem writes.
void write_catalog_json(const CatalogView& view, std::ostream& out);
} // namespace dottalk::datadict
