<!-- @dottalk.file v1
subsystem: sqlsel
layer: doc
owns: measurements and repair plan for changes lost between concurrent writers (OI-101)
project: project.x64base.runtime
lane: record_locks
owner: member.derald
status: experimental
-->

# Lost updates between two writers: measurements and repair plan (V1, 2026-12-27 PT)

Status: REPAIRED on Linux, Windows check owed. Part 1 was merged 2026-12-27 as PR 1088 (OI-101). Parts 2
and 3 (OI-102) follow the owner's choice "Repair both", 2026-12-27 10:52 AM PT; "As built" below says how. Follows
`FINDING_SQL_UPDATE_LOSES_ANOTHER_WRITERS_CHANGE_V1.md` (OI-101, PR 1086) and
`RECORD_LOCKS_SCOPE_V1.md`.

## What was measured (cloud Linux, development f4f01f837, unoptimized build)

**Fault 1. SQL UPDATE and DELETE decide before they lock.** Two or more ODBC-style
sessions, each its own process, 40 statements each, `PAY = PAY + 1` on one row:

| Writers | Accepted | Kept, row locks (default) | Table locks: accepted / kept |
| --- | --- | --- | --- |
| 1 | 40 | 40 | 40 / 40 |
| 2 | 79, 79, 79 | 40, 40, 39 | 27 / 27 |
| 4 | 148, 154, 156 | 25, 43, 46 | 16 / 16 |

The same fault on demand, no luck needed: `odbc_dml_context_test` LU1 to LU8 runs the
other writer exactly between the read and the lock. Seven of eight fail today:

- LU1, LU8 UPDATE of one row and of two: the other change is overwritten.
- LU2 UPDATE whose WHERE no longer matches still writes.
- LU3 DELETE whose WHERE no longer matches still deletes the changed row.
- LU4 UPDATE of a row the other writer deleted reports 1 row.
- LU5 the same inside an explicit transaction. LU6 the same when it escalates to the table.
- LU7 with `DOTTALK_ROW_WRITE_LOCKS=0` passes: the table is locked before the read.

The ODBC driver and `x64base_sqld` run this same code (`sqlsel::execute_dml_statement`).

**Fault 2. A CNX index loses the other writer's rows.** A connection loads the whole
CNX file when it opens the table and saves the whole file at COMMIT. If another writer
commits in between, its index entries are gone and the file says it is clean. No unlucky
timing is needed, only two transactions that overlap. The row stays in the table and SQL
finds it by scanning; in DotTalk++, `SEEK 40` says "Not found" and LIST under that order
leaves the row out. Test: `odbc_session_test`, `index_kept_by_two_writers`.
LMDB indexes (`.cdx`) kept all entries in the same test (two UPDATEs and an INSERT).
With table locks the second writer is refused. The file is still loaded just before the
lock, so a much smaller gap remains there (read in the source, not measured).

**Fault 3. REPLACE writes back a whole old record.** `DbArea::replaceFieldEnveloped_`
locks the record but writes from the copy read when the record was reached. Two DotTalk++
processes on record 1: Y does `REPLACE A WITH A + 1`, X then does
`REPLACE B WITH B + 1`: Y's change to A is gone. Older than row locks, and
`DOTTALK_ROW_WRITE_LOCKS` has no effect on it. Not tested: LOCK first, then REPLACE.

**Not measured:** Windows, and the desktop apps themselves.
**Released drivers with faults 1 and 2:** ODBC 0.3.9 to 0.3.14 (row locks by default).

## Prior art

- PostgreSQL, READ COMMITTED: an UPDATE that waited for a row reads its newest version,
  checks the WHERE again and works from that version; if it no longer matches, it is skipped.
- In the tree: the row reader (`SourceRowReader::read_at`), the staged-row overlay, the
  commit fence, `other_journal_needs_recovery` (a check already made under the fence),
  and `RecordWriteLock`. Nothing new is needed besides calls to these.

## Repair

