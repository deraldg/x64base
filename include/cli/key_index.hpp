// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the key indexes behind multi-field keys (DQ-0149 K2) and the KEYS command
// project: project.x64base.runtime
// lane: composite-keys
// owner: member.derald
// status: experimental

// key_index.hpp -- DQ-0149 phase K2 (2026-12-23 PT). Owner card "Where should
// the indexes behind multi-field keys live?" -> "Key index of its own": each
// declared key gets one small LMDB index of its own, used to find duplicates,
// instead of a composite tag in the CDX/CNX/LMDB order containers (ruling K-g
// as revised). SET ORDER, SEEK and the order builders are untouched.
//
// Which keys: a PRIMARY key of 2..15 parts (the header, PK_<TABLE>) and every
// UNIQUE key in the table's own database (SYSKEY/SYSKEYFLD, key_catalog.hpp).
// A one-field PRIMARY key is minted and already guarded by the primary-key
// write gate (AIF-156), so it gets no key index.
//
// Key bytes: each part's LMDB base key (lmdb_key.hpp, the bytes the CDX/LMDB
// tags store for that field type), with the NULL class byte for a nullable
// part (null_key.hpp), laid end to end in KEY_SEQ order. A row with a NULL
// part is left out: NULLs are distinct (ruling K-e). Deleted rows stay in, as
// RECALL can bring them back (the PRIMARY key reserves a deleted row's number
// the same way).
//
// Where: <LMDB root>/<table stem>.kix/<KEY_NAME>/ (an LMDB env, DUPSORT,
// value = record number), plus stamp.txt holding the table fingerprint it was
// built from and how many entries it holds; the stamp counts only while data.mdb
// is there and holds that many. Listed with the table's files (table_companions.hpp), so ERASE
// takes it with the table.
//
// K2 builds and reads. K3 (below) refuses a write that would repeat a key and
// keeps the index current in the same step; a stale index (the table changed
// outside a checked write) is rebuilt before it is trusted. A build without
// LMDB (DOTTALK_HAS_XINDEX=0) answers KEYS CHECK by reading the whole table.

#pragma once

#include "cli/key_catalog.hpp"
#include "xbase.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace dottalk::keys {

// Every key KEYS works on, in order: the composite PRIMARY key first (kind
// PRIMARY, name PK_<TABLE>), then the UNIQUE keys as declared. With
// include_single_pk, a one-field PRIMARY key is listed too (KEYS LIST).
std::vector<KeyDef> table_keys(const xbase::DbArea& A, bool include_single_pk = false);

// The bytes of the current record's key, or false when a part is NULL (the
// row is not in the index). Field names must be fields of A.
bool record_key(const xbase::DbArea& A, const KeyDef& k, std::vector<std::uint8_t>& out);

// The current record's key as text for messages: "100, 1".
std::string record_key_text(const xbase::DbArea& A, const KeyDef& k);

struct DuplicateGroup {
    std::string value;                 // "100, 1"
    std::vector<std::uint64_t> recnos; // ascending
};

struct KeyReport {
    KeyDef key;
    std::uint64_t rows = 0;            // rows in the index
    std::uint64_t null_rows = 0;       // rows left out (a NULL part)
    std::vector<DuplicateGroup> duplicates;
    std::string source;                // "key index" | "table scan"
    bool rebuilt = false;
};

// <LMDB root>/<stem>.kix/<NAME>
std::filesystem::path index_dir(const xbase::DbArea& A, const KeyDef& k);
// <LMDB root>/<stem>.kix
std::filesystem::path index_root_for_dbf(const std::filesystem::path& dbf_path);

// Build (or rebuild) one key's index. False with err on failure; false with
// err "no LMDB" in a build without LMDB.
bool build_index(xbase::DbArea& A, const KeyDef& k, KeyReport& rep, std::string& err);

// Find the key's duplicates: from its index (rebuilt first when stale or
// missing), or by reading the table when this build has no LMDB.
bool check_key(xbase::DbArea& A, const KeyDef& k, KeyReport& rep, std::string& err);


