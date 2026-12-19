// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the shared folder walk, index finder and read-only tag reader
// project: project.x64base.runtime
// lane: self_describing_objects
// owner: member.derald
// status: supported
//
// ONE PLACE for three questions several metadata commands used to answer
// each in their own way (metadata refactor R2, DQ-0100; owner 2026-12-17 PT:
// "describe database is working so you win but we have redundent code we
// need to refactor"):
//
//   which tables are in this folder     list_dbfs        (WORKSPACE OPEN's walk)
//   which index container goes with it  find_index_*     (WORKSPACE OPEN's search)
//   which tags does that container hold read_tag_dir     (read-only)
//   which field is a tag named for      field_for_tag    (descriptor tokens too)
//   all of the above for one open table table_index      (DESCRIBE DATABASE,
//                                                         x64base_sqld META 4)
//
// The search rules are WORKSPACE OPEN's, moved here from cmd_workspace.cpp
// unchanged: beside the DBF, then the INDEXES slot, then the flavor slot as
// a last resort (AIF-099 cross-slot fix). A caller may name extra folders,
// searched right after the DBF's own (DESCRIBE DATABASE passes a bundle's
// indexes/ folder); WORKSPACE OPEN passes none.
//
// read_tag_dir opens the file with an ifstream and the generated disk
// readers: it never creates, writes or locks anything (cdxfile::open opens
// read/write and creates a missing file; IndexManager writes a .meta).

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace cli::tableidx {

enum class IndexMode { None = 0, Auto, ForceCnx, ForceInx, ForceCdx };

// x64 and vector tables index into CDX; classic DBF into CNX/INX.
IndexMode default_index_mode_for_area(const xbase::DbArea& A);
IndexMode effective_index_mode_for_area(const xbase::DbArea& A, IndexMode requested);

std::optional<std::filesystem::path> find_index_for_dbf(
    const std::filesystem::path& dbfPath, IndexMode mode, bool fallback,
    bool allow_cnx_cdx_compat = true,
    const std::vector<std::filesystem::path>& extra_dirs = {});

// Auto resolves by the open table's flavor; Auto never takes the .cdx
// spelling of a CNX (compat is for an explicit mode).
std::optional<std::filesystem::path> find_index_for_open_area(
    const xbase::DbArea& A, const std::filesystem::path& dbfPath,
    IndexMode requested, bool fallback,
    const std::vector<std::filesystem::path>& extra_dirs = {});

// The .dbf files of one folder, not recursive, engine scratch tables left
// out, sorted by file name ignoring case (lower-case compare).
std::vector<std::filesystem::path> list_dbfs(const std::filesystem::path& dir);

struct TagEntry {
    std::string   name;          // upper case, as the directory stores it
    std::uint32_t flags = 0;
    std::uint32_t key_len = 0;   // 0 after BUILDLMDB (keys live in the env)
    bool unique() const { return (flags & 0x0001u) != 0; }   // CDX and CNX
};

// The tag directory of a .cdx or .cnx (by extension, case ignored).
// false + err on a file that cannot be read or is not that kind of container.
bool read_tag_dir(const std::filesystem::path& container, std::vector<TagEntry>& out, std::string& err);

// The field a tag is named for: its logical name, or for an x64 name longer
// than 10 bytes the descriptor token the writer used
// (xbase::field_name_policy::plan_x64_unique_fallback: Shipment_ID ->
// SHIPMENT_I, a colliding Warehouse_Name -> WAREHOUS~1). 0-based field
// index, or -1 for an expression tag or a renamed field.
int field_for_tag(const xbase::DbArea& A, const std::string& tag);

// One open table's index container and its tags, each matched to its field
// (metadata viewer M5a, DQ-0095): the container find_index_for_open_area
// finds (Auto, no fallback, `extra_dirs` right after the DBF's own folder),
// the tags read_tag_dir reads, the field field_for_tag names. DESCRIBE
// DATABASE and x64base_sqld's META kind 4 both answer from this, so the two
// cannot disagree. Read-only, as read_tag_dir is.
struct TableIndexTag {
    std::string   name;        // upper case, as the directory stores it
    std::string   field;       // logical field name; empty = expression tag or renamed field
    bool          unique = false;
    std::uint32_t key_len = 0; // 0 after BUILDLMDB (keys live in the env)
};
struct TableIndex {
    std::filesystem::path      container;
    std::string                format;   // CDX, CNX or INX (an INX has no tag directory)
    std::vector<TableIndexTag> tags;
    std::string                error;    // set when the tag directory could not be read
};
std::optional<TableIndex> table_index(const xbase::DbArea& A, const std::filesystem::path& dbfPath,
                                      const std::vector<std::filesystem::path>& extra_dirs = {});

} // namespace cli::tableidx
