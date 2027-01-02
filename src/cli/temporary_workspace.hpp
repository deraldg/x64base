// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: temporary workspaces that are never written to the catalog
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Dot's USING WORKSPACE (DL70 to DL76 of the Dot language reference; the owner
// approved them on 2026-12-31 as an exception to ruling D10, which makes every
// other workspace durable from birth). Implemented in cmd_workspace.cpp, beside
// WORKSPACE NEW, SWITCH, OPEN and CLOSE, whose parts it uses. Prints nothing.
#pragma once

#include <cstdint>
#include <string>

namespace xbase { class DbArea; }

namespace cli::temporary_workspace {

// What the caller had before, for leave().
struct Entered {
    std::uint64_t handle = 0;
    std::uint64_t previous = 0;
    int previous_area = -1;
};

// Makes a child of `parent` (0: of the current workspace) and enters it, with an
// unused work area selected. False when the nesting limit is reached or no work
// area is free; nothing has changed then.
bool enter(const std::string& name, std::uint64_t parent, Entered& out);

enum class Opened { Yes, Missing, MemoOpenElsewhere, NoFreeArea, Failed };

// Opens a table of the DBF folder in the current workspace. A table that is open
// there already is left as it is. One that is open in another workspace gets a
// second work area in physical order, as USE ... AGAIN gives, and with its limit:
// not when the table has memo fields. `detail` is the folder, or why it failed.
Opened open_table(const std::string& name, std::string& detail);

// The current workspace, whether one is still there, and whether a table is open in it.
std::uint64_t current();
bool exists(std::uint64_t handle);
bool has_table(std::uint64_t handle, const std::string& name);
xbase::DbArea* find_table(std::uint64_t handle, const std::string& name);   // null: not open there
void close_table(std::uint64_t handle, const std::string& name);            // nothing when it is not open

// Goes to an open workspace for a while, with one of its tables selected. False
// when it has no table and no work area is free; nothing has changed then.
bool visit(std::uint64_t handle, Entered& out);

// Ends a visit: back to the workspace, folders and work area of before.
void go_back(const Entered& entered);

// ---- minidbs (DL119 to DL124) ---------------------------------------------------
// A payload is a MINIDB container: the tables, indexes, memos and rules of a
// workspace. Each of these gives the reason in `why` when it returns false.

// Packs the tables of the current workspace. With a name, the payload is also saved in
// the workspace catalog, as WORKSPACE SAVE <name> MEMO MINIDB does.
bool seal(const std::string* name, std::string& payload, std::string& why);
bool fetch_minidb(const std::string& name, std::string& payload, std::string& why);   // from the catalog

// Opens it in the current workspace, which enter() has just made. It lives in memory
// of its own until leave(), and its folders are the folders of the workspace.
bool open_minidb(const std::string& payload, std::string& why);

// Writes the tables, memos and rules of the current workspace to a folder on disk. One
// file that is there already refuses it all. `detail`: the folder, that file, or why.
enum class Written { Yes, Exists, Failed };
Written write_back(const std::string& folder, std::string& detail);

// Closes its tables, forgets it, and goes back to the workspace, folders and work
// area of before.
void leave(const Entered& entered);

} // namespace cli::temporary_workspace
