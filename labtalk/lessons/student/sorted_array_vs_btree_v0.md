# Sorted Array vs B+Tree: Measuring an Index v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.sorted_array_vs_btree

## Purpose

Teach why an index structure is chosen by its workload and not by its name,
with numbers the student measures:

- a sorted array searched by binary search (DotTalk++ CNX, `SET INDEXENGINE
  TO SORTED`, the default)
- a B+tree (`SET INDEXENGINE TO BPTREE`)
- a full table scan spread over several worker threads (`SET PARALLEL <n>`)

The engine makes the comparison fair on purpose. Both index engines sort with
the same comparison rule and write the same CNX file. Only the structure that
keeps the order current while you edit is different.

## Campus Path

```text
concept.index.sorted_array / concept.index.btree / concept.query.parallel_scan
-> app.dottalkpp.runtime
-> dataset.synthetic.indexbench (generated, seed 20261213)
-> DO mem / INDEXBENCH / USE / SQLSEL
-> proof.regression.indexbench
-> lesson.student.sorted_array_vs_btree
```

## Setup

```text
DO mem
INDEXBENCH ROWS 1000,10000,100000 OPS 1000 WORKERS 1,2,4,8
```

`DO mem` puts the scratch table in RAM, the way a minidb holds a database. Run it
without `DO mem` once as well. The STORAGE column tells the two runs apart. Add
`1000000` to ROWS when you have a few minutes to spare. The sorted array's
edits at a million rows are slow, and that slowness is part of the lesson.

Each run appends rows to the x64 table IDXBENCH at `<DBF_X64>/edu/IDXBENCH.dbf`.

## Student Path

1. Run the setup. Read the printed table, and note the `*` rows: those are the
   rows where an engine lost.
2. Open the log and compare per-operation cost by engine and size:

   ```text
   USE dbf/x64/edu/IDXBENCH
   SQLSEL SELECT ENGINE, ROWS, OP, US_PER_OP FROM IDXBENCH WHERE OP = 'UPDATE' ORDER BY ROWS
   ```

3. Do the same for `SEEK`, then `BUILD`, then `MIXED`.
4. Compare the `SCAN` rows across `WORKERS`. Then put one beside the `RANGE` row
   of the same size.
5. Read the NOTE column on every losing row. Say whether you agree with it.

## Expected Observations

- **UPDATE, INSERT and DELETE.** The sorted array's cost grows with the table,
  because every edit copies the whole array (O(n)). The B+tree's cost stays
  almost flat (O(log n)). Measured on the cloud Linux build, 2026-12-13, in RAM:
  at 100,000 rows an UPDATE cost about 2,700 us sorted against about 4 us for the
  tree.
- **SEEK and RANGE.** The sorted array is as fast or faster. In this first cut
  both engines search the same flat array, and the tree's first SEEK after a
  change also pays to refresh that array.
- **BUILD.** The tree costs more, because it inserts every row one at a time
  after the sort. A bulk load (planned as BPTBULK) is the known fix.
- **MIXED (90% reads, 10% writes).** Which engine wins depends on the size. At
  small sizes the refresh after each write can cost the tree more than the copy
  costs the array.
- **SCAN.** More workers help a full scan until they stop helping. An index
  RANGE answers in microseconds where the scan takes milliseconds.

The numbers on your machine will differ, and the HWTHREADS and PLATFORM columns
record why. Only the shapes of the curves are the lesson.

## Questions

1. Where does the crossover sit, the smallest table where the tree wins
   UPDATE? Why there?
2. Why can the B+tree lose a SEEK it should win? What would you change?
3. Why does adding workers stop helping SCAN?
4. A minidb is read far more often than it is written. Which engine would you
   pick, and what measurement would change your mind?

## Safety

INDEXBENCH writes only its own scratch table (IXBENCH, erased at the end) and
its log. It restores SET INDEXENGINE and SET PARALLEL afterwards.

## Proof Links

- Regression `INDEXBENCH` (`dottalkpp/data/scripts/indexbench_regression.dts`,
  IndexBenchV1): the run completes and its rows land. Timings are not graded.
- Regression `CNXENGINE`: both engines give the same order, edit for edit.
- Design: `docs/maintenance/BPTREE_REUSE_IDX_MINIDB_SCOPING_V1.md`, sections 4.5,
  8 and 9.

## Next Gate

Run the full matrix (1k to 1M rows, workers 1 to 22) on Grimwood and on the
Surface. Add a reviewed worksheet with the measured curves, and answers to the
questions written by someone other than the author.
