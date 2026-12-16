# TPC-H-derived bundle (x64base system bundle)

Status: review-needed. Started 2026-12-09 by member.ai.claude, next to the S/4-style ERP bundle
(`../s4style_erp`). It is the first of the four TPC-derived targets Derald set on 2026-12-09
(TPC-H, then TPC-DS, TPC-C and TPC-E). It holds the industry-standard decision-support schema
(8 tables, 22 queries) at a chosen scale factor. The data is loaded through IMPORTSQL, and DuckDB
serves as both the oracle and the timing baseline.

**Credit and terms.** The data comes from the TPC-H `dbgen` algorithm as packaged in DuckDB's `tpch`
extension (DuckDB is MIT-licensed, DuckDB Foundation). The oracle runs DuckDB's standard query text
(`PRAGMA tpch(N)`). TPC-H is a trademark of the Transaction Processing Performance Council. Numbers
from this bundle are **TPC-H-derived** and must not be called TPC-H results, because those need an
audited run under the TPC EULA. Column lengths follow the TPC-H specification.

Tool pin: DuckDB CLI 2.0.1 (LTS). The same DuckDB version must write and read `duckdb/tpch.duckdb`.
The first run downloads the `tpch` extension from extensions.duckdb.org.

## Run as a recipe (AIF-207)

The benchmark recipe book cooks this bundle by name, with a staged engine copy, and records
each run in the x64 tables `SYSBENCHRUN` / `SYSBENCHITEM` (`tools/recipes/README.md`):

    .venv312\Scripts\python.exe tools\recipes\run_recipe.py run RCP.TPCH.SF0_01.SQLSEL

Recipes: `RCP.TPCH.SF0_001.SQLSEL`, `RCP.TPCH.SF0_01.SQLSEL` (daily) and
`RCP.TPCH.SF1.SQLSEL_PQ` (milestone, needs `--milestone`). Milestone runs also append to
`results/RECIPE_MILESTONE_RUNS.csv`.

## Run (Grimwood)

    pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpch_derived\scripts\run_tpch.ps1 -SF 0.01

Since R2 of the recipe book the script is a thin wrapper: it cooks the recipe for `-SF`
(`tools/recipes/run_recipe.py run RCP.TPCH.SF<X_Y>.*`). The cook generates the data with DuckDB
when the contract is missing, builds the 8 tables (DDL CREATE, IMPORTSQL, CDX tags, BUILDLMDB)
with a STAGED engine copy (never datarun), checks every imported row count against what DuckDB
wrote, runs the oracle, and records the run in the ledger. `-Rebuild` rebuilds the tables first;
`-Milestone` is needed for SF 1. Report: `sf0_01/proofs/oracle_report.txt` (and a copy in the
run folder under `dottalkpp/data/bench/runs/`).

## How the oracle grades

Every query goes to both sides. DuckDB runs the standard text. SQLSEL runs a spelling that keeps
the meaning; the list of rewrites is at the top of `QUERIES` in `scripts/tpch_bundle.py`. Rows are
compared as multisets, with dates as YYYYMMDD and numbers within a cent.

- **PASS**: SQLSEL returned the same rows as DuckDB.
- **FAIL**: wrong rows, or a refusal from a query that is expected to run today. This is a
  correctness failure, and it is the only thing that fails the run.
- **GAP**: SQLSEL refused, and the report names the SQL features the query needs. A gap is a
  lesson, not a failure. When a feature lands, the query turns PASS without any edit to the table.
  Since TPC-DS round 1 (2026-12-11, owner card "Structural check, 2-round tag") the GAP line leads
  with the engine's own refusal, measured (the last line it printed that is not progress). For
  rounds 1 and 2 the hand-written list followed it as `[expected (2026-12-10): ...]`; from round 2
  (2026-12-11) that tag is no longer printed, as ruled.
