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

## One table in two work areas (repaired 2026-12-31 PT)

`USE <table> AGAIN` gives one program two work areas on a table, and one lock file serves both. Codex read in the source
that `ROLLBACK` in one area removed the lock although a change still waited in the other (board.worklog thread 1187), and
it was so. Another program could then change the record, and when both COMMITs met, both said "complete" and one change
was gone: 81 of 9,637 rounds with the COMMITs started within 4 ms (cloud Linux, df135a78c3). COMMIT in the second area, a
SQLSEL statement there, and the table lock of a big job had the same fault.

- **The last area lets go.** A record lock stays while another area of the program has a change waiting on it, or the
  user's `LOCK`. A table lock stays while changes wait on it (`xbase::locks::table_lock_waits`), also after
  `UNLOCK TABLE` in the other area, and goes with the last of them.
- **COMMIT asks the lock files, not its memory** (`hold_waiting_rows`), then compares the records. A record another
  program holds by now refuses the whole COMMIT ("rec 1 locked"); nothing is written and the buffer is kept. A single
  record whose lock file went missing is locked again before it is compared, so no write fits in between.

Two more faults from Codex's second reading (BBS #2714), both reproduced on Linux and repaired the same day:

- **Between two chunks of a COMMIT** (`SET COMMIT CHUNK`) the table lock is given back for a moment. A record whose lock
  file had gone missing was then free: another program changed record 1001, and the COMMIT wrote over it and said
  "complete". COMMIT now takes a missing record lock again, keeps a table lock it had to take again until the changes
  are gone, and compares each record once more when it writes it after such a gap. A record that differs is not
  written: "record 1001 was changed by something else while this COMMIT was running".
- **A borrowed table lock.** One `APPEND` in a second work area counted the first area's `LOCK TABLE` as its own, and
  closing the second area gave it away. A borrow now ends with the write (`xbase::locks::forget_table_borrow`), and
  closing an area leaves the table lock to any other area that holds it. `LOCK TABLE` in an area beside a big job's
  waiting changes now says that the lock ends with them; it used to promise one of its own.

The SQL server and the ODBC driver open a table once for each connection and cannot reach this through two areas.

COMMIT, cloud Linux, unoptimized build, 1,000 records, medians, before -> after: one record 0.57 -> 0.55 ms; 90 records
3.47 -> 4.13 ms; 90 beside another program's change 3.83 -> 4.43 ms; `REPLACE ALL` 16.0 -> 15.8 ms.
Grimwood, medians of six: 6.6 -> 9.6 ms, 85 -> 105 ms, 100 -> 122 ms, 56 -> 56 ms. The machine was not idle, and an
earlier run had the first two faster after the repair, so the sizes are approximate. The test passes there, 43 of 43.

## After a crash (repaired 2026-12-31 PT)

Codex's third reading (BBS #2764). A program killed in the middle of a journaled COMMIT gives its locks back. Another
program that already has the table open can then change a record the log still names, and the next `USE` wrote the old
value back over it. Two programs on Linux, the COMMIT killed at a random moment: lost in 10 of 30 rounds, and in every
round where the kill came before the end. A plain `TABLE ON` COMMIT of less than one chunk keeps no log and is not
affected; chunked COMMITs, `SQLSEL` and the ODBC driver keep one.

- **The log says what each record held before** (TBJ6, a `V` record: hashes, one for each disk sector the record touches).
  Recovery writes a record only if it still holds that, or finishes one a power cut left half written. A record
  something else has changed keeps that change. `USE` names it, and the log goes to `<table>.dbf.tbj.conflict`, so the
  value the COMMIT had is not lost.
- **A COMMIT that stops short says what still waits** (a `W` record). Records that did land are not replayed.
- **Changes made after the last marker are not replayed.** They were never committed.
- Recovery takes the table lock, or each record's lock. A record somebody holds is left, and the log stays for the next `USE`.
- An older build refuses a TBJ6 log and keeps it.
- `LOCK TABLE` taken before a big job stays the user's: the job no longer turns it into a lock that ends with COMMIT.

A group that commits two work areas on the same table keeps no `V` records, because both may change one record; its log is
replayed without that comparison. Since the repair below, a program that asks for locks cannot change such a table first.

### Three rarer faults (repaired 2027-01-01 PT)

Codex's review of that repair (board.worklog thread 1564, #3447 to #3453) named three more, all reproduced on Linux at
e071d6cc5 and all silent. Derald: "repair all".

