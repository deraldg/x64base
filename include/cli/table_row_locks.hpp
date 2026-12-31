// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the record locks behind TABLE ON changes, from the change to COMMIT or ROLLBACK
// project: project.x64base.runtime
// lane: AIF-162
// owner: member.derald
// status: supported

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

// TABLE ON AND THE LOCKS (AIF-162; owner 2026-12-28 PT, "I designed this to work
// with table and row locks").
//
// A change made under TABLE ON waits in the buffer until COMMIT. Its record is
// locked when the change is made, read again, and only then is the new value
// worked out. The lock is kept until the change leaves the buffer: COMMIT,
// ROLLBACK, or the table closing. A program that ends without either leaves
// locks that other programs on the same computer reclaim.
//
// The state belongs to a work area slot, like the buffer it guards. SQLSEL
// transactions keep their own row locks (lock_dml_rows) and use none of this.
namespace dottalk::table {

// Lock the current record for a change that will wait in the buffer, and read
// it again when the lock is new. True at once for a staged new row, which no
// other program can see, and for a record already locked here. False with `err`
// naming the holder after waiting up to SET REPROCESS.
bool lock_row_for_change(xbase::DbArea& area, int area0, std::string* err);

// The same for a set of records, all or none: on a refusal the records locked by
// this call are let go and `refused` names the one that stood in the way. From
// SET LOCKESCALATE records on, the table is locked instead of each record, if no
// other program holds one of its records. The cursor does not move.
bool lock_rows_for_change(xbase::DbArea& area, int area0,
                          const std::vector<std::uint64_t>& recnos,
                          std::uint64_t& refused, std::string* err);

// Let go of a record that was locked for a change which was then not made.
void release_row_if_unchanged(int area0, std::uint64_t recno);

// Let go of every lock whose change is no longer in the buffer.
void settle_row_locks(int area0);

// Are all buffered changes to existing records covered by a lock held here?
bool waiting_rows_are_locked(int area0);

// COMMIT, before that check: does no other program hold a record that was locked
// here? The lock files are asked, not this program's memory, because a lock can
// be removed from outside. One that went missing is taken again, so nothing can
// write the record between the check and COMMIT's own write, nor while a chunked
// COMMIT gives the table lock back between two chunks. `table_is_ours`: this
// program has the table lock; `beside_others`: it is the commit fence, beside which
// others may hold records. False: `recno` and `err` say which record and who.
bool hold_waiting_rows(xbase::DbArea& area, int area0, bool table_is_ours, bool beside_others,
                       std::uint64_t& recno, std::string* err);

// The check at COMMIT. False when a record no longer holds what it held when it
// was locked: something wrote it without asking for the lock. Moves the cursor.
bool waiting_rows_unchanged(xbase::DbArea& area, int area0, std::uint64_t& recno);
// The same for the record the area stands on, as just read.
bool current_row_unchanged(xbase::DbArea& area, int area0);

// COMMIT took the table lock (`fresh`: it was not held before). Did the waiting
// changes stand on one that went missing? Then the new one is theirs: true, and
// it is kept until they are gone.
bool table_lock_was_lost(int area0, bool fresh);

// This program wrote the current record itself, at once (RECALL): that is the
// content the check at COMMIT compares with from now on.
void note_row_written(xbase::DbArea& area, int area0);

// COMMIT wrote rows and must be repeated: the repeat finds its own values, so
// the check has nothing left to compare. The locks stay.
void forget_row_contents(int area0);

// UNLOCK asks: do waiting changes stand on the table lock? If so it now belongs
// to them and is released with them.
bool keep_table_lock_for_changes(int area0);
// LOCK TABLE asks for the reverse: the user holds the table lock from now on.
// False when it cannot be handed over: a big job's lock goes with its changes.
bool note_user_table_lock(int area0);

// One change to the current record: lock on the way in, and let go on the way
// out if no change was made after all.
class RowChange {
public:
    RowChange(xbase::DbArea& area, int area0) : area_(area), area0_(area0) {}
    ~RowChange();
    RowChange(const RowChange&) = delete;
    RowChange& operator=(const RowChange&) = delete;
    bool lock(std::string* err);

private:
    xbase::DbArea& area_;
    int            area0_;
    std::uint64_t  recno_{0};
};

} // namespace dottalk::table
