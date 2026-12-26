// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: reading the per-database display-property catalog (SYSDISPDOM, SYSDISPFLD)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// display_catalog_read.hpp -- the READ side of the display catalog
// (AIF-201 phase U3, owner rulings U-a..U-h, ruling U-f: split the reader
// rather than linking the CLI into the GUI and the ODBC driver).
//
// What the catalog is and how its layers combine: cli/display_catalog.hpp.
// This half needs only the engine (xbase) and the AIF-184 database discovery
// (cli/rule_catalog.cpp): no identity, no table fence, no JSON, no DBF create.
// A consumer links src/cli/display_catalog_read.cpp and src/cli/rule_catalog.cpp.
// The writers (DDL CREATE/DISPLAY, DESCRIBE AS TABLE) stay in
// display_catalog.cpp and share the row helpers in `detail` below, so a row is
// read the same way on both sides.

#pragma once

#include "cli/field_display.hpp"
#include "xbase.hpp"

#include <functional>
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

// Read one database's display catalog from disk. The overlays below keep the
// result until a catalog file changes.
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

// ---- shared row helpers (reader and writer) ---------------------------------
namespace detail {

inline constexpr const char* kDomTable = "SYSDISPDOM";
inline constexpr const char* kFldTable = "SYSDISPFLD";

std::string up_copy(std::string s);
std::string trim_copy(std::string s);
std::string lower_copy(std::string s);

// 1-based index of column `name` (upper-case) in `a`, 0 when absent.
int idx1(const xbase::DbArea& a, const char* name);
// The trimmed value of column `name` on the current row ("" when absent).
std::string get(const xbase::DbArea& a, const char* name);
bool file_exists(const std::string& path);
Props read_props(const xbase::DbArea& a);
// Visit every live (ACTIVE = T, not deleted) row of the table at `path`.
void scan_active(const std::string& path, std::vector<std::string>& warnings,
                 const std::function<void(const xbase::DbArea&)>& on_row);
// A database's name for messages: the folder that holds its schemas folder.
std::string db_label(const std::string& schemas_dir);

} // namespace detail

} // namespace dottalk::display
