# Columnar C2: reading the column copy (V1)

Status: C2a done (DQ-0138). C2b plan approved 2026-12-19 PT (rulings
C2b-a..C2b-e); C2b-1 (SQLSEL WHERE block skipping) in review (DQ-0141).
C2b-2 (plain aggregates from column values) follows its Grimwood check.
Date: 2026-12-19 PT. Lane: columnar_storage (AIF-209).
Before: X64BASE_COLUMNAR_C1_PLAN_V1.md (the copy and its freshness check) and
X64BASE_COLUMNAR_STORAGE_WHITE_PAPER_V1.md (option C, rulings CS-a..CS-j).

## Decisions already made

- CS-a..CS-j approved 2026-12-18 PT. The row table is the truth (CS-c); a
  copy is read only while it is FRESH (C1 freshness check); anything else
  falls back to the row walk with the same answer.
- Owner "yes" to C2 with a plan, 2026-12-19 PT. C2a needs no engine-core
  change (src/xbase and include/xbase*.hpp untouched).

## Prior art used

- C0a block walk: cli::bulk::RowSource (include/cli/bulk_source.hpp), the
  whole-table physical-order FOR path in src/cli/scan_selector.cpp.
- C0b bound predicate: dottalk::expr::BoundPredicate (bound N/F/D/C leaves
  under AND/OR/NOT; Defer for anything else).
- C1b zones: each column block of the .xcol already carried min/max.
- Outside: zone maps / min-max indexes (Netezza zone maps, Oracle Exadata
  storage indexes, Parquet row-group statistics, DuckDB row-group zonemaps).

## C2a: FOR scans skip blocks (DQ-0138)

- .xcol format version 2: the block index stores the count of blank or
  unparsable values per column block (v1 stored a have-zone flag); a D value
  that is not 8 digits counts as blank. BUILDCOL VERIFY now also checks each
  block's NULL and blank counts and min/max. A v1 copy reads "unusable
  (unknown .xcol version 1)"; BUILDCOL rebuilds it.
- cli::xcol::load_zone_map reads only the directory and the block index of a
  FRESH copy. A block's range for a field is usable only with no NULL and no
  blank value; N/F ranges are the exact doubles the FOR evaluator reads, D
  ranges are YYYYMMDD numbers.
- dottalk::expr::zone_verdict answers the bound predicate over a block's
  [min, max]: EQ, NE, LT, LE, GT, GE leaves; AND/OR read left first exactly as
  the row test does (so a term the zones cannot answer on the LEFT of AND
  stops the block from being skipped); text leaves and other terms Defer. A
  block is skipped only when the answer is False for every row.
- The block walk in collect_selected_recnos decides each block once at its
  first record and jumps over a False block with RowSource::skip_to. Index
  order, scopes other than ALL, SET FILTER and function terms keep the
  row-at-a-time walk, unchanged.
- Switches: BUILDCOL SKIP ON|OFF (environment DOTTALK_XCOL_SKIP=0 = off) and
  BUILDCOL TRACE ON|OFF (DOTTALK_XCOL_TRACE=1 = on), which prints one
  "XCOL: skipped k of n blocks" or "XCOL: no skipping (<why>)" line per scan.
- Proof (cloud Linux, 2026-12-19 PT): spec XCOL_SKIP (registry 197, 8
  blocks); a differential of 7,200 generated predicates over a 60,000-row
  table (sorted, shuffled, clustered-with-blank, date-with-blank and NULL
  columns, opaque terms) gave 0 differences with skipping on and off; all
  155 older specs gave the same verdicts as the base. 1M rows, per scan:
  A < 10000 on a sorted field 0.059 -> 0.014 s (121 of 123 blocks skipped);
  a shuffled field skips nothing and costs the same as before.
- Found: COUNT FOR C < 50 counted a NULL C as less than 50 (every condition
  path read a stored NULL as its blank). Fixed under ruling R5 in DQ-0139
  (owner "fix" 2026-12-19 PT); XCOL_SKIP K4 now reads 49.

