#pragma once
// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// ddl_rules.hpp
// AIF-184 RD3: a table schema's per-field "required" and "default" (schema_json_v1)
// become REQUIRED and DEFAULT rules of the new table.
//
// WHERE THEY ARE STORED. In SYSRULEBIND of the table's own database, and only
// when that database already keeps a rule catalog, or when the command says WITH
// RULES. An ordinary CREATE never starts a catalog by itself (AIF-184 ruling A),
// because the catalog then replaces any text rules; it prints a note instead.
//
// WHEN. After the empty table is written and BEFORE its SEED, so the rows being
// loaded obey the rules. A refused seed takes the rules back with the table.
//
// A schema only declares. It never removes a rule the table already had, and a
// field keeps its named rule, its other limits and its UNIQUE mark.

#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "cli/rule_catalog.hpp"

namespace cli_ddl {

// Problems in one field's "required"/"default", as "<path>: <why>" pairs.
// `type` is the field's type letter, or 0 when it is not known.
void check_field_rules(const nlohmann::json& field, char type,
                       const std::function<void(const std::string& key, const std::string& why)>& problem);

class SchemaRules {
public:
    // Read the schema and decide, before anything is written. `primary_key` is
    // the one-field key ("" when there is none): the file numbers it, so it is
    // left out. `write_empty` writes an empty table with the schema's fields to
    // the path it is given; each default is tried on such a table in the
    // temporary folder. False with `err`: refuse the CREATE.
    bool plan(const std::filesystem::path& out_dbf, const std::filesystem::path& schema,
              const std::string& primary_key, bool with_rules,
              const std::function<void(const std::filesystem::path&)>& write_empty, std::string& err);

    // Store the rules. On false every rule already stored is taken back.
    bool store(std::string& err);
    // Take back what store() stored, for a CREATE that failed later.
    void undo();

    // The line for the OK block, or the note that says why nothing was stored.
    // Empty when the schema declares neither.
    std::string report() const;

private:
    using Binding = dottalk::constraints::rules::Binding;
    struct Item {
        Binding next;
        std::optional<Binding> before;
    };
    std::string dir_;            // the schemas folder; empty when nothing is stored
    std::string note_;
    std::vector<Item> items_;    // the bindings that change
    std::size_t stored_ = 0;
    int required_ = 0, defaults_ = 0;
};

} // namespace cli_ddl