// ---------------------------------------------------------------------------
// K3 (2026-12-23 PT, owner "I accept al of those reccomendatons"): a write that
// would repeat a key is refused before anything is written, and the key index
// is kept current by the write that passed the check.
//
// Which keys a write is checked against: every key above, plus each field
// marked SET UNIQUE FIELD <f> ON as a one-part UNIQUE key (origin "SET UNIQUE
// FIELD"). A one-field PRIMARY key stays with the AIF-156 gate: it is minted
// and never edited.
//
// A NULL part leaves the row out of that key (ruling K-e). A BLANK part is a
// value like any other (owner card "Should a blank field count as a key
// value?" -> "Blank is a value", 2026-12-23 PT): two rows with a blank code
// repeat the key, as in SQL and FoxPro. A row with no value yet holds NULL
// (a nullable field), or gets its value before the first write (TABLE ON,
// APPEND, REPLACE, COMMIT). A stored PRIMARY key is never changed (K-c).
std::vector<KeyDef> write_keys(xbase::DbArea& A);

// The row as the write would leave it: `values` overrides stored text by
// 1-based field number, `nulls` makes fields NULL. Fields named in neither come
// from the current record when `from_current`, else are blank (a new row).
struct RowValues {
    std::map<int, std::string> values;
    std::set<int> nulls;
    bool from_current = true;
    // Fields whose value the write does not know yet (a key the append will
    // mint): a key with such a part is not checked for this row.
    std::set<int> unknown;
};

// A row of user values (as REPLACE, INSERT or IMPORT take them) in the stored
// form a key reads, through the field store's own normalizer. A value the
// normalizer refuses is kept as given (the write refuses it itself).
RowValues user_row(const xbase::DbArea& A, const std::vector<std::pair<int, std::string>>& writes);
// Marks as unknown each field a new row's append mints when the write leaves
// it out (the primary key, an AUTOINC field), so those keys are not checked
// against a blank the row will never hold.
void mark_minted(xbase::DbArea& A, RowValues& row);

// The key bytes that row would hold, or false when the row is left out.
bool row_key(const xbase::DbArea& A, const KeyDef& k, const RowValues& row,
             std::vector<std::uint8_t>& out);
std::string row_key_text(const xbase::DbArea& A, const KeyDef& k, const RowValues& row);

// One accepted key change, kept until the write lands, then applied to the
// key index (index_after_write).
struct KeyChange {
    KeyDef key;
    std::uint64_t recno = 0;
    std::optional<std::vector<std::uint8_t>> before;
    std::optional<std::vector<std::uint8_t>> after;
    // AIF-184 FK2: set on one entry with no key name. The locks the foreign
    // key check took on parent tables; they go when the caller drops `changes`,
    // so a caller keeps `changes` until its write is done.
    std::shared_ptr<void> foreign_key_locks;
};

struct KeyRefusal {
    std::string key_label;     // "unique key UQ_PO_LINE (PO_ID, LINE_NO)"
    std::string value;         // "100, 1"
    std::uint64_t other_recno = 0;
    std::string reason;        // set instead for a refusal that is not a repeat
    std::string message() const;   // "23000: ... would repeat ... held by record N"
};

// The rows of one write: recno 0 is a new row. `skip` holds record numbers
// whose stored key does not count because this same write changes them.
struct RowWrite {
    std::uint64_t recno = 0;       // the existing row written, 0 for a new row
    std::uint64_t new_recno = 0;   // a new row's number, when already known
    RowValues row;
};

// Check a set of row writes against the stored rows and against each other.
// The current record of A is read for each existing row (the cursor is put
// back). True with `changes` filled when every key stays unique; false with
// `refusal` when one would repeat, or with `err` when the check could not run
// (the caller refuses the write then too: a check that cannot run is not a
// pass).
//
// Then the foreign keys of the same rows (AIF-184 FK2, cli/foreign_keys.hpp),
// so every caller has both. COMMIT passes with_foreign_keys = false: there the
// foreign keys are asked once for the whole transaction.
bool check_writes(xbase::DbArea& A, const std::vector<RowWrite>& writes,
                  std::vector<KeyChange>& changes, KeyRefusal& refusal, std::string& err,
                  bool with_foreign_keys = true);
// Whether check_writes has anything to ask about this table: a key or an
// enforced foreign key. A caller that builds its rows only for the check asks
// this first.
bool has_write_checks(xbase::DbArea& A);

// After the write landed: move each changed row's key in its index and stamp
// the index as current again. A new row's record number is set by the caller
// in KeyChange.recno before this runs. Any failure removes the stamp, so the
// next check rebuilds instead of trusting a half-updated index.
void index_after_write(xbase::DbArea& A, const std::vector<KeyChange>& changes);

// Off switch for a session (DOTTALK_KEY_CHECK=0), for the old behaviour.
bool key_check_enabled();

} // namespace dottalk::keys
