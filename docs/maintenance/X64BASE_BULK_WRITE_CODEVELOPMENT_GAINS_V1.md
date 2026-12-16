# What the bulk-write lane found besides buffering (2026-12-14/15)

Status: review-needed until committed. Author: Claude (member.ai.claude.cowork),
for member.derald. Written 2026-12-15 PT, thread "Make bulk row writes universal".

Sibling of `X64BASE_DOGFOOD_COORDINATION_CODEVELOPMENT_GAINS_V1.md`,
`X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md` and
`X64BASE_USER_MANUAL_CODEVELOPMENT_ENGINE_GAINS_V1.md`, in the same section
shape (A fixed, B structural, C measured and not fixed), plus two sections of
their own: the discoveries the owner asked to have recorded (D) and the
crossover sweep that measured them (E).

## The chain, in order

1. Derald: "it makes sense if we have a bottleneck in our exports too." A read
   of every multi-row writer found 14 that appended row by row, two flushes a
   row (plan: Claude Doc "Make bulk row writes universal", rulings B-a..B-g).
2. "We need to make sure our buffering solution is universal." One writer
   (`cli::bulk::RowSink`, include/cli/bulk_rows.hpp) and one reader
   (`cli::bulk::RowSource`, include/cli/bulk_source.hpp) now serve IMPORTSQL,
   IMPORT CSV, APPEND n, COPY TO AS, SORT TO, AUTODBF, M365 INTO, DDL SEED
   BLANK, EXPORT and BUILDLMDB (PRs 226-231, 233, 237). Windows, 10,000s of
   rows: 26 to 2,900 times faster, output byte-identical.
3. "Yes I want" SQLSEL INSERT fast. It was not the write path. Three per-row
   costs sat under it, none of them a write (section A).
4. "There must be a point where using buffering is harder and slower than not
   using it when scope is small." The sweep (section E) measured that point.

## A. Fixed

| Id | What was wrong | Found by | Fix |
|---|---|---|---|
| A1 | Every SQLSEL INSERT value re-read the field-rule catalog from disk: about 200k lookups for 2,000 rows | strace of a 2,000-row INSERT, Linux | `rules::SnapshotScope` held for the statement (PR 235) |
| A2 | COMMIT wrote and fsynced a record-lock file for every inserted row while it already held the table lock | same strace: 2,008 fsyncs | skip per-row lock files under the own table lock (PR 236, owner card "Yes, skip them") |
| A3 | COMMIT re-borrowed its own table lock on every appended row: read the lock file, re-validate it, list the directory for record locks (about 15 file operations a row) | strace + gdb, after A1/A2 left 1 ms a row on Windows | `append_fenced(..., caller_holds_fence)` (PR 238). Windows 2,000 rows: 2.40 s to 0.22 s |
| A4 | SQLSEL INSERT was quadratic past 5,000 rows: `TableBuffer::add_change` re-counted every distinct record (O(n)) for each new record once the ENTRY count reached the 10,000 cap, and history mode holds one entry per field | the crossover sweep's 10,000-row column | caller pre-checks the batch, `capacity_prechecked` (PR 242). Linux 10,000 rows: 2.7 s to 0.11 s |
| A5 | Spec BUILDLMDB_BULK named env folders in lower case (`blba.cdx.d`), so on Linux every dump failed and the spec could never pass | running the spec in the cloud | real case in the script (PR 237) |

## B. Structural

| Id | What | Where |
|---|---|---|
| B1 | One writer and one reader for every multi-row command, one switch `DOTTALK_BULK=0` back to the per-row path for comparison | include/cli/bulk_rows.hpp, include/cli/bulk_source.hpp |
| B2 | A staged bulk row can be marked deleted, so SORT/COPY of deleted rows no longer needs the per-row path (core change 1, owner scope check) | `DbArea::bulkAppendCommitRow(bool deleted)` |
| B3 | Keys are counted forward instead of scanned per inserted row (COMMIT key counter, APPEND n) | table_commit_core.cpp `CommitKeyCounter`, append_support.cpp |
| B4 | A repeatable crossover sweep, row-count checked, start-up excluded | tools/bench/bulk_crossover.py |

## C. Measured, not fixed

