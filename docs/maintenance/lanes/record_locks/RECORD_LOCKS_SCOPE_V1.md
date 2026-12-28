<!-- @dottalk.file v1
subsystem: xbase
layer: doc
owns: record-level writer locks scope, rulings and phases
project: project.x64base.runtime
lane: record_locks
owner: member.derald
status: experimental
-->

# Record-level write locks: scope check (V1, 2026-12-19 PT)

Status: R1 in review (owner "go" 2026-12-19 3:50 PM PT). R2 and R3 not started.
Ruling being worked: Derald 2026-12-19 3:47 PM PT "record level locks"
(picked over per-cell commit and a staged-edit timeout).

## Decisions already made

- Owner 2026-12-19 3:47 PM PT: record-level locks for writers (over per-cell
  commit and a staged-edit timeout).
- RL-1 (owner 2026-12-19 3:50 PM PT): a same-row clash refuses that edit only,
  with HYT00; the transaction keeps its other staged edits.
- Ruling D2 (ODBC write mode) still stands for enlistment: never wait.
- Ruling OI-043 option A still stands: an INSERT always appends at commit and
  mints its record number there (table_commit_core.cpp apply_one_recno), so two
  writers' new rows cannot collide. E5 needs no new allocator.

## R1 as built (2026-12-19 PT, DQ-0160)

Engine primitives only. Nothing calls them yet, so every existing path behaves
exactly as before; R2 wires them into SQLsel behind a switch.

Locks (`include/xbase_locks.hpp`, `src/xbase/xbase_locks.cpp`):

| Call | File | Kind | Admits | Refuses / is refused by |
|---|---|---|---|---|
| `try_lock_table_writer` | `<file>.lock.w<fnv64(owner)>` | writer | readers, other writers, another writer's commit fence | FLOCK, PACK/ZAP hold, exclusive intent |
| `try_lock_record_staged` | `<file>.lock.<recno>` | stage | readers | another owner's REPLACE, staged row or FLOCK; `Busy` under another's fence |
| `try_lock_table_commit_fence` | `<file>.lock` | fence | readers until `try_mark_commit_pending` | foreign table lock, fence, short REPLACE lock |

- The writer sidecar sits in the `<file>.lock.` namespace on purpose: FLOCK and
  the exclusive intent already refuse any foreign sidecar there.
- Readers look past kinds writer, stage and fence (`SidecarSkip::ForReaders`);
  a CLI REPLACE's short record lock still fences them, as before.
- The fence looks past other writers' shared intent and staged rows
  (`SidecarSkip::ForFence`): row locks already keep those rows out of this
  commit.
- `release_held` (area close) drops staged rows and writer sidecars by the
  owner recorded with each; `release_user_locks` (UNLOCK) keeps them.

Journal slots (`include/cli/table_state.hpp`, `src/cli/table_state.cpp`):

- `journal_note_buffer_on(..., allow_slot=true)`: when `<dbf>.tbj` belongs to
  another live writer, take the first free `<dbf>.tbj<n>`, n = 2..64. Without
  the flag the call is unchanged (still refused as ForeignOwner).
- Recovery on open and `inspect_table_buffer_journal` read every slot; counts
  add up; the worst inspect answer wins.
- `other_journal_needs_recovery(dbf, except_log)`: for R2's fence, so a
  crashed writer's committed rows are replayed before anyone writes over them.
- ERASE companions include the slots; the name budget lists `.tbj64.lock` and
  `.lock.w<16 hex>` (both inside the 59-byte reserve).

Proof (cloud Linux, 2026-12-19 PT):

- `dottalkpp_lock_protocol_test`: new G10 `record_level_writers: PASS`
  (two writers, staged rows, REPLACE, readers, fence, pending, close, UNLOCK);
  G1-G9 still PASS.
- `dottalkpp_table_state_store_test`: 24 of 24 markers, new RLJ_J1..J7
  (slots 2 and 3, plain call still refused, slot listing, crashed slot needs
  recovery, own slot excluded, replay removes the slot, slot 1 reused).
