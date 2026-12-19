# Columnar C2: reading the column copy (V1)

Status: C2a in review (DQ-0138). C2b (SQLSEL reads columns) not started; it
gets its own plan once C2a's Windows numbers are in.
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
- Found: COUNT FOR C < 50 counts a NULL C as less than 50 (with skipping off
  and with DOTTALK_BOUND_EVAL=0 too). XCOL_SKIP pins today's answer; a NULL
  block is never skipped, so skipping cannot change it. The NULL comparison
  rule is for the NULL lane.

## Next

- C2b: SQLSEL reads the needed columns from a fresh copy (own plan first).
- C3: delta + MERGECOL (CS-h write hook needs its own scope check).
