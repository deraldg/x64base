// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: SAVEPOINT and ROLLBACK TO over one area's waiting changes
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported

#pragma once

#include <cstddef>
#include <string>

namespace xbase { class DbArea; }

// OW13 option C (X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md 4.5): the table buffer can
// keep every version of a value until COMMIT, each with its own write sequence. A
// savepoint is a name for a place in that sequence, and going back to it drops the
// versions written since. SQL statements do the same for themselves
// (stage_dml_rows); this is the same machinery with a name on it.
//
// One work area, like COMMIT and ROLLBACK. Savepoints live as long as the waiting
// changes: COMMIT, ROLLBACK and closing the table end them.
namespace dottalk::table {

struct SavepointUndo {
    std::size_t writes_undone {0};
    std::size_t records_waiting {0};
};

// False with `err` when the area has no TABLE ON or its journal cannot be marked;
// nothing has changed then. A name already in use moves to here (`moved`).
bool set_savepoint(xbase::DbArea& area, int area0, const std::string& name,
                   bool& moved, std::string& err);

// Back to `name`, which stays; the savepoints after it are forgotten. Records with
// no change left are unlocked. False with `err`: nothing has changed.
bool rollback_to_savepoint(xbase::DbArea& area, int area0, const std::string& name,
                           SavepointUndo& undo, std::string& err);

// Upper-cases `name`; false when it is not a name (letters, digits and _, not
// starting with a digit, and not a word these commands use).
bool savepoint_name(std::string& name);

} // namespace dottalk::table