- ctest 90 of 94 before the DQ-0162 fix (91 after) and REGRESSION CURATED SUITE 24 of 39: the same failures on
  clean development in this container (cloud data and environment), verdict
  lines identical.
- Windows: `D:\code\ccode\tmp\Check-RL1-Windows.ps1`.

Found on the way and fixed in the same PR (DQ-0162):
`dottalkpp_ddict_catalog_view_test` did not link on development (cmd_ddict.cpp
needs ddict_schema_model.cpp since the metadata viewer M4a move); now 226 PASS.

## R2 as built (2026-12-19 PT, DQ-0161)

SQLsel transactions use R1's locks when `DOTTALK_ROW_WRITE_LOCKS=1` (or ON).
Off by default: with the switch off every path is the old table-level intent,
byte for byte. R3 decides the default.

SQLsel (`src/cli/sqlsel_statement.cpp`):

- Enlist: shared writer intent (`try_lock_table_writer`) instead of the
  exclusive intent, and `journal_note_buffer_on(..., allow_slot=true)`, so each
  writer has its own journal slot. A borrowed lock (CLI FLOCK, TABLE ON) stays
  as it was.
- UPDATE and DELETE: each target row is locked (`try_lock_record_staged`)
  before anything is staged. Rows this transaction inserted, rows already held
  and recno 0 are skipped. `Busy` (another writer is committing) is retried up
  to the write wait (`SET REPROCESS`); `Refused` refuses THE STATEMENT with
  HYT00 (`DiagnosticCode::RowLocked`), releases the rows that statement took,
  and in an explicit transaction says the transaction is still open (RL-1).
  Once the rows are held they are read again, and the WHERE and the values are
  worked out again if one changed since the first read (2026-12-27; found by
  a LabTalk lesson: `docs/maintenance/FINDING_SQL_UPDATE_LOSES_ANOTHER_WRITERS_CHANGE_V1.md`).
- INSERT: no row lock; the row is appended at commit (OI-043 option A).
- Commit: the commit fence (`try_lock_table_commit_fence`, retried up to the
  write wait), then `other_journal_needs_recovery` (a crashed writer's
  committed rows are replayed first, refusal otherwise), then the existing
  pending mark and apply. `try_lock_table` now borrows an own fence, scanning
  with `SidecarSkip::ForFence`, so `cli::fence::TableFence` inside the apply
  works unchanged.
- Release: fence, staged rows, writer sidecar.

Engine fix found by the two-writer test (`src/xbase/dbf_file.cpp`,
`DbArea::appendBlank`): the new record number came from this area's in-memory
count. With two writers each committing an INSERT, the second area did not know
about the first one's row, named it as its own, and its field writes overwrote
it (both commits answered ok, one row lost). The decision above that OI-043
"cannot collide" was true only while one writer existed at a time. Now the
number comes from where the row was written (file end), never smaller than the
old rule. The bulk append path (IMPORTSQL) is single-writer and is unchanged.

Server wording (`gui/uidef/uidef_data_server.cpp`): HYT00 says another user is
changing this row, nothing was staged for this cell, and the other staged edits
are kept.

Proof (cloud Linux, 2026-12-19 PT):

- `uidef_two_client_test --row-locks` (new ctest `uidef_two_client_test_row_locks`):
  58 of 58. S2 clash = HYT00; S2b/S2c B stages and commits another row while A
  holds row 1, B's earlier edit survives; S8 two writers each insert and update,
  both commit, count +2 with distinct keys (failed before the append fix: one
  row lost); S9 a staged DELETE holds its row (HYT00 for the other writer).
- Table-level mode (switch off): 48 of 48, unchanged.
- Lock protocol G1-G10 PASS, table state store 24 of 24, ctest 91 of 95 (one skipped) and
  REGRESSION CURATED SUITE 24 of 39: the same failures as clean development in
  this container, verdict lines identical.
- Windows: `D:\code\ccode\tmp\Check-RL2-Windows.ps1`.

## R3: measurements before the default (2026-12-19 PT, DQ-0163)

New scenarios in `uidef_two_client_test`, record-level mode only:

- C2 (`--row-locks`): a server transaction holds a staged row, then the CLI
  runs. A CLI REPLACE of that row is refused after the write wait ("record is
  locked (lock exists)"); a REPLACE of another row goes in beside the server
  transaction; `LOCK TABLE` is refused ("record locked"); `LOCK WHO <n>` names
  the server worker's owner id; once the server commits, the CLI writes the row.
- C1 (`--crash-sqld <exe>`, a server built with `-DDOTTALK_SQLD_TEST_HOOKS=ON`,
  the ODBC regression's crash points): writer X dies at `apply-1` (decided, one
  of two rows applied) while writer Y holds a staged edit in its own journal
  slot.

Measured (cloud Linux, both modes PASS: table 48/48, row 89/89):

- Y cannot commit over X's unfinished journal: refused, HY000 "another writer's
  committed journal has not been recovered yet", Y rolled back.
- Readers get HY000 "committed transaction not yet applied" until a
  read-write open replays it (the existing single-writer rule).
- After a restart the first read-write open replays X whole (both rows, never
  half), and no journal slot is left.
- The next write asks for BUILDLMDB, because recovered rows skip index upkeep
  (WM-14, the same rule as one writer). After BUILDLMDB in the CLI, the dead
  writer's rows are written again (its locks were reclaimed).

Findings (for the default decision, not bugs):

- F1: a refused commit rolls back the whole transaction (ruling D2,
  `on_commit_failure`). RL-1 covers statements, not COMMIT.
- F2: inside a running server, a live connection that already has the table
  open does not replay another writer's crashed journal; only a new
  read-write open does. Y's refusal text says "close and USE the table", which
  over a server means reconnect.
- F3: `LOCK WHO` on a staged row prints "no member recorded": the stage lock
  carries the worker's owner id but not the member.
- F4: building x64base_sqld alone with `DOTTALK_INDEX_MODE` NONE (the `core`
  preset's default) fails to link (`-lxindex`); use LMDB.

## R4: record-level writers are the default (2026-12-19 PT, DQ-0194)

Owner 2026-12-19 7:39 PM PT (card): "Default on after test update".

- `row_write_locks_enabled()` is ON unless `DOTTALK_ROW_WRITE_LOCKS` is `0`,
  `OFF`, `NO` or `FALSE` (any case); those keep the table-level write intent
  (WM-6). Read at every enlistment from the live process environment (Windows:
  `GetEnvironmentVariableA`, because the CRT copy does not see a later change
  by the host process). The R2 text above ("off by default") describes R2.
- Windows Check-RL3 (2026-12-19 7:05 PM PT) with the switch on: everything
  passed except tests written for the table-level rule: ODBC probes
  `lock.two-conn-one-process`, `lock.first-writer-untouched` and the
  `odbc_dml_context` markers D6, D10, D11, D12 (cloud repro: the same four).
  No bug: with row locks the second writer succeeds.
- Tests for both rules: those two probes carry `Env=@{ DOTTALK_ROW_WRITE_LOCKS='0' }`
  (the probe runner sets a probe's Env for that probe alone, natively on Linux
  too); new probes `lock.row.second-writer-lands`, `lock.row.same-row-refused`
  (HYT00), `lock.row.first-writer-keeps-row`. `odbc_dml_context` runs D1-D15
  with the switch at 0 and adds RL1-RL3 (second writer beside an open
  transaction, same-row clash HYT00 statement only, FLOCK refused while a
  writer is open). `uidef_two_client_test` without `--row-locks` sets 0.
- F5 (fixed here): on Linux with unixodbc-dev installed the root build failed
  to configure the Workbench ("ODBC::ODBC ... the target was not found"):
  `cmake/X64baseOdbcClient.cmake` linked the directory-scoped imported target;
  it now links `${ODBC_LIBRARIES}` and `${ODBC_INCLUDE_DIRS}`.

Proof (cloud Linux): ODBC probe matrix (nolmdb) gate PASS 256, the 3 new
probes PASS; bindings/odbc ctest 8/8; two-app test table 48/48, row with C1/C2
89/89; ctest and REGRESSION CURATED SUITE same failure set as clean
development in this container (24 of 39, the same 15 names). The lmdb flavor
needs vcpkg here and is proven on Windows: `Check-RL4-Windows.ps1`.

Proof (Grimwood, Windows, 2026-12-19 7:55 PM PT, after PR 590 merged):
`Check-RL4-Windows.ps1` ALL PASS. Lock protocol incl. G10, table state 24/24,
DDICT view 226, sqld_smoke 186/186, two-app table 48/48 and row 67/67 (S8
both inserts kept), 4395 files unchanged, curated 39/39, ODBC driver
regression gate PASS both flavors (nolmdb 258, lmdb 266, 0 FAIL), all 5 lock
probes PASS, no journal slots left. Record-level writers R1-R4 are DONE.
Follow-ups filed as DQ-0197 (F2) and DQ-0198 (F3): F2 a live connection needs a reconnect to replay
another writer's crashed journal; F3 `LOCK WHO` on a stage lock names no member.

## R5: lock escalation past a measured N (2026-12-21 PT, DQ-0225)

Owner 2026-12-21 PT (card, after the columnar demo timed out on Grimwood):
"Escalate past a measured N"; plan approved ("good").

Why. Every staged UPDATE/DELETE row makes and removes its own lock file. On
Grimwood that was about 4 ms a row: ten 10,000-row UPDATEs took about 510 s
(the columnar_tour demo, PR 626 now fills under LOCK TABLE). On Linux a
10,000-row UPDATE made 40,110 opens and 20,012 unlinks. A run killed mid-way
leaves thousands of `<table>.dbf.lock.<recno>` files behind.

Prior art. SQL Server escalates row locks to one table lock at about 5,000
locks per statement and, when another session's lock blocks that, keeps its
row locks and tries again later (DB2 escalates on lock-list size). In the
tree: the WM-6 table write intent (the rule before R4, still there with
`DOTTALK_ROW_WRITE_LOCKS=0`) and the "borrowed" path (a caller's own LOCK
TABLE: SQLSEL takes no row locks).

As built (`src/cli/sqlsel_statement.cpp`, `src/xbase/xbase_locks.cpp`):

- Per-row cost first (owner rule: fix per-row costs before anything
  else). A commit's lock scan (`foreign_sidecars`, two scans per commit)
  read every staged-row file back, its own included. A staged row this
  process booked for this owner is now skipped without a read. 10,000-row
  UPDATE, Linux: 40,110 -> 20,092 opens.
- `lock_dml_rows`: before a statement's rows are locked, if the member's
  locked rows plus the rows this statement needs would reach N, it asks for
  `try_lock_table_intent` (the WM-6 write intent; refused while any other
  writer has its shared intent, a staged row or a fence on the table). Got
  it: its staged-row files are released and the member is `escalated`: no
  more row locks. Refused: it goes on row by row and asks again once the
  count has doubled.
- Commit of an escalated member: no fence (it holds the table), the same
  crashed-writer check, then the existing pending mark and apply. Release
  drops the intent first, then rows, then the shared intent.
- Other writers while a member is escalated: the table-level refusal of
  ruling D2, as for LOCK TABLE or the WM-6 intent (40001; in a manual
  transaction that means rolled back). Readers still read.
- `DOTTALK_ROW_LOCK_ESCALATE=<rows>` sets N; `0` / `OFF` / `NO` / `FALSE`
  never escalates. Read at enlistment from the live environment. Default
  1000 in PR 629; 100 since the owner's ruling below.
- INSERT takes no row locks (unchanged). The CLI's own REPLACE/RLOCK path is
  unchanged.

Proof (cloud Linux): `uidef_two_client_test --row-locks` (the server runs with
N = 3) 77/77 with new S10a (X's 3-row UPDATE escalates: no row-lock files,
Y refused 40001, the reader reads, X commits, then Y writes) and S10b (Y holds
a row, so X cannot escalate: 4 row-lock files, both commit); table mode
48/48; lock protocol and table state store PASS. Sweep (UPDATE of n rows of a
10,000-row table, best of 3, row locks vs escalated): about 35 microseconds a
row on Linux, indistinguishable below 300 rows; 1,000 rows 56 vs 23 ms;
10,000 rows 427 vs 73 ms. Windows sweep: `Check-LOCKESC-Windows.ps1`.

Grimwood (Windows, 2026-12-21 11:24 AM PT, `Check-LOCKESC-Windows.ps1`
after PR 629 merged): ALL PASS (lock protocol, table state 24/24, sqld_smoke
186/186, two apps 48/48 and 77/77 incl. S10a/S10b, curated 39/39, ODBC
nolmdb 258 / lmdb 266, all 5 lock probes). Sweep, UPDATE of n rows of a
10,000-row table, best of 3:

| rows | row locks | escalated | per row lock |
|---|---|---|---|
| 10 | 105 ms | 58 ms | 4.7 ms |
| 100 | 579 ms | 88 ms | 4.9 ms |
| 300 | 1,700 ms | 68 ms | 5.4 ms |
| 1,000 | 5,421 ms | 129 ms | 5.3 ms |
| 10,000 | 55,317 ms | 846 ms | 5.5 ms |

The time crossover is about 10 rows; the lock files cost about 150 times
what they cost on Linux.

Rulings after the sweep (owner 2026-12-21 PT, project chat): "default 100"
(card offered 10, 100, 1000 and 5000; 100 caps a statement's lock cost near
0.5 s on Windows while edits of a few rows keep row-level sharing), "set
yes" (a SET command for N) and "document it".

- `SET LOCKESCALATE [TO <rows>|OFF|DEFAULT] | STATUS | USAGE`
  (`src/cli/cmd_set.cpp`, shape of SET REPROCESS). The value lives in
  `xbase::locks` (`set_row_lock_escalation`, `clear_row_lock_escalation`,
  `row_lock_escalation`): a SET value wins; otherwise the live env
  `DOTTALK_ROW_LOCK_ESCALATE`; otherwise `kDefaultRowLockEscalation` = 100.
  Range 0..100000000; 0 / OFF never escalates.
- Spec `LOCK_ESCALATE` (one process: the SET surface, N = 5 escalation with
  the lock files checked, OFF). User manual: `docs/manuals/user/sqlsel.md`
  section 9a; pointers in `odbc.md` section 7 (which still described the
  table-level rule) and `performance.md` habits.

## What we have today (measured in M5c, cloud Linux and Grimwood)

- An app's first staged edit takes the whole table for its transaction:
  `<T>.dbf.lock` (kind "intent") plus the table journal `<T>.dbf.tbj` and its
  `.tbj.lock`.
- Any other app's edit on that table, on ANY row, is refused at once with
  40001 and its whole transaction is rolled back (ruling D2: never wait).
- No dirty reads, no lost update, stale grid refused, quit rolls back.
- This is ruled behaviour (ODBC write mode OW3/OW4), not a bug.

## Prior art (what already exists)

| Piece | Where | Use |
|---|---|---|
| Record lock API with an owner | `include/xbase_locks.hpp:186-198`, `src/xbase/xbase_locks.cpp:1085` `try_lock_record(area, recno, owner)` | Reuse as is: one `.lock` file per row, pid-stamped, stale-owner recovery, closes the table/record race |
| Record locks already taken by CLI REPLACE, CALC writes, LOCK, and buffered COMMIT | `cmd_replace.cpp:421`, `cmd_calcwrite.cpp:413`, `cmd_lock.cpp:187`, `table_commit_core.cpp:305-319` | A CLI write on a row a server app holds is refused for free |
| Write-intent table lock | `xbase_locks.cpp:983` `try_lock_table_intent` | Becomes shareable among writers (see E1) |
| SQLsel enlistment | `sqlsel_statement.cpp` ~12340-12400 | Where row locks get taken per staged UPDATE/DELETE |
| Parked design | ODBC write mode scoping section 5.3; WAL scoping S5 (first-committer-wins), ruling R-e deferred | 5.3 names the three missing parts: per-transaction journal, row-lock bookkeeping for staged rows, INSERT phantom rules |
| Lock tests | `src/tests/test_lock_protocol.cpp` (AIF-150 G6/G9 multi-process), `gui/uidef/two_client_test.cpp` (M5c, 48 checks) | Must stay green; two-client S2 flips from "refused" to "allowed on a different row" |
| Per-row lock file cost | DEV_QUEUE DQ-0075 (lock-file churn perf item), `group_commit_cost_probe.cpp` | Cost of one file per staged row is already measured territory |

## Named gaps (the only new work)

- **E1 Shared writer intent.** Today intent is single-owner. Change: many
  writers may hold intent on a table at once; a CLI FLOCK, PACK, ZAP, index
  rebuild, or DDL still needs the table alone and is refused while any writer
  holds intent.
- **E2 Journal per owner.** `<T>.dbf.tbj` is single-owner (journal rules
  R1/R2). Change: each writer gets its own journal `<T>.dbf.<owner>.tbj`; crash
  recovery on open replays or discards each one by its owner's state.
- **E3 Row lock at stage.** A staged UPDATE or DELETE takes the row's record
  lock (owner = the connection) and keeps it until commit or rollback. A
  second writer on the SAME row is refused; on any OTHER row it goes ahead.
- **E4 Commit fence.** Commit takes a short exclusive fence on the table only
  while it applies: write rows, append new rows (record numbers assigned
  here, so two writers' INSERTs never collide), header count, index upkeep,
  unique-key checks. Readers are unaffected (commit-pending flag already does
  this).
- **E5 INSERT.** New rows lock nothing until commit; unique keys are checked
  under the fence and a duplicate is refused at commit (23000), rolling back
  that transaction.
- **E6 CLI TABLE ON buffering.** (Superseded 2026-12-28 PT by `TABLE_ON_LOCKS_V1.md`: a buffered
  change now locks its record.) Unchanged: it takes no lock until COMMIT,
  and its COMMIT already takes record locks, so it is now refused on rows a
  server app holds instead of on the whole table. Its last-writer-wins on rows
  nobody holds (section 5.4) stays parked.

## Defaults I would take unless told otherwise

- Deadlock cannot happen: D2 stays "never wait", so a refused row lock
  returns at once.
- ODBC driver, x64base_sqld and the Workbench all get it through SQLsel; no
  client code changes except the GUI's refusal wording.
- Switch `DOTTALK_ROW_WRITE_LOCKS=0` restores table-level for one beta.

## Proof plan

- AIF-150 lock tests green, plus new multi-process cases: two writers on
  different rows both commit; same row refused; crash with two live journals
  recovers both; INSERT from two writers gets distinct record numbers;
  unique-key race refused for one.
- Two-client test rerun: S2 now allowed on another row, refused on the same
  row; no lost update; S3 stale grid still refused.
- Curated suite, ODBC driver regression (both flavors), sqld_smoke, Grimwood
  check script.

## Size and order

Engine core (owner `member.derald` for xbase_locks). Roughly: R1 = E1+E2 with
recovery and lock tests; R2 = E3+E4+E5 in SQLsel; R3 = two-client test,
driver regression, findings doc. Each its own PR and Windows check.
Needs a DEV_QUEUE row and un-parks part of WAL S5 (record that in ruling R-e).

## Rulings

- RL-1 (Derald 2026-12-19 3:50 PM PT, card): a same-row clash refuses that
  edit only. The transaction and its other staged edits stay; SQLSTATE HYT00.
  40001 keeps meaning "transaction rolled back" (journal R1/R2, commit
  contention).

## Follow-ups (2026-12-22 PT)

F2 was not so (measured 2026-12-22 PT, DQ-0197). A connection reopens its
tables between transactions, and that reopen replays the crashed commit: in
crash scenario C1 the refused writer's next statement, on the same
connection, found both rows whole. Only the refusal text sent people to a
reconnect; it now says the next statement replays it. As after any replay, an
LMDB-indexed table then asks for BUILDLMDB before the next write.

F3 is fixed (2026-12-22 PT, DQ-0198). A connection's lock owner now carries
the member the process is logged in as, so every lock it takes (writer, staged
row, fence, journal) names that member, and `LOCK WHO` prints it. The CLI
follows a later `USER LOGIN`. The ODBC driver has no login, so its locks still
say "no member recorded". Tests: two-app scenario S9, and
`REGRESSION SQLCONTEXT`.
