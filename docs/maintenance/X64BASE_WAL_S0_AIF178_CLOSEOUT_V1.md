# AIF-178 WAL snapshot reads, stage 0 -- closeout V1

Status: **built and tested on Grimwood, uncommitted.**
Owner: `member.derald`. Author: `member.ai.claude` (project thread "Scope
WAL-based snapshot reads"). Date: 2026-12-03.
Lane: `wal-snapshot-s0`, AIF-178 (claim `coordination/aif/AIF-178.claim`).
Baseline: `development` at `b8537fa59`.
Plan: `docs/maintenance/X64BASE_WAL_SNAPSHOT_READS_SCOPING_V1.md` sec 12 (S0),
measurements `docs/maintenance/X64BASE_WAL_S0_M3_M4_MEASUREMENTS_V1.md`.
Authorization: owner, 2026-12-03, card "Go: M1 to M4 as proposed", then
"continue as planned".

---

## What changed

| Item | Change | Files |
| --- | --- | --- |
| **M1** journal owner (H1) | A transaction's `<table>.dbf.tbj` now has an owner lock `<table>.dbf.tbj.lock` (same atomic-create sidecar and AIF-116 stale rule as table locks). Taken at buffer-on, released when the log is removed or handed to recovery. | `include/xbase_locks.hpp`, `src/xbase/xbase_locks.cpp` (`try_lock_path`, `unlock_path`, `path_lock_holder`), `include/cli/table_state.hpp`, `src/cli/table_state.cpp` |
| M1 refusals at buffer-on | `journal_note_buffer_on` refuses (prints why, sets `open_refused`) when: another area of this session is writing the same log; another live session owns the lock; or the log on disk still holds a `C` or `P` marker (a kept, unrecovered commit). A refused open stays refused: `journal_note_change`, `journal_begin_commit` and `journal_begin_prepare` return false, so COMMIT cannot apply without a write-ahead log. Commit and rollback only delete a log the area owns. | `src/cli/table_state.cpp` |
| M1 recovery checks liveness | `recover_table_buffer_journal` skips (keeps, does not replay or delete) a log that is open in this session or whose owner lock is held by a live session; it takes the lock while it works and gives it back. | `src/cli/table_state.cpp` |
| M1 closes the AIF-161 bound | The "KNOWN BOUND" in `cmd_commit.cpp` (a log kept after a failed table sync was truncated by the next transaction) is closed by the marker refusal; comment updated. | `src/cli/cmd_commit.cpp` |
| **H3** (found and fixed) | After the first COMMIT, the lazy reopen of the journal fell back to a cwd-relative `area<N>.tbj`, which recovery at USE never looks for. The shell now installs a resolver from area to open table, so the lazy reopen uses `<table>.dbf.tbj`. | `include/cli/table_state.hpp`, `src/cli/table_state.cpp`, `src/cli/table_buffer.cpp` |
| **M2** memo before DBF (H2) | COMMIT flushes and `durable_sync`s the memo store (via `cli_memo::memo_backend_for`) before the DBF sync; on failure it keeps the log and warns, as it does for a DBF sync failure. | `src/cli/cmd_commit.cpp` |
| **F-1** RECALL bypass | New `DbArea::recallCurrent()` (mirror of `deleteCurrent`); RECALL uses it instead of its own `std::fstream` and classic 32-bit header offsets. | `include/xbase.hpp`, `src/xbase/dbf_file.cpp`, `src/cli/cmd_recall.cpp` |
| Tests | 22 new markers in the journal gate: L0-L5 (lock lifecycle, foreign live owner, kept log, two areas, resolver, recovery vs open writer) and R0 (recallCurrent). Declared total 80 -> 102. | `src/tests/test_journal_version_gate.cpp` |

M3 needed no code (gate already shipped in `v0.6.0`); M4 is the inventory in
the measurements doc.

## Evidence (runtime-proven, Grimwood, MSVC Release, 2026-12-03)

- `.\build.ps1`: Built OK, no compiler errors.
- `test_journal_version_gate`: `JOURNAL VERSION GATE: PASS -- 102 of 102
  marker(s), 0 red.` The first run had 3 reds: L3 and L4 read the log back
  before the writer flushed (the writer only flushes at COMMIT, by design), and
  the declared count was one short. The test now commits before reading back.
- `ctest`: 43 of 44 on the first run; the one failure was the gate test above,
  which then passed on its own (`ctest -R journal_version_gate` 1 of 1). The
  full ctest was not rerun after the test-only fix.
- `REGRESSION CURATED SUITE`: 39 of 39 PASS, isolation before and after ok.
  Targeted: GRPFAIL PASS, GRPNATIVE PASS, WORKSPACE_MEMO PASS,
  WAL_COMMIT_ROLLBACK W1/W2 .T. (not graded), INDEX_TXN red only with
  DOTTALK_INDEX_TXN off (its stated baseline), all .T. with SET INDEXTXN ON.
- No `*.tbj` or `*.tbj.lock` left under `dottalkpp\data` after the runs.

## Findings not fixed

- **F-2.** `writeCurrent` addresses the record with the 32-bit `_crn`
  (`src/xbase/record_view.cpp:283`), so a record past INT32_MAX would be
  misaddressed. Source-evidenced, not run.
- **F-3.** The area-bound `MemoManager`'s backend is never set, so the
  `mm->flush()` in COMMIT is a no-op; M2 uses `cli_memo::memo_backend_for`
  instead. Source-evidenced.
- **F-4.** The lock stale rule tests the recorded pid on THIS host only; it
  does not compare host names. A lock written from another machine on a
  network share whose pid is not alive here would be judged stale. Matters for
  R-f (WAL on network shares) and must be settled in S3. Pre-existing, applies
  to all lock sidecars.
  **Fixed 2026-12-05 in AIF-177 WM-12** (host id in every sidecar, one stale
  predicate; reproduced first with WSL beside Windows). Record:
  `X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` s15.1 "WM-12". The SMB measurement
  there is loopback only; S3's two-machine obligation stands.
- RECALL is still unbuffered under `TABLE ON` (unchanged semantics, stated).
- `MEMO_RAM_HELLO` regression is UNMEASURED (RAM table reopen fails before the
  memo check). Looks like a RAM-mount fixture problem; not shown to be caused
  or fixed by this lane.
- Caller to know about: `sqlsel_statement.cpp` (around :4381, AIF-177 area)
  calls `journal_note_buffer_on`; it can now return false with a printed reason
  where it used to truncate. Not edited here.

## NOT CLAIMED

- Network-share behaviour of the owner lock (F-4) is not tested.
- A crash between memo sync and DBF sync was not injected; M2 is ordering,
  proven by build and suite, not by fault injection.
- Full ctest after the final test-only edit was not rerun.

## GOOD NEIGHBOR

- WHAT CHANGED: the ten source files above, this file, the AIF-178 intake row.
- WHOSE AREA: table buffer journal, locks, COMMIT, RECALL. The intake queue
  file also carries another session's uncommitted edits (AIF-176 row, moved
  AIF-177 row); stage only the AIF-178 hunk.
- VERIFY: rebuild, run `test_journal_version_gate`, `REGRESSION CURATED SUITE`.
- UNDO: revert the commit.
