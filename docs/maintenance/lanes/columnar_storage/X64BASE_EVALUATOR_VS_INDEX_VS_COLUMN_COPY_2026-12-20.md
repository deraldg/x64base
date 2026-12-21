# Expression evaluator vs Rushmore-style index seek vs column copy (measured)

As of 2026-12-20 PT. Measured on the Linux cloud with the C3c build (claude/columnar-c3c 118971b47, which has the same engine as development at that time). Thread "Scope a columnar storage option". Rushmore is the technique of the Fox Software development team led by Dr. David Fulton (FoxPro 2.0), later Microsoft's; this tree calls its own engine Rangefinder (index-assisted selection).

Table: CT1M, 1,005,000 rows, fields A (= RECNO()-1, in table order), B C(10), G C(5), C N (two decimals, not in order), D date (not in order; the last 5,000 rows have blank D). Tags A, C, D (LMDB-backed CDX, built by INDEX ON, natural order). Column copy built by BUILDCOL (123 blocks of 8,192 rows). Each figure is the best of 3 runs, one `dottalkpp --script` per run, start-up included (start-up is about 0 s on Linux). Harness: a throwaway Python script (one dottalkpp run per figure); the commands are the ones in the table.

## Results (seconds)

SQLSEL statements are `SELECT COUNT(*), SUM(C) FROM CT1M WHERE <cond>`.

| Condition | COUNT FOR (evaluator) | SUM C FOR (AGGS loop) | SQLSEL rows (COLUMNAR OFF, no tags) | SQLSEL with tags (COLUMNAR OFF) | SQLSEL column copy (no tags) |
|---|---|---|---|---|---|
| A >= 500000 AND A < 500100 (100 rows, in order) | 0.08 | 2.07 | 0.53 | 0.01 (CDX seek tag A, 101 candidates) | 0.01 (122 of 123 blocks skipped) |
| C = 9 (100 rows, not in order) | 0.06 | 2.35 | 0.40 | 0.01 (CDX seek tag C, 100 candidates) | 0.04 (13 skipped, 110 decided row by row from the copy) |
| C > 50 (519,700 rows) | 0.07 | 2.46 | 0.72 | 0.67 (seek declined by the cost rule) | 0.05 (123 decided row by row from the copy) |
| D in Feb 1992, ISO text literals (11,341 rows) | 0.12 | 2.82 | 1.00 | 1.03 (not seeked) | 1.08 (falls back: blank D in block 123) |

All answers agreed between the methods.

## Reading

- The evaluator (C0 bound predicate) makes a full scan cheap and flat (~0.07 s per 1M rows), whatever the selectivity.
- The index seek wins outright when the condition is narrow and seekable on a tagged field; it correctly declines a broad one. Its cost is tag upkeep on every write. Today only SQLSEL uses it.
- The column copy wins on fields in table order (zone skipping) and on aggregates over broad conditions (compact column values instead of rows). Its cost is building it and keeping it current (delta + MERGECOL).
- They combine: index set or zone skipping picks candidates, the evaluator decides each candidate row.

## Gaps found

1. SUM/AVG/etc. FOR (AGGS own loop) is ~30x COUNT FOR for the same condition (2.1-2.8 s vs 0.07 s): not on scan_selector / the bound evaluator (Rushmore plan S3).
2. SQLSEL row path is 5-10x the FOR path for the same scan (0.4-1.0 s vs 0.07 s).
3. `SELECT COUNT(*) ... WHERE` alone does not use the column copy aggregate (0.36 s; the single-table COUNT(*) path runs first), while `COUNT(*), SUM(C)` does (0.04 s). Fixed in the columnar demo round (DQ-0205): 0.36 -> about 0.04 s.
4. A D range written as ISO text is neither seeked nor zone-skipped when the table has blank dates.

Not measured here: deleted rows, SET DELETED OFF, OR/NOT conditions, or writes between the queries.
