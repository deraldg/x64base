# TPC-derived comparison series on the freeze tag (2026-12-15 PT)

STATUS: FINAL reference baseline (2026-12-15 PT). The comparison freeze is lifted. Going forward (Derald): iterate at small scale factors (SF0.01 etc.) for speed; rerun larger scale factors at milestones, to show a difference or to check for regression, comparing against this file.

TPC-derived workloads, not TPC results. Machine: Grimwood (Core Ultra 9 185H, 22 logical CPUs, 63.5 GB RAM).
Engine: tag comparison-baseline-2026-12-15 (e3cb13a65), exact Release build in worktree D:\code\ccode_cmp_baseline
(dottalkpp only, 282 s), exe SHA256 C3A40C85AAF75C72004066CA90F2678FA00C6D6187EDDC4F83228FE2390F54E4, VERSION "beta 1.e, e3cb13a6".
x64base ran single-core (SET PARALLEL OFF). DuckDB CLI 2.0.1 ran with all 22 threads and with 1 thread. ODBC 0.3.7 (built from the tag).
Every run: 0 FAIL, 0 timeouts, 0 crashes. Results root on Grimwood: D:\code\ccode\tmp\comparison_2026-12-15\

## Headline table

| Benchmark | x64base | DuckDB (22 thr / 1 thr) | Access | SQLite | Correctness |
|---|---|---|---|---|---|
| TPC-H SF1, 23 queries, one process each | 692 s (12-14: 839 s) | 1.73 s | 924 s on its 20 (12-14, not rerun) | - | 23/23 PASS |
| TPC-H SF0.01, in-session | 5.15 s | 0.27 / 0.34 s | 489 s (as written/ported); tuned Q18 0.14, Q19 0.03 | - | 23/0/0; Access 22/22 |
| TPC-DS SF0.01, 99 queries, in-session | 60.4 s | 1.43 / 1.27 s | - | - | 100/0/0 (27 empty both sides) |
| TPC-C W=1, new orders/min | 79.7 (engine pipe); 42.6 (ODBC 0.3.7) | - | - | 4,043 | replay PASS, C1-C12 PASS |
| TPC-C mini, new orders/min | 77.1 pipe; 114.5 ODBC | - | - | 4,272 | replay PASS |
| TPC-E 1,000 cust x 10 days, RO txn/min | 218.2 (12-12: 198.9) | 5,286 | - | - | 337/0/0, load check 82/82 |

## TPC-H SF1 detail
Fresh table build with the tag exe: 229.8 s (IMPORTSQL 199.2 s, lineitem 157.3; BUILDLMDB 27.3 s; CDX 0.04 s). 12-14 build was ~840 s.
Access was faster than x64base on 17 of the 20 queries both answered; x64base won Q07, Q09, Q16 and answered Q05 and Q18,
which Access (ported) did not finish within 1 h. Same 20 queries: x64base 555 s vs Access 924 s (Access Q16 alone 721 s).

Controlled A/B on today's tables (12-14 exe SHA B4750BCD... vs tag exe, twice):
total tag 692.0 / 666.8 s, 12-14 exe 804.5 s. The one real change is Q12: 162.6 s / 21 GB -> ~21 s / 188 MB (join streaming, readiness round 3).
Without Q12 the 12-14 exe is ~2.6% faster (641.9 vs 659.3 s), inside the measured run-to-run noise (25 s on the total, up to 5.6 s on Q21).
Tag peak memory is 2-6% higher on many queries. Q19 (-3.4 s) and Q14 (-2.6 s) lean to the old exe; one sample each, worth a look later.

Slowest today: Q20 115 s, Q05 97 s, Q21 68 s, Q01 44 s, Q04 36 s.

## Teaching points (why slower, can it be fixed)
- One core vs 22: x64base joins, aggregates and sorts run single-core; DuckDB is columnar + vectorized + multi-core. Fixable in part: multi-core joins/aggregates (proposal only).
- Values as text: SQLSEL aggregates hold values as strings and parse/format each argument (~30% of Q01). Fix: typed numeric cells.
- Join order follows the FROM text (Q05). Fix: cost-based join order by filtered size.
- Q20/Q21 correlated subqueries re-read lineitem. Fix: shared reads / decorrelation into grouped hash.
- TPC-C: writes cost ~400-800 ms per txn vs SQLite's few ms (per-row flushes, table-level locks; Windows write cost 4-5x Linux). ODBC W=1 (42.6) is slower than the pipe (79.7) but on the mini data it is faster (114.5 vs 77.1); cause not measured yet, worth a look.
- TPC-E: Market-Watch 730 ms and Trade-Lookup 555 ms are 2-table joins through execute_join (no key-read path) and no T (datetime) seeks. FK load checks (trade_history 24.9 s) read both tables in full.
- Access beats x64base on most TPC-H queries because ACE uses its indexes and typed native rows; it loses badly where its planner picks nested loops (Q16, Q05, ported Q18).

