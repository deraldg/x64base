# TPC-DS-derived benchmark bundle

The second of the four TPC-derived targets (H, then DS, then C, then E). DuckDB generates the data
with its `tpcds` extension (the TPC-DS dsdgen algorithm; DuckDB is MIT-licensed, DuckDB Foundation),
IMPORTSQL loads it into 24 x64 tables, and DuckDB answers the same 99 queries as the oracle and the
timing baseline.

Results from this bundle are "TPC-DS-derived". They are NOT TPC-DS benchmark results and are not
comparable to published TPC results, which require a TPC-audited run under the TPC EULA. TPC-DS is a
trademark of the Transaction Processing Performance Council. Column types and lengths follow the
TPC-DS DDL as shipped in DuckDB's tpcds extension. Neither the data nor the query texts are copied
into this tree: both come from DuckDB at run time.

Tool pin: DuckDB CLI 2.0.1 (LTS). The first run downloads the `tpcds` extension from extensions.duckdb.org.

## Run (Grimwood)

    pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpcds_derived\scripts\run_tpcds.ps1 -SF 0.01

The script generates the data, builds the 24 tables through datarun, stops if any imported row count
differs from what DuckDB wrote, and runs the oracle. Report: `sf0_01/proofs/oracle_report.txt`.

DuckDB's dsdgen scales customer_demographics with the scale factor (19,208 rows at SF 0.01, not
the 1.9 million of the spec's fixed size), so SF 0.01 is 278,020 rows in all. The two largest
tables are time_dim (86,400) and date_dim (73,049), which do not shrink. Measured on Grimwood
2026-12-10: generate 6 s, build 172 s, oracle 296 s.

## How the oracle grades

The oracle is the TPC-H-derived bundle's (`../tpch_derived/scripts/tpch_bundle.py`), so grading,
options and the cores lines are the same: PASS (same rows as DuckDB), FAIL (wrong rows, or a refusal
from a query expected to run today; the only thing that fails the run) and GAP (refused, with the SQL
features the query needs). Rows are compared as multisets, dates as YYYYMMDD, numbers within a cent.
`--per-query`, `--engine`, `--engine-parallel` and `--duckdb-threads` work as described there.

What SQLSEL runs:

- A hand rewrite (`REWRITES` in `scripts/tpcds_bundle.py`) for each query that needs no SQL SQLSEL
  lacks. It keeps the meaning and changes only the spelling; the rules are listed above `REWRITES`.
- DuckDB's own text, one line, for every other query. SQLSEL refuses it, and the GAP line names what
  the query needs. A wrong answer is still a FAIL.

Timings are never pass/fail. Each one gets the four-question write-up: why is it slower, can it be
fixed, can it be improved, and why do other databases do better.

## Measured so far

Grimwood, 2026-12-10, real dsdgen data at SF 0.01, after the multi-key ORDER BY round: 21 of 99
pass plus the load check, 0 fail, 78 gaps (Q72 held). Nine of those passes return no rows on
either side (Q3, 19, 25, 29, 37, 82, 84, 85, 91): at SF 0.01 the spec's parameters select
nothing. They prove the query parses and runs and that the engine invents no rows, but not that
it computes the right ones, so the report labels them "PASS (empty)" and counts them apart.
Engine run 233 s against DuckDB 28 s (both include 100 starts; DuckDB's starts are separate
processes).

Cloud, 2026-12-10, small synthetic TPC-DS-shaped data (not dsdgen data; the cloud cannot download
DuckDB extensions), engine at Grimwood 234609633 plus the IMPORTSQL text-field fix: 10 of 99 pass
(Q7, 13, 15, 26, 37, 48, 82, 84, 91, 96), 0 fail, 89 gaps, plus the load check.

What the 89 gaps need, most common first (one query can need several):

- comma joins (`FROM a, b WHERE ...`), the spelling of 88 of the 99 texts
- subqueries and derived tables
- WITH (CTE)
- UNION / INTERSECT / EXCEPT
- several ORDER BY keys in a query with GROUP BY (12 hand rewrites wait on this alone:
  Q3, 19, 25, 29, 40, 42, 43, 50, 52, 55, 72, 85). These read "maybe" in `REWRITES`, so they
  grade as rows once the multi-key ORDER BY round lands; Q72 was held (below)
- window functions, ROLLUP / GROUPING
- BETWEEN, IN lists, LIKE, CAST, date arithmetic

## Join speed round (2026-12-10, owner go)

Cloud, Grimwood's own dsdgen feeds at SF 0.01 (cloud numbers track Grimwood's closely: 13.4 s
before the round against Grimwood's 15.5 s). Answered queries, in-session query time only:

| | engine before | engine after | DuckDB (all cores / 1 thread) |
|---|---|---|---|
| TPC-DS answered | 13.4 s (22 queries) | 3.3 s (23 queries, Q72 now runs) | 0.17 / 0.14 s |
| Slowest | Q25 1.76, Q29 1.59, Q40 1.32 | Q72 0.38, Q25 0.30, Q29 0.28 | |

Correctness: 22 pass before, 23 after (Q72 added), 0 fail both times; 9 passes empty on both sides.

## Findings

- Q72 was held until the join speed round (branch claude/sqlsel-join-speed-round): the oracle never
  sent it, because the multi-join kept every column of every joined row and its first stage
  (catalog_sales x inventory on item alone) reached 4 GB at SF 0.01 and ended the engine run. The
  round carries a joined row as one row id per table, keeps only the columns the statement names,
  pushes WHERE terms below the joins ahead of LEFT stages, and plans the order of the leading INNER
  stages by filtered size, using `d1.d_week_seq = d2.d_week_seq` as a join key. Measured in the
  cloud on Grimwood's own SF 0.01 data: 6 rows, PASS against DuckDB, 0.40 s in-session (DuckDB
  0.02 s). It now reads "run". Why others still do better: columnar storage and vectorized
  operators, and a cost-based planner with statistics instead of row counts.
- When the engine run ends early the report now says so (NOTE: the engine run stopped before its
  last query) instead of only listing every later query as missing.

- IMPORTSQL converted values by a type guessed from the feed column, not by the target field: a
  column holding only Y and N was stored as T and F in a C(1) field, so `WHERE p_channel_email = 'N'`
  matched nothing (Q7, Q26 wrong rows). Fixed separately: text fields now store the feed's text.
