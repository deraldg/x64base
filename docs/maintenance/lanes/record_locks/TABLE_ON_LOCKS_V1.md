<!-- @dottalk.file v1
subsystem: cli
layer: doc
owns: the record locks behind TABLE ON changes, as built (AIF-162)
project: project.x64base.runtime
lane: record_locks
owner: member.derald
status: experimental
-->

# Record locks under TABLE ON, as built (V1, 2026-12-28 PT)

Status: BUILT, measured on cloud Linux; the Windows check is owed. Charter:
`docs/maintenance/AIF162_RECORD_LOCK_LIFETIME_LANE_V1.md`. This is the write-up for the item that
`LOST_UPDATES_REPAIR_PLAN_V1.md` left open.

## The design (owner, 2026-12-28 PT)

"I designed this to work with table and row locks." Program 1 does `TABLE ON` and `x = x + 1`, which locks the
record. Program 2 does the same and is told the record is locked. He approved five points ("do it"):

1. The lock is automatic, and comes before the read.
2. A clear refusal, at once or after a short set wait, that names the holder.
3. A crashed program's locks are cleared.
4. A table lock for big jobs.
5. A check at COMMIT.

He also chose "Fix it too" for repeated calculations before COMMIT.

Before this, a buffered `REPLACE` took no lock and COMMIT overwrote what others had saved: two programs that each
added 1 to 10 left 11. Locking by hand (`LOCK`, `LOCK TABLE`) already gave 12.

## As built

| Point | How |
| --- | --- |
| Lock | `src/cli/table_row_locks.cpp`. `REPLACE`, `MULTIREP`, `CALCWRITE`, `DELETE` take the staged record lock that SQL transactions use, read the record again, then work out the value. A value that fails lets go. |
| Several records | All are locked before the first is staged. One held record refuses the whole command. |
| Refusal | `record is locked (lock exists (held by [member,] process N))`, after the `SET REPROCESS` wait (1 second by default). |
| Big jobs | From `SET LOCKESCALATE` records (100) one table lock replaces the record locks. If others hold records it carries on record by record. |
| Release | COMMIT and ROLLBACK, for one table or a group. A `LOCK` or `LOCK TABLE` the user took stays. `UNLOCK` keeps what a waiting change needs. |
| Check at COMMIT | The record's bytes are compared with those at the first change. A difference refuses the whole COMMIT; nothing is written, the buffer is kept. |
| Crash | A lock whose program is gone on the same machine is cleared by the next one that needs it (this existed). Another machine's lock is never cleared by itself. |
| `APPEND` | Works beside another program's waiting change, with the same commit fence as SQL INSERT. It also no longer drops the user's own `LOCK TABLE`. |
| Repeated calculation | While a value is worked out, the record shows the values that wait. `? A` and `LIST` still show the saved ones. |

A waiting new row (`APPEND`, `INSERT` under TABLE ON) locks nothing: it has no record until COMMIT.

`TABLE BUFFER HISTORY ON` keeps every version of a value until COMMIT, but only inside one program, so it does not
settle a collision between two. It works as before.

## What stays open

- Editors that `set()` a field and call `writeCurrent()` themselves do not wait for these locks. The check at COMMIT
  catches a change they made.
- An older program takes no lock under TABLE ON. Beside it, the check at COMMIT protects only the newer one.
- A program that stands still with waiting changes keeps its records locked. The refusal names it; nothing times out.

## Cost

Cloud Linux, a table of 1,000 records, medians of nine, development 2d7c539074 against this change:

| Step | Before | After |
| --- | --- | --- |
| TABLE OFF, 1,000 single `REPLACE` | 485.5 ms | 490.3 ms |
| TABLE OFF, `REPLACE ALL` | 239.5 ms | 245.5 ms |
| TABLE ON, 90 single `REPLACE` (90 record locks) | 23.2 ms | 27.1 ms |
| Their COMMIT | 1.9 ms | 3.4 ms |
| TABLE ON, 1,000 single `REPLACE` (table lock from 100) | 255.1 ms | 241.0 ms |
| Its COMMIT | 14.3 ms | 13.1 ms |
| TABLE ON, `REPLACE ALL` | 55.1 ms | 46.5 ms |
| That COMMIT | 14.0 ms | 12.8 ms |

Grimwood (Windows), the same steps, medians of five, at 271284d23, before the table lock was answered from memory:

| Step | Before | At 271284d23 |
| --- | --- | --- |
| TABLE ON, 90 single `REPLACE` (90 record locks) | 89.8 ms | 225.8 ms |
| Their COMMIT | 8.7 ms | 55.8 ms |
| TABLE ON, 1,000 single `REPLACE` | 1,021 ms | 1,590 ms |
| TABLE ON, `REPLACE ALL` | 805 ms | 1,214 ms |
| One buffered `REPLACE` and COMMIT | 6.4 ms | 8.3 ms |

A record lock is a small file: about 2 ms for each on Windows. TABLE OFF did not get slower there. The last two
long rows also paid for reading the table lock file at every record, which is gone since; they are to be timed again.

## Proof

`src/tests/test_two_program_writes_cli.py` (ctest `dottalkpp_two_program_writes_test`): 33 cases, 16 of them for
TABLE ON. All hold; the program before this change fails 10.
