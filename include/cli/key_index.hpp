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
// built from. Listed with the table's files (table_companions.hpp), so ERASE
// takes it with the table.
//
// K2 builds and reads; no write keeps the index current yet. KEYS CHECK
// rebuilds a stale index first. K3 adds the commit-point check that refuses a
// duplicate and keeps the index current in the same hook. A build without
// LMDB (DOTTALK_HAS_XINDEX=0) answers KEYS CHECK by reading the whole table.

#pragma once

#include "cli/key_catalog.hpp"
#include "xbase.hpp"

#include <cstdint>
#include <filesystem>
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

} // namespace dottalk::keys