- **ERROR** (2026-12-16 PT, after Codex's review): the engine stopped (crash, kill, timeout)
  before it answered the query, so it is missing from the transcript. That is a harness error,
  not a refusal and not a wrong answer, and it is counted apart: the TOTAL line adds
  `N harness error(s), run INCOMPLETE` and the oracle exits 2 (1 still means a FAIL). Before,
  the query the engine died in read as a GAP and later ones as FAIL or GAP.
- The `REFUSED (in-session)` line (same round) adds up the in-session time spent in refused
  queries and gives the mean refusal latency and the slowest refusals. A refusal should cost
  milliseconds; one that costs seconds ran work it then threw away.

## Cores: a like-for-like comparison

DuckDB is vectorized and uses every core by default. The engine began single-core and has not been
tuned for many cores: `SET PARALLEL` is its only multi-core switch, it is OFF unless set (or env
`DOTTALK_PARALLEL`), and SQLSEL spreads only the single-table filter pass over workers. Joins,
aggregate math and sorting run on one core. So every report starts with three lines:

- `CORES`: the logical CPU count of the machine.
- `ENGINE`: the `SET PARALLEL STATUS` the run used and how many statements took parallel workers.
- `DUCKDB`: the thread count of each DuckDB setting that was timed.

Two options choose the settings:

- `--engine-parallel OFF|ON|<n>` (default OFF): the `SET PARALLEL` value for the engine run.
- `--duckdb-threads default,1` (the default): the DuckDB settings to time, a comma list of
  `default` (all cores) and thread counts. Each setting should return the same rows. When they
  do not (ties at a LIMIT cut, where an ORDER BY is not a total order), a NOTE line names the
  query and it is graded against the first setting.

For the full picture, run the oracle twice, once with `--engine-parallel OFF` and once with
`--engine-parallel ON`. Then compare engine OFF with DuckDB at 1 thread, and engine ON with DuckDB
at its default. The report rewrites `sf0_01/proofs/oracle_report.txt` each time, so copy it aside
between runs.

Three kinds of timing appear in the report:

- `duckdb N ms` on each query line and the TOTAL line: one DuckDB CLI process per query, so each
  carries a process start (about 100 to 300 ms). These runs grade correctness; their times are not
  a fair speed comparison.
- `in-session ... ms` and the `IN-SESSION` line (added 2026-12-10, owner question "why all of the
  CLI restarts?"): the engine runs every query in one process with `SET TIMER ON`, and one more
  DuckDB process per thread setting runs every query in one session with `.timer on`. These are
  query-only times with no process starts on either side: the fair comparison. The line gives the
  answered queries alone and every query sent to the engine, plus each side's whole-process time.
- `--per-query`: each query in its own engine process, minus an open-only run.

Time the engine with `--engine` (a copy one level under `dottalkpp\`), not through `datarun.ps1`:
on Grimwood 2026-12-10 the same build read 23.1 s for TPC-H through datarun and 3.5 s direct.

Timings, whether the whole run or per query, are never pass/fail. Each one gets
the four-question write-up: why is it slower, can it be fixed, can it be improved, and why do
other databases do better.

Join speed round (branch claude/sqlsel-join-speed-round, 2026-12-10): cloud, Grimwood's own SF 0.01
feeds, answered queries in-session: engine 2.23 s before, 1.07 s after (DuckDB 0.06 s all cores,
0.05 s one thread), 9 pass, 0 fail, 14 gaps both times. Q12 0.59 -> 0.10 s (the inner side's own
WHERE terms now filter it before the scan), Q01 0.59 -> 0.27 s (numeric SUM arguments evaluated
by a prepared plan), Q05 0.43 -> 0.11 s (planned join order).

Measured on small synthetic TPC-H-shaped data in the cloud (2026-12-10, engine be8b1b297 sources):
8 of 22 run (Q1, 3, 5, 6, 10, 12, 14, 19), 0 fail, 14 gaps.

Gaps named so far (TPC-H gaps round A, 2026-12-11, closed LIKE / NOT LIKE, IN lists, BETWEEN,
COUNT(DISTINCT), EXTRACT and expressions in GROUP BY, `DATE 'x'` / `INTERVAL`, HAVING compared with
a subquery, Q04's alias-qualified column, and OI-080; multi-key ORDER BY and OI-078 closed earlier):

- derived tables (Q07, Q08, Q09, Q13, Q22): closed by round C
- WITH / views (Q15): closed by round C

Round C (2026-12-11) closed derived tables and WITH: `FROM (SELECT ...) AS x [(columns)]` and each
non-recursive `WITH name [(columns)] AS (SELECT ...)` run once per statement and are kept in memory
(no temporary file); the statement reads them by name, alone or as join inputs. Cloud, Grimwood's
own SF 0.01 feeds: 23 pass, 0 fail, 0 gaps; answered queries in-session 4.2 s (DuckDB 0.17 s).
Three lessons on the way. Q07 and Q09 first summed `volume` to whole numbers: a computed column has
no declared scale, so the outer SUM printed 0 decimals; a computed numeric column now carries the
decimals its values show. Q22's inner query failed on `SUBSTR(c.c_phone, 1, 2)` over one table,
whose result columns carry no alias; an expression over one table now reads `alias.field` as the
single-table WHERE already did. Q13's inner `customer LEFT JOIN orders ON c_custkey = o_custkey AND
o_comment NOT LIKE ...` took 40 s, because an ON with a second condition offered every orders row to
every customer (22.5 million candidates); it now buckets on the equality and the whole ON decides
each candidate (0.10 s).

Round B (2026-12-11) closed subqueries inside a joined query (Q02, Q16, Q17, Q18, Q20, Q21): the
plain conditions run in the join; a short numeric uncorrelated IN list runs once and filters before
the join; a correlated aggregate (Q02 MIN, Q17 AVG, Q20 SUM) runs once grouped by its correlation
key and each row looks its value up. Cloud, Grimwood's own SF 0.01 feeds: 17 pass, 0 fail, 6 gaps.
Q17 is empty at SF 0.01 (no part is Brand#23 in a MED BOX), so it passes on NULL = NULL; the grouped
plan is checked by Q02, Q20 and SQLSEL_JOIN_SUBQUERY. Two lessons on the way: `x >= (SELECT ...)`
was read as `x >` `=` (the later '=' won), and NOT IN against an answer holding NULL answered TRUE
where SQL says UNKNOWN; both fixed. Q18 first ran 1.5-2.6 s (60,000 joined rows each probed); with
its two order keys turned into a list before the join it runs in 0.19 s.

Round A, cloud, Grimwood's own SF 0.01 feeds: 11 pass, 0 fail, 12 gaps (Q04 and Q11 newly
answered). The query texts now use the spec's own spelling: `DATE 'x' +/- INTERVAL`, IN lists,
BETWEEN and LIKE. One lesson on the way: `BETWEEN 0.06 - 0.01 AND 0.06 + 0.01` (Q06) left out every
stored 0.07, because 0.06 + 0.01 was 0.06999999999999999 in binary floating point; a sum or
difference is now read back at 15 significant digits, so the bound is 0.07 as DuckDB's exact
decimals have it.

A second lesson, from Grimwood's round A check: the spec spelling made Q06 and Q14 about twice as
slow (Q06 0.10 -> 0.25 s), because `DATE '1994-01-01' + INTERVAL 1 YEAR` and `0.06 + 0.01` were
worked out again for every lineitem row, and each sum went through a text round trip. Constants
are now folded once when the statement is parsed, and the 15-digit read-back takes an arithmetic
path that gives the same double (cloud: Q06 0.15 -> 0.09 s, Q14 0.12 -> 0.08 s, the same as the
texts with the values written out).

The re-profile round (2026-12-11, owner card "Go, as planned") worked on the slowest queries left
after the gap rounds. Cloud, Grimwood's own SF 0.01 feeds, in-session query time only: answered
queries 4.1-4.5 s -> 3.14 s, still 23 pass, 0 fail.

- Q17 0.41 -> 0.04 s. The two-table join seeked the part index once per lineitem row; the part side
  already had its filters pushed down (Brand#23, MED BOX), so it now filters part once and hashes it
  whenever the outer side is the larger one.
- Q04 0.46 -> 0.37 s. Under callgrind about a fifth of the time was the EXISTS predicate being split
  and compiled again for every orders row; the split and the compiled program are now kept for the
  statement.
- Q21 stays at about 0.7 s, the slowest. Why slower: it has two correlated subqueries over lineitem
  (EXISTS l2, NOT EXISTS l3), and each builds its own copy of lineitem (about 40% of the time is
  building those rows). Can it be fixed: yes, by sharing one read between plans over the same table,
  a later round. Why DuckDB is faster (6 ms): it turns both subqueries into joins and runs vectorized
  over columns, so lineitem is scanned once as packed columns.

Microsoft Access on the same data and queries, graded against DuckDB the same way: `access/README.md`
(2026-12-14).

Generated folders (`duckdb/ feed/ schemas/ scripts/ dbf/ indexes/ lmdb/`) are not committed. The
contract and proofs are. Bundle scripts carry the repository license (GPL-3.0).

## RelTalk ports

`reltalk/` holds the 22 queries written with RelTalk (REL) joins instead of SQLSEL, graded against
DuckDB at a tiny scale factor, plus an SF1 single-hop probe. Results:
`results/TPCH_DERIVED_RELTALK_2026-12-15.md`.
