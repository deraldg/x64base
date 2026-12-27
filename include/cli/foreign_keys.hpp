// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: foreign keys: the per-database catalog (SYSFKEY, SYSFKEYFLD) and the check every write takes
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: experimental

// foreign_keys.hpp -- AIF-184 / DQ-0279 phase FK2 (owner 2026-12-27: "build
// foreing key checks"), with the part of FK1 it stands on: the catalog and the
// FKEY verb. Plan and rulings FK-a..FK-m:
// docs/maintenance/X64_FOREIGN_KEYS_SCOPING_V1.md.
//
// WHERE THEY LIVE (FK-b). Two x64 tables in the database's schemas folder,
// beside SYSKEY and SYSRULEBIND, written supersede-or-append as those are:
//
//   SYSFKEY     one row per version of a foreign key: child table, its folder
//               (relative to the schemas folder), name, parent table, parent
//               key (the word PRIMARY, or a UNIQUE key's KEY_NAME), actions,
//               ENFORCE = HARD | SOFT, ORIGIN.
//   SYSFKEYFLD  one row per child field, KEY_SEQ in the parent key's order.
//
// The folder is stored because one schemas folder can serve several table
// folders, and two of them may hold a table of the same name. A foreign key
// governs the tables in its own folder only, parent included (FK-d).
//
// WHAT IS CHECKED. Only ENFORCE = HARD. SOFT is a declaration and nothing
// else, for ever (guard FKY_G9).
//
//   Child side   a new row, a changed reference, and a RECALL must name a live
//                parent row. A blank or NULL part means "no reference" (FK-e).
//   Parent side  a row still referenced may not be deleted, nor may its
//                referenced UNIQUE key change. ZAP, ERASE and DDL CREATE ...
//                OVERWRITE of a parent with live children are refused.
//
// Nothing here follows a CASCADE or SET NULL: that is phase FK3, not built.
// Until then such a foreign key refuses the delete, and says why.
//
// THE RACE (FK-h). One session adds a child while another deletes its parent.
// Both sides hold the PARENT table's lock from before they look until their
// write is done (Holds below), so one of them always sees the other's work.
// Only the parent is fenced: the two sides meet there, and a second fence on
// the child would add nothing. Parents are fenced in path order.
//
// "Could not check" is never "is fine": a parent that cannot be opened, a
// catalog that cannot be read or a fence that stays busy refuses the write.
//
// Crash replay does not come here: it finishes a commit that was checked.
// pydottalk's raw writes do not either (FK-m); FKEY VALIDATE finds what they
// broke.

#pragma once

#include "cli/key_index.hpp"
#include "xbase.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace dottalk::fkeys {

inline constexpr const char* kFkeyTable = "SYSFKEY";
inline constexpr const char* kFkeyFldTable = "SYSFKEYFLD";
inline constexpr const char* kPrimaryWord = "PRIMARY";

struct FKeyDef {
    std::string table;                 // the child, upper-case
    std::string dir;                   // the tables' folder, relative to the schemas folder
    std::string name;                  // upper-case, unique per child table
    std::string parent;                // upper-case
    std::string parent_key;            // PRIMARY, or a UNIQUE key's name
    std::string on_delete = "NONE";    // NONE | RESTRICT | CASCADE | SET NULL
    std::string on_update = "NONE";
    bool hard = false;                 // ENFORCE
    std::vector<std::string> fields;   // child fields, in the parent key's order
    std::string origin;                // provenance only
    std::vector<std::string> parent_fields;   // set by bind_parent, not stored
};

std::string join_fields(const std::vector<std::string>& f);

// Every live foreign key of one database. Empty when it has none. False with
// err when the catalog exists and could not be read.
bool load_database(const std::string& schemas_dir, std::vector<FKeyDef>& out, std::string& err);

// The foreign keys the table open in `A` is the child of, and the parent of.
bool keys_for_area(const xbase::DbArea& A, std::vector<FKeyDef>& as_child,
                   std::vector<FKeyDef>& as_parent, std::string& err);