## Files (Grimwood)
h_sf1\per_query\per_query_report.txt, h_sf1\ab_comparison.txt, h_sf001\oracle_stdout.txt, access_sf001\work\sf0_01\access_report.txt,
ds_sf001\oracle_stdout.txt, c_w1\run_tpcc_stdout.txt, e_c1000_d10\oracle_stdout.txt; engine\ and engine_1214\ with SHA256SUMS.
Kept (nothing deleted): worktree D:\code\ccode_cmp_baseline, dottalkpp\cmp_tag_engine, tmp\comparison_2026-12-15 (4.1 GB).
Overwritten in-tree by the bundles as usual (pre-run copies kept): tpch/tpcds sf0_01\proofs, D:\tpc\tpce_data\c1000_d10\proofs; tpcc w1/w1_mini regenerated (backup c_w1\backup_before_run).

## Cores (measured 2026-12-15 PT, CPU seconds / wall seconds via GetProcessTimes; DuckDB per-statement user+sys)

| Engine | Workload | Wall s | CPU s | Cores used |
|---|---|---|---|---|
| Access/ACE (pyodbc) | SF1 Q01 ported | 20.57 | 21.02 | 1.02 |
| Access/ACE | SF1 Q07 ported | 75.18 | 75.80 | 1.01 |
| Access/ACE | SF1 Q09 ported | 72.15 | 72.33 | 1.00 |
| x64base tag exe | SF1 Q01 | 40.39 | 39.66 | 0.98 |
| x64base tag exe | SF1 Q07 | 19.86 | 19.17 | 0.97 |
| DuckDB threads=22 | SF1, 22 queries x 10 passes | 9.63 | 45.91 | 4.77 |
| DuckDB threads=1 | SF1, 22 queries x 10 passes | 21.10 | 21.00 | 1.00 |
| DuckDB default | TPC-E, 100 txns (255 stmts) | 0.96 | 2.06 | 2.14 |
| DuckDB threads=1 | TPC-E, same | 0.91 | 0.91 | 0.99 |

Access: ~30 threads in process, exactly 1 busy; ACE Threads registry value absent (built-in default). x64base: 1 busy thread.
DuckDB SF1 one pass: 1.05 s at 22 threads, 2.30 s at 1 thread (vs x64base 692 s, ~300x). TPC-E DuckDB at 1 thread 6,565 RO txn/min (default 6,237) vs x64base 218: the TPC-E gap is not about cores.
Earlier: H SF0.01 DuckDB 0.27 s (22) / 0.34 s (1); DS SF0.01 1.43 s / 1.27 s.
Files: Grimwood tmp\comparison_2026-12-15\cores\ (cpumeter.py, cpumeter.jsonl; ignore access_sf1_* launcher rows).

## Core-scaling sweep, TPC-H SF1 (tag exe, same tables; 2026-12-15 PT)

| | 1 core / OFF | 2 | 10 | 20 |
|---|---|---|---|---|
| x64base SQLSEL total (cores used) | 629.6 s (0.98) | 910.1 s (1.32) | 679.5 s (2.30) | 688.5 s (2.73) |
| DuckDB total, 22 queries (cores used) | 1,973 ms (1.0) | 1,369 ms (1.7) | 929 ms (4.1) | 944 ms (4.5) |

What uses workers at the tag: only the single-table pass-1 scan (sqlsel_statement.cpp:10143-10315; serial if seek, subquery predicate, memo, or <2000 rows). Joins, aggregates, sorts stay serial, but single-table pieces inside joins (derived tables, IN/EXISTS subqueries) do use it: 11 of 23 queries went parallel (Q01 04 06 15 16 17 18 20 21 22 X1).
Every parallel query was slower at 2 workers (Q06 13.0 -> 29.2 s). At 10/20 only Q06 (-24% at 20, 11.5 cores) and Q15 (-4%) beat serial; the rest stayed 4-29% slower.
Why: private DbArea open per worker + merge cost, and the parallel part is a small share of each query (Amdahl). Fix (post-freeze): partition joins and aggregates, cut worker setup/merge cost.
DuckDB stops improving at ~10 threads at this size; its 1-thread total (~2.0 s) is ~320x x64base's best.
Files: Grimwood tmp\comparison_2026-12-15\scaling\ (scaling_table.txt, x64_par_*, duckdb_threads*).