## C2b plan and rulings (2026-12-19 PT)

The plan is a Claude Doc, "Columnar C2b plan: SQLSEL reads the column copy"
(https://claude.ai/artifact/XF3u9r7aht6bLqvpuVY2xL). Owner chose "Accept
all, start C2b-1" on 2026-12-19 PT:

- C2b-a scope: C2b-1 WHERE block skipping, then C2b-2 plain COUNT, SUM, AVG,
  MIN and MAX of N, F and D columns answered from the copy's values (no
  GROUP BY, WHERE absent or fully bound). GROUP BY, expressions inside
  aggregates and join build sides go to a later C2c with its own plan.
- C2b-b switch: SET COLUMNAR AUTO | ON | OFF (the CS-g name). AUTO (default)
  uses a fresh copy silently; ON also says when no copy could be used; OFF
  reads rows. DOTTALK_COLUMNAR=0 starts a process OFF. BUILDCOL SKIP is the
  C2a synonym.
- C2b-c output: default output unchanged; the "XCOL: ..." line prints only
  under BUILDCOL TRACE ON, or under SET COLUMNAR ON when no copy was used.
- C2b-d answers: identical, not close; anything not proven goes to rows.
- C2b-e ODBC: CLI first. The driver build (SQLSEL_CORE_ONLY) leaves the
  column path out until its own step and a driver release decision.

Measured before C2b (cloud Linux, 1M rows, fresh copy): SQLSEL COUNT(*)
WHERE A < 1000 0.44 s (COUNT FOR with the copy 0.04 s); WHERE C > 50 0.52 s;
SUM(C) 0.57 s; MIN/MAX of three columns 2.22 s; GROUP BY 1.10 s. Profile: the
generic evaluator (dynamic_cast chains, type-name compares, date checks) was
about 40% of the WHERE scan, the TupleRow refill about 10%.

## C2b-1: SQLSEL WHERE skips blocks (DQ-0141)

- Where: the single-table file scan in src/cli/sqlsel_statement.cpp -- the
  serial raw walk (RawBlockCursor) and each SET PARALLEL worker's record
  range -- and the source scan of SQLSEL UPDATE and DELETE
  (materialize_join_source with the B1 row filter) when the transaction has
  nothing staged. Not taken under an index seek or index ride, a subquery
  predicate, a table with staged rows (that branch reads through the
  overlay), a non-raw walk, or SET COLUMNAR OFF.
- How: xcol_skip_ranges binds SQLSEL's compiled WHERE with
  dottalk::expr::bind_expr_for_zones (the FOR binder, so compare_exprs rules;
  alias.field binds when the qualifier is the table or its alias; BETWEEN is
  the AND of its two comparisons and IN over constants the OR of '=' leaves,
  for zones only), asks zone_verdict per block and turns the False blocks
  into record ranges (cli::xcol::false_ranges). The walks jump over them;
  every other row is read and decided by the four-state SQL predicate as
  before.
- Why the answer cannot change: a block is skipped only when its min/max
  make the WHERE false for EVERY row, and a block with a NULL or blank value
  in a field is never decided on that field. SQL AND/OR read left first, as
  zone_verdict does, so a False block never hides a row whose evaluation
  would have raised an error.
- Proof (cloud Linux, 2026-12-19 PT): spec XCOL_SQLSEL_SKIP (registry 200,
  11 blocks); a differential of 2,300 generated SQLSEL statements (COUNT,
  SUM/MIN/MAX/AVG, ORDER BY ... LIMIT, BETWEEN/IN/NOT, alias.field, dates,
  NULL and blank blocks, deleted rows, SET PARALLEL 3) over a 60,000-row
  table, each run with SET COLUMNAR AUTO and OFF: 0 differences.
- Not done here (C2b-2): reading column VALUES for aggregates.

## Next

- C2b-2: plain aggregates from column values (rulings C2b-a, C2b-d).
- C3: delta + MERGECOL (CS-h write hook needs its own scope check).
