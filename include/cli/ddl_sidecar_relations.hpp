// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: finding a table's DDL sidecar and reading the relations it declares
// project: project.x64base.runtime
// lane: self_describing_objects
// owner: member.derald
// status: experimental
//
// The relations a table declares live in the <T>.ddl.json sidecar that
// DDL CREATE ... EMIT SIDECARS writes (schema_json_v1, "relations"). This is
// the one reader of that list, moved out of DESCRIBE DATABASE (metadata
// viewer M5a, DQ-0095) so x64base_sqld's META kind 7 (imported keys)
// answers from the same code DESCRIBE DATABASE does.
//
// Search order, unchanged from DESCRIBE DATABASE M1: beside the DBF, the
// bundle's meta/ folder (<dbf dir>/../meta), <root>/meta, then the SCHEMAS
// slot. Names match ignoring case. Read-only: the sidecar is only read.
//
// Names are reported as the sidecar writes them. A sidecar may name tables
// by their LOGICAL name (Purchase_Orders) while the files are CASCADE_*.dbf;
// resolving that is the caller's business (resolve_table_name below is the
// rule the dictionary snapshot uses).

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace cli::ddlrel {

struct ColumnPair { std::string child, parent; };

struct Relation {
    std::string name;
    std::string parent;          // parent_table, as written
    std::string child;           // child_table, as written
    std::vector<ColumnPair> on;
    bool has_cardinality = false;
    std::string cardinality;     // "N:1" and the like
    std::string enforce;         // SOFT, HARD, ... ; empty when not said
    std::string on_delete;       // cascade.delete: NONE, CASCADE, ... ; empty when not said
    std::string on_update;       // cascade.update
};

struct TableRelations {
    std::filesystem::path sidecar;   // empty = no sidecar found
    std::string where_label;         // DBF, META or SCHEMAS: the folder it came from
    std::vector<Relation> items;
    std::string error;               // set when the sidecar could not be parsed
};

// The relations the table `stem` of the database at `root` declares, its
// DBFs being in `dbf_dir`.
TableRelations read_table_relations(const std::filesystem::path& root, const std::filesystem::path& dbf_dir,
                                    const std::string& stem);

// The table among `tables` a relation's `name` means: the one equal to it
// ignoring case, else the shortest one ending in "_" + name ignoring case
// (CASCADE_Purchase_Orders for Purchase_Orders), else empty.
std::string resolve_table_name(const std::string& name, const std::vector<std::string>& tables);

} // namespace cli::ddlrel