1. **SQL UPDATE and DELETE** (`src/cli/sqlsel_statement.cpp`). Lock the rows, read those
   rows again, check the WHERE again and work out the values again. A row that no longer
   matches is unlocked and left alone, and is not counted. Rows this transaction already
   held need no second read. The same after an escalation to the table lock.
2. **CNX index** (`table_commit_core.cpp` or the commit fence, `cnx_backend.cpp`). Under
   the commit fence, before the first row is written: if the CNX file changed since this
   connection loaded it, load it again, then maintain and save it.
3. **REPLACE** and the other single-record writes (`src/xbase/dbarea.cpp`). After the
   record lock, read the record again, then set the one field and write. A value worked
   out from the old record (`A + 1`) also has to be worked out again, so REPLACE takes its
   lock before it evaluates.

## As built (parts 2 and 3)

- **CNX** (`src/xindex/cnx_backend.cpp`). `<container>.lock` lets one program at a time save, with the same
  stale-owner rules as a table lock. A commit first loads the container again if another program saved it
  (`IndexManager::refreshIndex`). A save that still finds a state it did not load takes that program's order
  for the tags it did not touch, and sorts its own tags again from the table, where both programs' rows are.
  A container marked dirty while nobody holds the lock is one whose writer died, and is rebuilt as before.
- **REPLACE, MULTIREP, CALCWRITE**. Each takes the record lock first, reads the record again
  (`DbArea::refreshLockedRecord`, through `xbase::cli::lockForDirectWrite`), and only then works out the value.
  A scoped REPLACE checks its FOR, WHILE and filter again on a row that changed since it was chosen; one that
  no longer qualifies is left alone and not counted. `DbArea::replaceField*` does the same read, so its other
  callers are covered too.
- **COMMIT** (`table_commit_core.cpp`) read a row before locking it, the same fault; it now reads after.
- `DELETE` and `RECALL` already locked before they read. LMDB indexes are shared and were never affected.

## Still open

- Under TABLE ON, `REPLACE A WITH A + 1` works the value out when it is staged and holds no lock, so another
  program's change to the SAME field before COMMIT is overwritten. Other fields are kept.
- Editors that `set()` a field and call `writeCurrent()` themselves (`app_simple_browser.cpp` and others)
  were not changed.
- A program that only reads through a CNX order sees another program's saves when it writes or reopens.
- A program built before this repair can still lose changes, also beside a repaired one.

## Cost

Cloud Linux, unoptimized build, before -> after, medians of five; differences under about 10% are noise.

| Step | Before | After |
| --- | --- | --- |
| 200 single `REPLACE`, no index | 77 ms | 85 ms (0.04 ms each) |
| `REPLACE ALL` over 5,003 rows, no index | 1,200 ms | 1,280 ms (7%) |
| The same with a CNX | 1,441 ms | 1,514 ms (5%) |
| Buffered `REPLACE` and COMMIT of one row, CNX of 5,003 rows | 4.8 ms | 4.9 ms |
| SQL UPDATE of 10,000 rows (part 1, PR 1088) | 1,980 ms | 2,190 ms (10%) |

When another program did save the CNX in between, the save also sorts its own tags again from the table; that
grows with the table and was not timed on a large one. Windows is not measured.

## Proof

- `src/tests/test_two_program_writes_cli.py` (ctest `dottalkpp_two_program_writes_test`): two programs, 17 cases.
  With the repair all hold; the engine before it fails 10 of them.
- Four programs, 40 `REPLACE A WITH A + 1` each on one row: 160 accepted and 160 kept (before: 101 kept).
- Four programs, 20 writes each through one CNX, buffered and direct: the order is right (before: wrong both times).
- LU1 to LU8 and `index_kept_by_two_writers` pass in both ODBC flavors; `sqld_smoke` 320 of 320.
- Owed: the Windows check on scratch tables, then a new ODBC driver release (0.3.9 to 0.3.14 carry the faults).