| Id | Finding | Evidence | Open item |
|---|---|---|---|
| C1 | Every SQLSEL statement has a fixed cost of about 25 ms on Windows, against about 2 ms on Linux, before any row is written | sweep, 1 to 10 rows, both modes (section E) | next SQLSEL speed target if wanted; not profiled yet |
| C2 | COPY TO AS and SORT TO cost 7 to 9 ms for a 1-row table on Windows (0.2 ms on Linux) | sweep, 1 row | same shape as C1: per-command file work, not rows |
| C3 | The per-row reference path for SQLSEL INSERT with a key is quadratic: each row scans the table for the next key. 1,000 rows 6.3 s, 10,000 rows 660 s on Windows | sweep, `DOTTALK_BULK=0` column | it exists only for comparison (bulk on: 0.61 s); no fix proposed |
| C4 | EXPORT gains nothing from the block reader at any size (ratio 0.7 to 1.3, noise) | sweep | the file system cache already serves sequential reads; kept for the single-reader rule, not for speed |

## D. Discoveries (owner: "note these facts as discoveries")

**D1. Buffering goes last.** A buffer makes a slow path fast enough that
nobody looks under it, so the small per-row costs it hides keep adding up.
SQLSEL INSERT was 17.6 s for 2,000 rows on Windows with the write path
already buffered; the time was in A1, A2 and A3, none of which is a write.
Rule (Derald, 2026-12-15 PT): in an optimization lane, fix and measure the
per-row costs first; add buffering or caching last.

**D2. Buffering has a size crossover, and here it sits at or below one row.**
Derald's expectation was that below some N the buffer's fixed cost (setup,
flush, the second code path, the longer crash and lock window, memory) makes
it slower than writing directly. The sweep measured it (section E): on both
Windows and Linux, no writer is slower with the buffer at any size beyond the
run-to-run noise, and every writer except EXPORT is clearly faster from 5 to
30 rows on. The cost of buffering at small N is real but it is not time: it
is the second path to keep correct (B1's switch, the identity specs) and the
wider window a crash can leave half-written. So the measured threshold is:
no threshold. Today's gates stay (APPEND n buffers from 2 rows; the others
always). Re-run the sweep when a writer changes.

**D3. It is the same question as choosing an index, sort or search by size.**
Derald tied the crossover to "which is the right index/sort/search to use".
The B+tree lane already asks it for index engines: "scope vs session time vs
worktype = index type selection" (Derald, 2026-12-13), where the sorted index
wins small reads and loses on edits and the tree pays more to build
(`BPTREE_REUSE_IDX_MINIDB_SCOPING_V1.md`, "Derald's AUTO theory";
INDEXENGINE_AUTO_DESIGN_V1, kept in the project files until AUTO is built).
Both are one rule: a technique with a fixed cost and a lower per-item cost
pays off past a measured break-even, and the break-even is measured, never
guessed. The two benchmarks should feed one decision surface: IDXBENCH rows
for index engines, the crossover CSV for writers.

## E. The crossover sweep

`tools/bench/bulk_crossover.py`: eight writers, sizes 1 to 10,000 rows, bulk
on (default) against `DOTTALK_BULK=0`, 7 runs each with the first dropped,
the order of the two modes alternating by size. SET TIMER gives each
command's own time, so process start-up is in no number, and every write's
row count is checked.

Windows (Grimwood, MSVC 19.44 Release, engine at e3cb13a65 with PR 242),
median ms, on / off (ratio, below 1.0 = buffered is faster):

