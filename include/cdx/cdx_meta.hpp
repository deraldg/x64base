// @dottalk.file v1
// subsystem: cdx
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace xbase { class DbArea; }

namespace xindex::cdxmeta {

struct TableIdentity {
    std::string kind;          // v32, v64, v128, tup
    std::uint8_t version{0};   // DBF version byte
    std::uint32_t rec_len{0};  // record length
    std::uint32_t field_count{0};
    std::uint64_t schema_hash{0};
    std::string source;        // canonical table path
};

struct MetaRecord {
    TableIdentity table;
    std::uint32_t meta_version{1};
    std::string backend{"lmdb"};
    // WM-14 (AIF-177, s7.3 rule 3): rows reached the table without this index
    // being maintained (a crash recovery replayed them). openCdx refuses the
    // container until BUILDLMDB rebuilds it and clears the mark. Written as
    // NEEDS_REBUILD=1 only while set, so an unmarked sidecar is unchanged.
    bool needs_rebuild{false};
    // Key format of the LMDB env (xindex/lmdb_key.hpp kKeyFormat). 1 is every
    // env built before numeric keys were stored in numeric order (2026-12-06);
    // BUILDLMDB writes KEY_FORMAT=2 after rebuilding every tag. openCdx refuses
    // a container below 2 that has a tag on a numeric field.
    // 4 marks a table with a T field, whose T tags hold time-order keys
    // (DQ-0250 step 2); see key_format_for.
    std::uint32_t key_format{1};
    // The kind of machine that built the LMDB env (xindex/lmdb_key.hpp
    // host_stamp(): "le64", "be64", ...), written as LMDB_HOST by the same
    // call that stamps KEY_FORMAT. LMDB's data.mdb is in the builder's byte
    // order and word size, so openCdx refuses a different stamp with a message
    // to rebuild (AIF-186 ruling M-d). Empty on a sidecar written before it.
    std::string lmdb_host;
    // DQ-0213 step 4c (owner card "Simple stamp line", 2026-12-21 PT): the env
    // keys EVERY row, deleted rows included (ruling D1, 2026-12-17). Written
    // as DELETED_ROWS_KEYED=1 by a full BUILDLMDB and by a brand-new container.
    // An env without it may have been built before D1 and lack the keys of
    // deleted rows. An older binary that rewrites the sidecar drops the line
    // (it writes only the lines it knows), so the stamp can only be lost,
    // never claimed falsely by a rebuild. It does not stop an older binary's
    // DELETE from erasing a key (owner accepted, the same as before 4c).
    bool deleted_rows_keyed{false};
};

TableIdentity build_identity(const xbase::DbArea& area);

// Sidecar path is "<container>.meta"
std::optional<MetaRecord> read_meta(const std::string& cdx_path, std::string* err = nullptr);

bool write_meta(const std::string& cdx_path, const MetaRecord& meta, std::string* err = nullptr);

bool matches(const TableIdentity& a, const MetaRecord& b);

// WM-14: set or clear the needs-rebuild mark in <cdx>.meta. A missing sidecar
// is written from the table's identity first. Clearing a sidecar that is not
// marked (or absent) changes nothing.
bool set_needs_rebuild(const xbase::DbArea& area, const std::string& cdx_path, bool on, std::string* err = nullptr);

// Record the table's current layout in <cdx>.meta. Call it only after EVERY tag
// was rebuilt from the current rows: openCdx refuses a container whose recorded
// layout differs from the table, and this is what lifts that refusal.
bool set_table_identity(const xbase::DbArea& area, const std::string& cdx_path, std::string* err = nullptr);

// The key format this binary builds for this table: 4 when it has a T field,
// 3 otherwise (xindex/lmdb_key.hpp).
std::uint32_t key_format_for(const xbase::DbArea& area);

// Record the env's key format in <cdx>.meta (written from the table's identity
// when absent), and the kind of machine that built it (LMDB_HOST). BUILDLMDB
// calls it after every tag was rebuilt.
bool set_key_format(const xbase::DbArea& area, const std::string& cdx_path, std::uint32_t key_format, std::string* err = nullptr);

// Step 4c: set or clear DELETED_ROWS_KEYED in <cdx>.meta (written from the
// table's identity when absent). BUILDLMDB sets it after every tag was built;
// a builder that skips deleted rows (the message-catalog seed) clears it.
bool set_deleted_rows_keyed(const xbase::DbArea& area, const std::string& cdx_path, bool on, std::string* err = nullptr);

} // namespace xindex::cdxmeta