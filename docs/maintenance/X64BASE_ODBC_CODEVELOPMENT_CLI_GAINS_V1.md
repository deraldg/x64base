# What building the ODBC write mode did for the CLI (AIF-177)

Status: review-needed until committed. Author: Claude (member.ai.claude.cowork),
for member.derald. Written 2026-12-05 PT, at the end of WM-1..WM-9.

Source of every claim: the progress entries in
`docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` s15.1 (and s7.0 for the
INX routing fix), each with its commit, its red and green measurement and its
proof folder under `labtalk/proofs/runs/`. This document adds no measurement of
its own. Where it says "red", the scoping doc records the failing run.

## The thesis, and how this document tests it

The owner's claim: building a second client (the ODBC driver) over the same
engine improves the first (the DotTalk++ CLI). The driver does not have the
CLI's habits. It has no work areas, no active order, no SET commands, no
console, more than one connection in a process, and a host application that
reads every return code. Each of those differences walked a path the CLI
never walked, or walked one the CLI walked but never checked.

The test is narrow on purpose. An item counts only if all of these hold:

1. The change is in code the CLI runs, or in a build the CLI ships.
2. The ODBC work is what found it or required it. Defects found by the
   ODBC lane's probes or measurements count even when the CLI path showed them.
3. There is a measurement, not a reading of code: a red run before, a green
   run after, or a measured behaviour recorded as a finding.

Driver-only features (connection strings, `SQLEndTran`, `25006`, the harness)
are left out, however large.

## Result in one paragraph