| writer | 1 | 2 | 5 | 10 | 30 | 100 | 1,000 | 10,000 |
|---|---|---|---|---|---|---|---|---|
| APPEND | 7.3 / 5.0 (1.46) | 5.6 / 6.9 (0.81) | 5.8 / 13.0 (0.45) | 6.2 / 30.6 (0.20) | 6.1 / 67.4 (0.09) | 6.5 / 229 (0.03) | 9.5 / 2,160 | 10.3 / 22,251 |
| IMPORT CSV | 4.6 / 3.9 (1.18) | 3.7 / 5.2 (0.71) | 3.8 / 8.0 (0.48) | 4.2 / 16.2 (0.26) | 3.4 / 28.6 (0.12) | 4.5 / 94.2 (0.05) | 5.9 / 879 | 16.1 / 9,512 |
| IMPORTSQL | 5.8 / 5.6 (1.03) | 5.5 / 5.9 (0.93) | 5.4 / 6.2 (0.87) | 5.8 / 8.8 (0.65) | 5.8 / 8.4 (0.68) | 6.0 / 15.0 (0.40) | 11.9 / 78.8 (0.15) | 36.9 / 725 (0.05) |
| COPY TO AS X64 | 9.0 / 8.6 (1.05) | 10.4 / 10.0 (1.05) | 9.1 / 10.0 (0.91) | 10.6 / 15.1 (0.70) | 11.7 / 13.3 (0.88) | 12.2 / 17.8 (0.68) | 37.2 / 73.7 (0.50) | 263 / 689 (0.38) |
| SORT TO | 8.4 / 6.7 (1.26) | 7.4 / 7.2 (1.03) | 7.0 / 7.0 (1.00) | 7.9 / 8.9 (0.88) | 10.1 / 10.7 (0.94) | 11.9 / 17.2 (0.69) | 36.5 / 77.6 (0.47) | 267 / 698 (0.38) |
| SQLSEL INSERT, key | 34.6 / 30.1 (1.15) | 28.3 / 26.3 (1.08) | 26.7 / 26.7 (1.00) | 31.7 / 34.7 (0.91) | 29.2 / 39.4 (0.74) | 34.9 / 101 (0.35) | 94.1 / 6,319 | 609 / 660,263 |
| SQLSEL INSERT, no key | 33.5 / 25.6 (1.31) | 26.1 / 24.9 (1.05) | 26.3 / 25.2 (1.04) | 31.7 / 33.2 (0.95) | 27.8 / 31.0 (0.89) | 33.1 / 38.5 (0.86) | 85.5 / 103 (0.83) | 604 / 781 (0.77) |
| EXPORT CSV | 0.74 / 0.56 (1.33) | 0.56 / 0.56 (1.01) | 0.62 / 0.52 (1.18) | 0.58 / 0.85 (0.68) | 0.71 / 0.87 (0.82) | 1.39 / 1.78 (0.79) | 7.5 / 7.3 (1.03) | 71.5 / 70.3 (1.02) |

**Reading the 1-row column.** Every writer shows a ratio above 1.0 at one
row, which looks like the crossover Derald predicted. It is not the buffer:
APPEND buffers only from 2 rows and EXPORT reads one record either way, so at
one row both modes run THE SAME CODE, and they still show 1.46 and 1.33. At
odd sizes the per-row mode ran first and the buffered mode second; the 1-row
spread is the second run in the process paying more (the individual runs
range from 4.9 to 10.7 ms for the same APPEND). At 2 rows, where the buffered
mode ran first, the ratios fall to 0.81-1.08. A slower result is a lesson
(house rule): here the lesson is that a ratio at a few milliseconds needs its
noise measured before it is read as a cost.

Linux (cloud container, g++ Release, same harness) gives the same shape with
everything about ten times cheaper: 1 to 10 rows tie within about 0.1 ms,
and buffering wins clearly from 5 to 30 rows on. Its summary table is
produced by the harness (`bulk_crossover.md`) and kept with the run.

Raw data: Grimwood `%TEMP%\bulkxo-20261215-082829\out\bulk_crossover.csv`
(896 rows; kept, per the owner's rule on test data). An earlier complete run,
`bulkxo-20261215-064356`, used an engine from before PR 242 and is kept for
comparison (SQLSEL INSERT 10,000 rows, bulk on: 2.51 s there, 0.61 s here).

## F. Where to look

- Layer: include/cli/bulk_rows.hpp, include/cli/bulk_source.hpp, include/xbase/bulk_append_scope.hpp
- COMMIT: src/cli/table_commit_core.cpp (key counter, lock skips), include/cli/append_fence.hpp
- Buffer cap: src/cli/table_state.cpp `TableBuffer::add_change`
- Sweep: tools/bench/bulk_crossover.py
- Index-engine side of D3: docs/maintenance/BPTREE_REUSE_IDX_MINIDB_SCOPING_V1.md
- PRs: 226-231, 233, 235-238, 242