- **A record COMMIT could not read** got no `V` record, so recovery could write over it unchecked. COMMIT now refuses
  before anything is written: "record N could not be read". The changes stay waiting.
- **A record is recovered whole or not at all.** A value that was damaged in the log, or that the table no longer takes,
  used to be skipped, the rest of the record written and the log deleted. Now nothing of that record is written, `USE`
  says how many were NOT WRITTEN, and the log stays as `<table>.dbf.tbj.conflict`. One bad new record leaves all the new
  records of that log out, because their numbers depend on each other.
- **No writes until `USE`.** A record that another program changed and changed back (`DELETE` then `RECALL`, or a field
  set to its old value) looks untouched, so no comparison can protect it. After such a crash every new lock on the
  table is refused: "a COMMIT on this table was interrupted and has to be finished first: open the table again with USE".
  Any program's `USE` finishes the COMMIT, and then writes work again everywhere. Reading is never refused.
  `xbase::locks::interrupted_commit_waits` asks after the lock is taken, and gives the lock back when it refuses. A
  program in COMMIT holds the locks of all its records until its log is gone, so locks held since before the crash stay good.

`USE` of a table that this work area already has open was a no-op; after such a crash it opens the table again, but not
while the area has waiting changes. A program with waiting changes keeps them when its COMMIT is refused. If no other program opens the table, it can do so
itself in a second work area: `SELECT 2`, `USE <table> AGAIN`, `SELECT 1`, `COMMIT`.

Codex's second look (thread 1564, #3576) found four places where that did not hold yet. All four were reproduced on Linux:

- **`USE` while the other program was still in COMMIT** counted as having opened the table, so if that program then died,
  this one could write beside its log. Only a log that this build can never replay (a newer build's, or a damaged one)
  stops refusing now. A record somebody holds while `USE` recovers, or a
  write that fails, keeps the table closed to writers until a later `USE` finishes it.
- **A COMMIT that stops halfway in a program that lives on** (the disk refuses a sync or a chunk's mark) gave the locks of
  the written records back, while its log would still write them again. The log's owner file now says `journal.unfinished`:
  "another program has an unfinished COMMIT on this table: finish it there with COMMIT or ROLLBACK, or close that program
  and open the table again with USE". Other work areas of that program are refused too. If only the last sync of the table
  failed, COMMIT is done and nothing waits, so the log goes to recovery at once and any `USE` finishes it. Where every
  changed record is still locked, or the log already leaves the written ones out, nobody is refused.
- **A list of waiting records (`W`) that was cut off** was read as a shorter list, and the log deleted with a record not
  written. It is cut off and ignored now. If recovery itself cannot write that list, the table stays closed to writers.
- **A field number such as `1x`** was read as 1. It now counts as damaged.

Grok's review (#3620) asked two more things:

- **A program of another container or machine that dies in COMMIT.** Nobody here can tell that it is dead, so `USE` takes
  its log for a live program's. Its record and table locks cannot be told dead either, so they stay and go on protecting
  every record its log names: writing is refused ("held by", "held from host"), reading works. Tried with a program killed
  in its own Linux PID namespace. To clear it: open the table with `USE` where the program ran, or, when it is certain
  that it is gone, delete ALL its lock files together, `<table>.dbf.lock*` and `<table>.dbf.tbj*.lock`, never the
  `.tbj`, and open the table with `USE`. Deleting only the record locks would take the protection away. A lock of a Linux
  container is also cleared by itself after that machine has started again.
- **A later record under TABLE ON** looked only for the usual log, not for a second writer's (`.tbj2`). Nothing wrong could
  be written, because COMMIT looks for all of them, but the refusal came late. Each record looks for all of them now, up
  to 100 waiting records (the usual SET LOCKESCALATE limit). Past that, with the limit raised or off, COMMIT still does.

Codex's third look (#3656), and a pass over the rest of that code for the same kinds of fault. All reproduced but the
last two, which are from reading the code:

- **A log that names a record the table does not have** was kept, and every later `USE` wrote its other records again, over
  what anybody had changed since. It is set aside as `.tbj.conflict` after the first `USE` now, with a message.
- **Numbers are read whole.** `-3`, `2x` or a number that is too large no longer counts in any record. A `W` with one settles
  nothing. A change whose record number is none: nothing of that log is written, and it is kept.
- **Any last record that was cut off** is ignored, not only `L`, `B` and `W`. Half a `K 1 1000` could make `USE` refuse the
  whole log, or skip records.
- **The mark `journal.unfinished`** is added to the owner file instead of replacing it, and read back. So the lock is never
  away, and a file that Windows will not delete for a moment does not matter. If it cannot be added either, the program
  keeps the locks of the records it wrote. An owner file that cannot be read refuses, as an unreadable lock always did.
- **A log, or the list of decided group COMMITs, that cannot be read** was taken for one that decided nothing, and the log was
  deleted. It is kept now, and writes are refused until it can be read.
- **A record that could be written only in part** is cut off the log again, or the log takes no more records.
- **A finished log that cannot be deleted for a moment** is tried again, and emptied if it stays.

Codex's fourth look (#3724): the lock check listed the folder, saw a second writer's log (`.tbj2`), and then listed the
folder again to find its name. If that second listing failed, the log was not asked and the write went through
(reproduced with a folder listing that fails once). The names from the first listing are used now; if that one fails, the
write is refused and the new lock given back. `USE` also took a folder it could not list for one without further logs. It
says so now, keeps what it does not know, and writes stay refused until a later `USE` can list the folder.

Cost, cloud Linux, a table of 1,003 records, medians of eleven, e071d6cc5 against this change: 500 single `REPLACE`
217.0 -> 215.7 ms; 500 `APPEND` 176.6 -> 174.6 ms; 200 `DELETE` and `RECALL` pairs 96.5 -> 98.4 ms; `REPLACE ALL`
211.1 -> 212.5 ms; 500 `REPLACE` under TABLE ON 121.0 -> 119.8 ms; 50 `REPLACE` and `COMMIT` 33.4 -> 33.6 ms; 50 SQL
`UPDATE` 423.9 -> 431.1 ms. All within 2%. Not timed on Windows, where looking for a file costs more.

## What stays open

- Editors that `set()` a field and call `writeCurrent()` themselves do not wait for these locks. The check at COMMIT
  catches a change they made.
- After a crash, an older program, or an editor that writes without a lock, can still change the table before `USE`.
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

Grimwood (Windows), the same steps, medians of three, 2026-12-28 PT. "271284d23" is this change before the table lock
was answered from memory; "Now" is development d73e52efa4.

| Step | Before | 271284d23 | Now |
| --- | --- | --- | --- |
| TABLE OFF, 1,000 single `REPLACE` | 7,742 ms | 7,772 ms | 8,134 ms |
| TABLE OFF, `REPLACE ALL` | 7,486 ms | 6,842 ms | 6,924 ms |
| TABLE ON, 90 single `REPLACE` (90 record locks) | 100 ms | 274 ms | 256 ms |
| Their COMMIT | 9.2 ms | 79.7 ms | 60.6 ms |
| TABLE ON, 1,000 single `REPLACE` (table lock from 100) | 1,179 ms | 1,793 ms | 1,373 ms |
| Its COMMIT | 41.9 ms | 42.6 ms | 45.4 ms |
| TABLE ON, `REPLACE ALL` | 949 ms | 1,311 ms | 959 ms |
| That COMMIT | 30.5 ms | 41.9 ms | 46.5 ms |
| One buffered `REPLACE` and COMMIT | 6.9 ms | 10.4 ms | 7.7 ms |

A record lock is a small file: about 1.7 ms for each on Windows, and as much as 0.6 ms more at COMMIT. So the dearest
case is just under 100 single changes, where the table lock takes over. Three runs, not five, because another build was
running; differences under about 10% are noise. The two-program test passes there, 33 of 33.

## Proof

`src/tests/test_two_program_writes_cli.py` (ctest `dottalkpp_two_program_writes_test`): 33 cases, 16 of them for
TABLE ON. All hold; the program before this change fails 10. Since 2026-12-31 PT 43 cases: the 10 new ones are for two
work areas and lost lock files, and the program before that repair fails all 10. The 8 after them
(51 cases) are for lost locks at COMMIT and borrowed table locks; the program before them fails 7, and the eighth
checks that a borrow does not keep the table locked. Since 2026-12-31 PT 54 cases: `LOCK TABLE` before a big job, and a
COMMIT killed halfway. `src/tests/test_journal_insert_once.cpp` has 35 new checks of the replay itself. Since 2027-01-01 PT 56 cases and 93 checks: no writes until `USE`, waiting changes
kept, `USE` where the table is open already, unreadable and damaged values. The program before that repair fails the
three new cases.