Over nine steps and two days (2026-12-04 to 2026-12-05) the ODBC write-mode
lane fixed **13 CLI or engine defects**. Ten were silent, and nine of those gave
a wrong result with no message. Two of the nine lost data: a committed
transaction deleted on `USE`, and a 255-write wrap that committed an old value. It also
made **9 structural changes** that the CLI now runs on, and it **measured 4
defects it did not fix**, each named in a lane. The SQLSEL transcripts stayed byte-identical apart
from banner, verse and timings at every step, except where the owner ruled a
change (WM-5's S2 block).

## A. Defects fixed in the CLI or engine

| # | Defect, as the CLI user would have seen it | Silent? | How ODBC found it | Fix | Step, commit | Proof |
|---|---|---|---|---|---|---|
| A1 | `USE` deleted the journal of a COMMITTED transaction when the table's commit decision was recorded in another data root's SYS. The committed rows were gone. | yes, data loss | WM-9 crash probe: a driver crashed after its decision row, then the CLI opened the table | recovery asks the SYS slot, then the table's own data root catalog (`is_committed(key, dbf_path)`) | WM-9, `da8ac6162` | `20261205_aif177_wm9/run1_run2_cli_after_driver_crash_RED.txt`, `run3_...fixed.txt` |
| A2 | After `USE` recovered a crashed commit, `SET ORDER` on a CNX listed the recovered rows in their old positions | yes | the same crash probe, run2 | `USE` marks every bound CNX for rebuild after a replay that wrote rows, and says so | WM-9, `da8ac6162` | same folder, run2 and run3 |
| A3 | A CNX record write kept only the ACTIVE tag current; every other tag went stale. Direct REPLACE, CALCWRITE, REPLACE_MULTI and buffered COMMIT were all affected | yes | the driver has no active order, so "the other tags" are all of them; OW7 probes | the snapshot pair walks every CNX tag | WM-8a, `df268f39f` | CTest `dottalkpp_cnx_every_tag_test` (10 of 12 red before) |
| A4 | Buffered COMMIT with `SET INDEXTXN ON` updated only the active CNX tag and then skipped the rebuild | yes | same probes (owner folded it into WM-8) | same fix | WM-8a, `df268f39f` | `20261205_aif177_wm8a/` (`wm_cnx_two_tag_indextxn_probe.dts`, B2 `.F.` to `.T.`) |
| A5 | Buffered COMMIT on a VFP table with an INX order routed its re-sort to CDX/LMDB, failed and kept the buffer | no (it failed loudly) | OW7 index measurement for the driver | an active INX order routes to INX | `3972eaa3c` | CTest `dottalkpp_inx_commit_routing_test` |
| A6 | The bare INX rebuild guessed `<table>.inx`, so an INX named apart from its table was never rebuilt (VFP and dBASE) | yes | hidden behind A5 | the rebuild uses the attached INX | `3972eaa3c` | same CTest, red without the fix |
| A7 | `TABLE BUFFER HISTORY ON`: write priority wrapped at 255, so after 255 writes COMMIT applied an OLD value (300 REPLACEs stored 255) | yes, wrong value | OW13 scoping of statement savepoints for ODBC | 64-bit write sequence | WM-4a, `11f9f95a1` | `20261204_aif177_wm4a/run1_history_300.txt` |
| A8 | History mode counted writes, not records, against the buffer limit, so many edits to one record exhausted capacity | no | same scoping | capacity counts distinct records | WM-4a, `11f9f95a1` | `dottalkpp_table_state_store_test` |
| A9 | In a SQL transaction, the second of two UPDATEs to one row read only the first history entry and matched nothing | yes | savepoints need history ON in SQL transactions | `TableBuffer::fold_record` folds history as COMMIT does | WM-4b, `757410751` | `odbc_dml_context` D9 |
| A10 | `CTOD('01/15/2024')` returned a blank date (read year-first) | yes | WM-3e-2a date-forms measurement for the shared type gate | reads M/D/YYYY and MM/DD/YYYY first | `4e1db1eb3` | `20261204_aif177_fixes/calcwrite-ctod-cases.txt` |
| A11 | CALCWRITE cut a typed value to the field width before checking it: `12.3` into N(3,1) became `12.`, `"06/02/2024"` into D became `06/02/20` | yes | same measurement | typed values reach the gate whole | `c9e79b8b8` | same folder |
| A12 | A lost table-lock race on Windows leaked its lock sidecar under a live pid (lock protocol test 4 of 30 red) | yes | a flake in the WM-3e-2a gate run | the sidecar delete retries a sharing violation | `7fe6159df` | `20261204_aif177_lockflake/` (40 of 40 green) |
| A13 | `include/xindex/cdx_backend.hpp` switched LMDB on whenever `lmdb.h` was visible, so any machine with a global vcpkg integration linked LMDB into a build that was meant to be LMDB-free | build | the driver's LEGACY xindex build failed to load (`lmdb.dll` not found) | the build mode decides (`DOTTALK_WITH_INDEX && __has_include`) | WM-8b, `36ce8405d` | `dumpbin /dependents` on the driver DLL |

Found after the lane, by the AIF-177 regression refresh (2026-12-07), and so not
counted in the paragraph above:

| # | Defect, as the CLI user would have seen it | Silent? | How ODBC found it | Fix | Step, commit | Proof |
|---|---|---|---|---|---|---|
| A14 | `USER CAN host.shell FOR member.ai.regression` read ALLOW on an EXPIRED grant while `!` refused the same member with `requires approval: no live authorization grant`. The check an operator uses to diagnose a refusal said there was nothing to diagnose | yes | the first `REGRESSION RUN ODBC_DRIVER` was refused; the grant had lapsed 2026-11-27 and `USER CAN` disagreed with BANG | `user_can` calls `identity_refresh_clock()` before reading grants, as `agent_permitted()` does; the store's grant clock was otherwise whatever an earlier refresh left | AIF-177 regression refresh | build 2026-12-07 19:47:11: `USER CAN` ALLOW on live grant #8; ODBC_DRIVER and PKDURABLE refused before the renewal, PASS after |

Not counted, though close: A8 is a capacity rule rather than a wrong result,
and it is kept because the CLI's own `TABLE BUFFER HISTORY` user hits it.

## B. Structural changes the CLI now runs on

These are not bug fixes. Each is a place where the CLI's code was reshaped
so a second client could use it, and the CLI is now held to the same contract.

| # | Change | What the CLI gained | Step, commit |
|---|---|---|---|
| B1 | Journal and lock refusals carry a structured cause; a lock that vanishes while being checked is contention, not I/O (owner ruling) | one classification for every refusal, graded by the journal version gate | WM-1, `891aea977` |
| B2 | `execute_dml_statement` returns a `StatementResult`: kind, exact count, every SQLSEL line as a categorized diagnostic with an SQLSTATE | the CLI prints the same bytes, and its DML now has a machine-readable result (`X64BASE_SQLSEL_RESULT_TRACE`) | WM-2, `56999a3c2` |
| B3 | One field-store type gate for REPLACE, MULTIREP, CALCWRITE and SQL DML, with a refusal cause (three private copies removed) | one rule for what a field accepts; SQL refusals now say 22007, 22003 or 22018 | WM-3e-2a/2c, `cb1446e83`, `a6d46f27d` |
| B4 | The SQL core's source list is defined once, and the CLI's configure fails if it stops compiling a listed file; CTest builds and tests the driver from the same commit | the CLI and driver cannot drift silently | WM-3, `23f760c7a`, `1abcc804f` |
| B5 | Commit and rollback bodies moved into shell-free core files with an output sink | the commit protocol has a test that runs with no shell (`odbc_commit_core`) | WM-3e-2b, `52c8dfa61` |
| B6 | Per-connection DML context and table-state store, each locking as its own owner; thread-local acting owner | the CLI keeps the default context; two transactions in one process are now testable (`odbc_dml_context`, 15 cases) | WM-3a..3e-3 |
| B7 | Statement savepoints: a failed statement inside a SQL transaction is cut back to its mark; the transaction stays open | CLI SQL transactions survive a failed statement instead of rolling back whole | WM-4b, `757410751` |
| B8 | A SELECT inside a SQL transaction sees its own staged rows, in the CLI too (owner chose one rule for both) | standard read-your-own-writes in CLI SQL; SQLite is now the reference for SQLSEL_DML S2 | WM-5, `bd7316d4b` |
| B9 | The lock ladder: write-intent table lock, commit-pending sidecar, and a reader lease for single-table SELECT (closes F6) | a CLI SELECT can no longer read a table another owner is halfway through committing; `LOCK STATUS` and `LOCK WHO` show intent and pending | WM-6, `162bc935c` |

## C. Measured, not fixed

Each is recorded where it lives; none is hidden by the driver.

| # | Finding | Where it is recorded |
|---|---|---|
| C1 | The LMDB-mode CLI does not notice rows another writer changed past its index: order and SEEK stay stale, no message (the fingerprint checks layout, not content). The driver refuses DML on such tables until WM-14 | s15.1 WM-8c, `20261205_aif177_wm8c/run1_lmdb_cli_after_foreign_write.txt` |
| C2 | A CLI group commit on a table outside its data root writes its decision to the CLI's SYS, which a driver over that table does not read: A1 the other way round | s15.1 WM-9 |
| C3 | Bootstrap field constraints apply by field NAME to every table (STATUS, STATE, PRICE, AGE...), in the CLI and over ODBC alike | s15.1 WM-7b |
| C4 | A native CLI `COMMIT` outside a SQL transaction takes record locks one at a time and no pending mark, so a JOIN reader can arrive between two records | s15.1 WM-6, WAL lane |

## D. What this does and does not show

It shows that the second client kept finding defects from the first day to
the last: A5 to A8 and A10 to A12 on 2026-12-04, from the index, history-mode
and type-gate measurements; A3, A4, A9, A13, A1 and A2 on 2026-12-05. The two worst (A1, A7) were reachable from the CLI alone for as long as
the code had existed. They were found because the driver asked a question
the CLI never asked: "what happens to a write when nobody is watching the
console?"

It does not show that the CLI could not have found them another way. A
crash-recovery test suite or a property test of the buffer would have found
A1, A2 and A7. The claim is weaker and still useful: **the ODBC lane is what
made someone write those tests**, and its harness (160 probes, a crash hook,
a fixture byte guard) now runs against code the CLI shares.

## E. Where to look

- Lane doc: `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md`, s15.1.
- Proof folders: `labtalk/proofs/runs/2026120{4,5}_aif177_*`.
- Harness: `tools/odbc_inspect/` (`probes.psd1`; reports in `reports/`).
- CTests named above: `ctest --test-dir build -C Release -R "cnx_every_tag|inx_commit_routing|table_state_store|lock_protocol"`;
  driver: `ctest --test-dir build\odbc-check -C Release`.
