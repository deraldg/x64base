// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the per-database key catalog (SYSKEY, SYSKEYFLD): UNIQUE keys over 1..15 fields
// project: project.x64base.runtime
// lane: composite-keys
// owner: member.derald
// status: experimental

// key_catalog.hpp -- DQ-0149 phase K1, second part (2026-12-23 PT, owner
// "go for multi-field and calculated keys"; rulings K-a..K-k in
// docs/maintenance/X64_COMPOSITE_KEYS_SCOPING_V1.md).
//
// Where keys live (ruling K-d): the PRIMARY key is in the x64 header (one
// field, or 2..15 parts with positions). UNIQUE keys live in the table's own
// database, beside the rule catalog (SYSRULE/SYSRULEBIND) and the display
// catalog (SYSDISPFLD/SYSDISPDOM), in two x64 tables:
//
//   SYSKEY     one row per key version: TABLE_NAME, KEY_NAME, KEY_KIND (UNIQUE),
//              NULLS (D = NULLs are distinct, the SQL default, ruling K-e), ORIGIN.
//   SYSKEYFLD  one row per part version: TABLE_NAME, KEY_NAME, KEY_SEQ (1..15),
//              FIELD_NAME.
//
//   SYSKEYSEQ  the AUTOINC counters of classic tables (cli/autoinc_catalog.hpp).
//
// The first two carry ACTIVE/VER_AT/BY_MEMBER and are written supersede-or-append
// under one FLOCK, as the rule and display catalogs are (AIF-184 R-l): an old
// version is set ACTIVE = F and kept as history, never edited in place.
//
// DECLARED, NOT ENFORCED. Phase K1 stores and reports these keys. No write
// path reads them until K3 (check_keys at commit points), and nothing mints a
// number into a key part (ruling K-h). The older one-field UNIQUE mark
// (SYSRULEBIND.UNIQUE_FLG, SET UNIQUE FIELD ... ON) is unchanged and separate.
//
// Naming (agreed with the foreign-key plan): the PRIMARY key is PK_<TABLE>
// and is derived, never stored here; a UNIQUE key's name is KEY_NAME, unique
// per table, and may not start with PK_.

#pragma once

#include "xbase.hpp"

#include <string>
#include <vector>

namespace dottalk::keys {

inline constexpr const char* kKeyTable = "SYSKEY";
inline constexpr const char* kKeyFldTable = "SYSKEYFLD";
inline constexpr std::size_t kMaxParts = 15;
inline constexpr std::size_t kMaxNameLen = 32;

struct KeyDef {
    std::string table;                 // upper-case
    std::string name;                  // upper-case
    std::string kind = "UNIQUE";
    bool nulls_distinct = true;
    std::vector<std::string> fields;   // upper-case, key order
    std::string origin;                // provenance only
};

// The live UNIQUE keys of `table` in one database's catalog, by name.
// Missing tables or catalog = empty. Malformed rows (a key with no parts, a gap
// in KEY_SEQ) are skipped and named in `warnings`.
std::vector<KeyDef> load_table_keys(const std::string& schemas_dir, const std::string& table,
                                    std::vector<std::string>* warnings = nullptr);

// The live UNIQUE keys of the table open in `A`, from its own database.
// Empty when it has none or has no database.
std::vector<KeyDef> keys_for_area(const xbase::DbArea& A, std::vector<std::string>* warnings = nullptr);

// Check one declaration against the open table: name 1..32 identifier
// characters, not PK_*, 1..15 parts, each a field of A, each once, no
// memo/blob/general/picture part, key bytes (sum of length + 1) <= 511.
bool validate_key(const xbase::DbArea& A, const KeyDef& k, std::string& err);

// Store `keys` for A's table in A's own database: each key is superseded or
// appended; a stored key not named in `keys` is left alone. All of them are
// validated before anything is written. `written`/`unchanged` count keys.
bool put_keys(const xbase::DbArea& A, const std::vector<KeyDef>& keys,
              int& written, int& unchanged, std::string& err);

// "A, B" for messages.
std::string join_fields(const KeyDef& k);

} // namespace dottalk::keys
