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
- **E6 CLI TABLE ON buffering.** Unchanged: it takes no lock until COMMIT,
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
