# Answers from the column copy, in batches, explained (V1)

A teaching document for x64base's column copy: how SQLSEL answers an aggregate, and since
2026-12-22 a GROUP BY, from typed column values instead of rows of text. It is written for a
reader who knows SQL and xBase but has not read the code. The companion documents are
[X64BASE_COLUMNAR_STORAGE_WHITE_PAPER_V1.md](X64BASE_COLUMNAR_STORAGE_WHITE_PAPER_V1.md) (why a
column copy at all) and, for selection through indexes,
[INDEX_ASSISTED_SELECTION_EXPLAINED_V1.md](../rushmore_style_selection/INDEX_ASSISTED_SELECTION_EXPLAINED_V1.md).

Date: 2026-12-22 (Pacific). Lane: AIF-209 columnar storage, step 2 (CG-1 = DQ-0245, PR 649;
CG-2 = DQ-0246, PR 651; this document = CG-3). Plan: Claude Doc "Columnar GROUP BY in batches:
plan", rulings CG-a..CG-f approved by the owner 2026-12-21.

## Credit

Column-at-a-time ("vectorized") execution comes from MonetDB/X100 (Peter Boncz, Marcin
Zukowski, Niels Nes, CWI, "MonetDB/X100: Hyper-Pipelining Query Execution", CIDR 2005,
https://ir.cwi.nl/pub/16497/). DuckDB (MIT license) made the selection vector and the
2,048-value vector familiar (https://duckdb.org/docs/2.0/internals/vector.html) and is our TPC-H
oracle. Velox (Meta) and Apache Arrow (Apache 2.0) carry typed column batches with a null bitmap.
x64base borrows the ideas, credited here; no code from any of them is used. TPC-H is a TPC
benchmark; our tables are TPC-H-derived and the timings are not TPC results.

## 1. The problem in one paragraph

TPC-H Q01 sums eight things over the 5.9 million lineitem rows its WHERE keeps, in four groups.
The row path reads every kept row, builds it as a row of text (one string per field), keeps all
of them in memory until grouping ends, then for every aggregate turns the text back into a number.
On Linux at full size (SF1) that was 32 s and 5.1 GB of memory. Almost none of it is arithmetic:
building text rows and parsing them again is the cost. The column copy already holds each field
as typed values in blocks, so the same answer can be computed straight from the numbers: 3.2 s
and 19 MB.

## 2. The words used below

| Word | Meaning here |
|---|---|
| Column copy | `<table>.xcol`, written by `BUILDCOL`: every field stored column by column in blocks of 8,192 rows |
| Typed cell | N and F as an 8-byte double, D as 8 digits YYYYMMDD, C as its fixed-width text |
| Status byte | One per cell: 0 a value, 1 NULL, 2 blank or not a plain number |
| Zone map | Per block and field, the smallest and largest value; it can decide a WHERE for a whole block |
| Delta | `<table>.xcold`: which blocks changed since the copy was built; those are read from the table |
| Batch | One block's typed cells for the fields a statement needs (`TypedBatch`, `include/cli/expr/typed_batch.hpp`) |
| Selection | The list of row numbers in a batch that the WHERE keeps (`select_batch`) |
| Row path | Today's SQLSEL: read rows as text, then aggregate. It is the oracle the copy must match |

## 3. What happens, block by block

```mermaid
flowchart TD
    A["SQLSEL statement, one table, fresh column copy"] --> B{"Zone map: WHERE false for the whole block?"}
    B -- "yes" --> S["Skip the block"]
    B -- "no" --> C["Read the block's typed cells: a batch"]
    C --> D["select_batch: rows the WHERE keeps, deleted rows left out"]
    D --> E["Per kept row: group key from the typed cells"]
    E --> F["Per group: COUNT(*), counts, sums, first MIN / MAX record"]
    F --> G["BatchNumeric: + - * / arguments a column at a time, rounded as the rows round"]
    G --> H{"Last block?"}
    S --> H
    H -- "no" --> B
    H -- "yes" --> I["Each group's key read back from its first record"]
    I --> J["Today's code: AVG scale, HAVING, ORDER BY, LIMIT, printing"]
    D -. "a row it cannot decide" .-> R["Whole statement to the row path"]
    E -. "a key it cannot compare as the rows do" .-> R
```

Solid arrows run once per block; dashed arrows are the ways back to the row path. A statement
goes back whole, before anything prints, so an answer is never half from each path.

## 4. A worked block

Take a small table `LI` with five fields and a column copy, and the statement:

```text
SQLSEL RF, COUNT(*), SUM(QTY), SUM(PRICE * (1 - DISC))
       FROM LI WHERE SHIPD <= DATE '1998-09-02' GROUP BY RF
```

Say one block holds these six rows (row 4 is deleted):

| Row | Deleted | RF (C 1) | QTY (N 5,0) | PRICE (N 9,2) | DISC (N 4,2) | SHIPD (D) |
|---|---|---|---|---|---|---|
| 1 | | A | 17 | 100.00 | 0.05 | 19960313 |
| 2 | | N | 36 | 200.00 | 0.10 | 19980920 |
| 3 | | a | 8 | 50.00 | 0.00 | 19940202 |
| 4 | yes | R | 28 | 300.00 | 0.06 | 19930101 |
| 5 | | R | 24 | 80.00 | 0.04 | 19950601 |
| 6 | | A | 32 | 10.00 | 0.10 | 19980101 |

**Zone map.** SHIPD runs from 19930101 to 19980920 in this block. The WHERE (`<= 19980902`) is
true for some rows and false for others, so the block is neither skipped nor taken whole: it is
decided row by row.

**Batch.** The engine reads only the columns the statement names: RF, QTY, PRICE, DISC, SHIPD.
Each comes as an array of typed cells plus status bytes. Nothing is turned into text.

**Selection.** `select_batch` tests SHIPD per row with the same True / False / Defer rules the row
evaluator uses: row 1 true, row 2 false (19980920 is later), row 3 true, row 4 left out as
deleted, rows 5 and 6 true. Selection = {1, 3, 5, 6}. If a SHIPD cell were NULL or blank the
answer would be Defer, and the whole statement would go to the row path.

**Group keys.** RF is C text: trimmed, then upper-cased because SET CASE is OFF (the row path's
`sql_text_key`). Rows 1, 3 and 6 all give `A`; row 5 gives `R`. Groups are numbered in the order
their first row appears: group 0 is `A` (first seen at row 1), group 1 is `R` (row 5). That is the
order the row path files them in, so the output order without ORDER BY is the same too.

**Accumulate.** Per group: COUNT(*) and SUM(QTY) from the doubles.

| Group | Rows | COUNT(*) | SUM(QTY) |
|---|---|---|---|
| A | 1, 3, 6 | 3 | 17 + 8 + 32 = 57 |
| R | 5 | 1 | 24 |

**Expression.** `BatchNumeric` computes `PRICE * (1 - DISC)` for the selected rows a column at a
time: first `1 - DISC` for rows 1, 3, 5, 6, then the product. The row path stores each such value
as text with six decimals and reads it back before summing, so the copy rounds each value the same
way (ruling CG-c; `round_like_to_string` in `include/cli/expr/text_round.hpp` gives exactly
`stod(to_string(v))`, checked on 13 million values). Row 1 gives 95.000000, row 3 50.000000, row 6
9.000000, row 5 76.800000. Group A's sum is 154.000000 and group R's 76.800000, added in record
order as the row path adds them.

Since DQ-0235 step 3 (2026-12-22 PT) an expression of N fields and numbers without a division is
not rounded at all: the block is worked out in whole numbers (row 1: 100.00 * 0.95 as 10000 * 95)
and the total is exact, as the row path's is. The six-decimal rule above stays for F fields and
divisions.

**Hand over.** After the last block, each group's key cells are read from its first record exactly
as the row path reads a field (the field text, trailing blanks removed). So group A prints `A`, the
text of row 1, not `a` from row 3, as on the rows. The groups and their numbers then go into the
same code the row path uses for AVG scale, HAVING, ORDER BY, LIMIT and printing:

```text
RF | COUNT(*) | SUM(QTY) | SUM(PRICE * (1 - DISC))
A | 3 | 57 | 154.000000
R | 1 | 24 | 76.800000
```

This example was run as written (Linux, 2026-12-22): the trace said `XCOL: SQLSEL aggregate
read from the column copy (0 of 1 blocks skipped, 1 decided row by row, 2 group(s))`, and
`SET COLUMNAR OFF` printed the same two rows.

The date may be written `DATE '1998-09-02'` or `CTOD('1998-09-02')`, also moved by days or by an
INTERVAL of days, months or years. The binder works a constant date out once, before the first
block (DQ-0248, 2026-12-21; before that a CTOD date sent the statement to the rows).

## 5. When the copy says no

Exact answers come first (ruling CG-b): when the copy cannot be sure it would give the row path's
answer, the whole statement goes to the row path, and `BUILDCOL TRACE ON` says why. The main
reasons:

| Trace reason | Why the rows must answer |
|---|---|
| `no WHERE term the copy can decide` | No WHERE term is a field compared with a constant (a `CTOD('...')` of text that is no date counts as none) |
| `WHERE is undecided for record N` | A WHERE cell the batch cannot decide (NULL, blank, `1e5`) or a term the zone rules never judge |
| `a NULL in an aggregate argument (record N)` | The row path's arithmetic treats NULL its own way |
| `an item the copy does not answer (...)` | A function call (`ROUND`), a C field in arithmetic, DISTINCT |
| `a GROUP BY key the copy does not answer (...)` | An expression or a select alias as key, or a key of another type than N, F, D, C |
| `a GROUP BY value the copy does not hold (...)` | A blank or not-a-number key cell |
| `a GROUP BY text the copy does not compare as the rows do (...)` | A text key that looks like a number: the rows call `0012` and `12` equal |
| `more than 10000 groups` | Ruling CG-e: past 10,000 groups the rows answer |

Also back to the rows, as before: joins, subqueries, staged rows in an SQL transaction, a stale
copy, SET PARALLEL, SET COLUMNAR OFF. Switches for measuring: `DOTTALK_XCOL_GROUP=0` (no GROUP BY
from the copy), `DOTTALK_XCOL_UNDECIDED=0`, `DOTTALK_XCOL_DELTA_READ=0`.

## 6. How the answers are proven the same

- A differential runs thousands of random statements twice, `SET COLUMNAR AUTO` and `OFF`, over
  tables with NULLs, blanks, mixed-case and number-looking text, deleted rows and writes after
  BUILDCOL, and compares every transcript line. CG-1: 8,000 statements, 0 differences. CG-2:
  10,400 GROUP BY statements, 0 differences, under SET CASE ON and an active index order in some.
- Spec XCOL_SQLSEL_AGG (blocks G1..G15) pins the trace lines and answers for both paths.
- Every registered spec gives the same verdict before and after.
- On Windows, the merge checks (Check-CG1EVAL, Check-CG2GROUP) run Q06 and Q01 on the SF1 bundle
  with the copy and without it, and compare the results.

## 7. Numbers (Linux cloud, 4 cores, SF1 lineitem 6,001,215 rows, warm cache)

| Statement | From the copy | Row path |
|---|---|---|
| Q01 (GROUP BY 2 keys, 8 aggregates) | 3.2 s, 19 MB | 32.1 s, 5.1 GB |
| Q06 (one expression SUM) | 0.75 s | 13.8 s |
| Two expression sums, no GROUP BY | 0.55 s | 16.5 s |

Q01 is still decided row by row in every block: lineitem is not sorted by ship date, so the zone
map never decides the WHERE for a whole block. A table clustered on the date (SORT then BUILDCOL)
would skip blocks as well.

## 8. What is next

- Rangefinder step 4e: the same batch evaluator fed from the row file's blocks, so FOR commands
  gain it without a column copy (its own lane order and review).
- Step 3 of the columnar lane: joins from column batches (hash the smaller side's key column,
  probe with the larger side's batches). It needs its own plan, measured first.
