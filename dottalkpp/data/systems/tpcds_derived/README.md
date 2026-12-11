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
  grade as rows once the multi-key ORDER BY round lands; Q72 is held (below)
- window functions, ROLLUP / GROUPING
- BETWEEN, IN lists, LIKE, CAST, date arithmetic

## Findings

- Q72 is held: the oracle never sends it (`expect` "hold: ..."). Once SQLSEL parses its ORDER BY,
  the query runs, and the multi-join keeps every column of every joined row: the first stage
  (catalog_sales x inventory on item alone, 250,160 rows) reached 4 GB on the cloud stand-in at
  SF 0.01, and without a memory cap the run was killed, taking every later query with it. Real
  SF 0.01 inventory is larger. Can it be fixed: yes, by carrying only the columns the statement
  names through join stages (the single-table round already does this) and by pushing the
  `d1.d_week_seq = d2.d_week_seq` join earlier. Why others do better: columnar engines move only
  the columns a query reads, and their planners join on the most selective key first.
- When the engine run ends early the report now says so (NOTE: the engine run stopped before its
  last query) instead of only listing every later query as missing.

- IMPORTSQL converted values by a type guessed from the feed column, not by the target field: a
  column holding only Y and N was stored as T and F in a C(1) field, so `WHERE p_channel_email = 'N'`
  matched nothing (Q7, Q26 wrong rows). Fixed separately: text fields now store the feed's text.