// Whether a write to A has anything to check here (or cannot tell).
bool governs(const xbase::DbArea& A);

// The fields of A that belong to an enforced foreign key, upper-case.
std::vector<std::string> referencing_fields(const xbase::DbArea& A);

// Off switch for a session (DOTTALK_FKEY_CHECK=0), as DOTTALK_KEY_CHECK is.
bool check_enabled();

// The locks a passed check holds on parent tables. Keep it until the write is
// on disk, then drop it.
class Holds;
using HoldsPtr = std::shared_ptr<Holds>;

enum class Verdict {
    Ok,
    Refused,       // an orphan, or a parent still in use
    CannotCheck,   // the check could not run; the write is refused
    Busy           // a parent table is locked elsewhere; retryable
};

struct RowChange {
    std::uint64_t recno = 0;        // the existing row, 0 for a new one
    dottalk::keys::RowValues row;   // as the write would leave it
    bool insert = false;
    bool deleted = false;
    bool recalled = false;
};

struct TableChange {
    xbase::DbArea* A = nullptr;
    std::vector<RowChange> rows;
};

// Check one write: one table, or every member of a group commit, whose rows
// see each other (a parent and its first child commit together). Each area's
// cursor is put back. On anything but Ok, `why` is the whole sentence to show,
// starting with the SQLSTATE where there is one.
Verdict check(const std::vector<TableChange>& group, HoldsPtr& holds, std::string& why);

Verdict check_delete(xbase::DbArea& A, const std::vector<std::uint64_t>& recnos,
                     HoldsPtr& holds, std::string& why);
Verdict check_recall(xbase::DbArea& A, const std::vector<std::uint64_t>& recnos,
                     HoldsPtr& holds, std::string& why);

// The table at `dbf` is about to be emptied or removed (ZAP, ERASE, DDL CREATE
// ... OVERWRITE): refused while a row of another table refers to one of its rows.
Verdict check_table_removed(const std::filesystem::path& dbf, HoldsPtr& holds, std::string& why);

// Rows of A that name no live parent row, for ENFORCE, VALIDATE and a seed.
struct Orphans {
    std::uint64_t count = 0;
    std::vector<std::pair<std::uint64_t, std::string>> first;   // record, value; at most 10
};
bool find_orphans(xbase::DbArea& child, const FKeyDef& k, Orphans& out, std::string& err);

// The fields of the parent key `k` names, or empty with err.
bool parent_key_fields(xbase::DbArea& parent, const std::string& key_name,
                       std::vector<int>& fields1, std::string& err);

// The file of table `name` in `dir`, whatever the case of its name; empty when
// there is none.
std::filesystem::path table_file(const std::filesystem::path& dir, const std::string& name);

// ---- the writer (fkey_catalog.cpp, not in the SQL core) ----------------------

// The folder of `table_dir` as SYSFKEY stores it.
std::string relative_dir(const std::string& schemas_dir, const std::string& table_dir);

// Work out which key of the parent `parent_fields` name (its PRIMARY key or a
// UNIQUE key, FK-d) and put k.fields in that key's order. False with err when
// the parent is not there, has no such key, or a child field is missing.
// `declared` holds UNIQUE keys of the child table that are about to be stored,
// so a table being created can refer to its own.
bool bind_parent(const xbase::DbArea& child, FKeyDef& k, const std::vector<std::string>& parent_fields,
                 std::string& err, const std::vector<dottalk::keys::KeyDef>& declared = {});

// Store one foreign key: the live version of the same name is retired and this
// one appended. `changed` is false when it was stored already.
bool put_fkey(const std::string& schemas_dir, const FKeyDef& k, bool& changed, std::string& err);
// Retire a foreign key, or every one a child table declares.
bool drop_fkey(const std::string& schemas_dir, const FKeyDef& k, std::string& err);
bool drop_table_fkeys(const std::string& schemas_dir, const std::string& table_dir,
                      const std::string& table, int& dropped, std::string& err);

} // namespace dottalk::fkeys
