// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the per-database display-property catalog (SYSDISPDOM, SYSDISPFLD)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// display_catalog.hpp -- SELF-DESCRIBING OBJECTS, PHASE D2 (AIF-201, 2026-12-14).
//
// STORED DISPLAY PROPERTIES. Phase D1 gave every field a DERIVED width,
// alignment and caption. D2 lets a database STATE them, in two x64 tables in
// its schemas folder, on the AIF-184 rule-catalog pattern (reused, not
// reinvented: same database discovery, same supersede chain, same FLOCK):
//
//   SYSDISPDOM  one row per display DOMAIN (an attribute set: "Money", "GPA"),
//               defined once and bound by many fields (ruling D-g).
//   SYSDISPFLD  one row per TABLE.FIELD, optionally naming a domain, with its
//               own properties.
//
// Properties: CAPTION (+ MSGID, a message-catalog key for a translated caption,
// ruling D-h), FORMAT (a TRANSFORM() picture -- the engine's own picture
// language, not a new one), ALIGN (left|right|center), WIDTH (character cells,
// ruling D-f), HIDDEN (T|F), HELP (one line for a status bar or tooltip).
//
// LAYERING (scoping doc section 4.3), lowest to highest: derived (D1) <
// domain < the field's own row. A blank cell INHERITS. Each property that a
// layer supplies is tagged with it: `domain:<NAME>` or `stored`. FACTS (type,
// length, decimals, nullable, primary) are never touched (ruling D-d).
//
// DATABASES AND INHERITANCE follow AIF-184 exactly: a database is a folder that
// owns a schemas/ folder; a field's row comes from the table's OWN (nearest)
// database; a domain it names is looked up nearest first up the chain, so a
// child database may use or shadow a parent's domain.
//
// AUTHORING (ruling D-c): the DDL schema JSON is the single source. A field may
// carry a "display" object and the schema a top-level "domains" array; DDL
// CREATE DBF writes them here after the table is created, and DDL DISPLAY FROM
// <schema.json> TO <dbf> writes them for a table that already exists.
//
// History is a supersede chain (AIF-184 R-l): a change retires the live row
// (ACTIVE = F) and appends a new one; writing what is already live writes
// nothing.

#pragma once

#include "cli/field_display.hpp"
#include "xbase.hpp"

#include <nlohmann/json.hpp>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dottalk::display {

// One set of display properties as stored. Absent = inherit.
struct Props {
    std::optional<std::string> caption;
    std::optional<std::string> msgid;
    std::optional<std::string> format;
    std::optional<std::string> align;     // left | right | center
    std::optional<int>         width;     // cells
    std::optional<bool>        hidden;
    std::optional<std::string> help;
    bool any() const noexcept {
        return caption || msgid || format || align || width || hidden || help;
    }
};

struct Domain {
    std::string name;     // upper-case
    Props p;
    std::string origin;   // provenance only
};

struct FieldEntry {
    std::string table;    // upper-case
    std::string field;    // upper-case
    std::string domain;   // upper-case; may be empty
    Props p;
};

struct Catalog {
    std::string schemas_dir;
    bool present = false;                                          // SYSDISPFLD or SYSDISPDOM exists
    std::map<std::string, Domain> domains;                         // by name
    std::map<std::string, std::map<std::string, FieldEntry>> fields;   // table -> field
    std::vector<std::string> warnings;
};

// Read one database's display catalog (no cache: DESCRIBE reads it once).
Catalog load(const std::string& schemas_dir);

// Overlay the stored layers onto a D1 description of A.<field1>. Returns true
// when any stored or domain property applied.
bool overlay(const xbase::DbArea& A, int field1, cli::fielddisp::FieldDescription& d);

// The schemas folder that holds A's display rows (its own database), or empty
// when A has no database.
std::string own_schemas_dir(const xbase::DbArea& A);

// Overlay every field of `A` in one pass (loads each catalog once).
// Returns the number of fields that carried a stored row. `source` gets a
// one-line, path-free account of where stored hints came from.
int overlay_all(const xbase::DbArea& A, std::vector<cli::fielddisp::FieldDescription>& ds,
                std::string& source);

// DESCRIBE ... AS TABLE: write `ds` as an X64 table at `path` (refuses to
// overwrite an existing file).
bool write_description_table(const std::string& path,
                             const std::vector<cli::fielddisp::FieldDescription>& ds,
                             std::string& err);

// ---- writers (CLI only) ----------------------------------------------------

struct Report {
    int domains_written = 0;
    int domains_unchanged = 0;
    int fields_written = 0;
    int fields_unchanged = 0;
    std::vector<std::string> notes;
};

bool ensure_catalog(const std::string& schemas_dir, std::string& err);
bool put_domain(const std::string& schemas_dir, const Domain& d, bool& changed, std::string& err);
bool put_field(const std::string& schemas_dir, const FieldEntry& f, bool& changed, std::string& err);

// Validate one property set; `where` names it in the error.
bool validate(const Props& p, const std::string& where, std::string& err);

// Write a schema JSON's "domains" and every field's "display" object for the
// table opened in A into A's own database. A schema with neither writes
// nothing and reports so. Refuses the whole set, writing nothing, when any
// property is invalid or a field named in the JSON is not in the table.
// DDL VALIDATE: check a parsed schema's "domains" and per-field "display"
// blocks with the same rules the writer uses (no table needed). Appends one
// message per problem; returns true when there are none.
bool check_schema_display(const nlohmann::json& schema, std::vector<std::string>& errors);

bool apply_schema_json(const std::string& schema_path, const xbase::DbArea& A,
                       Report& rep, std::string& err);

} // namespace dottalk::display
