---
page_id: USER-BENCH-01
title: The benchmark recipe book
audience: users who want to measure the engine against an outside oracle, the same way every time
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-16
runtime_scope: "Windows x64 (Grimwood), development f35639a79, engine beta 1.e built 2026-12-16 14:59; ledger readback also on the Linux cloud build"
proofs:
  - proofs/user_recipes_grimwood_r2_v1.console.txt
  - proofs/user_recipes_readback_v1.dts
  - proofs/user_recipes_readback_v1.console.txt
---

# The benchmark recipe book

A **recipe** is a named, versioned benchmark run that anyone can cook the same
way: which data set and scale, which engine path, which oracle checks the
answers, how many repeats, and how often it runs. One runner,
`tools/recipes/run_recipe.py`, cooks every recipe and writes the result to x64
tables you can read with SQLSEL.

Every recipe does two things at once:

1. **Correctness.** Each query's answer is compared with an independent oracle
   (DuckDB or SQLite). A different answer is a FAIL.
2. **Speed.** Each query is timed inside one session on both sides, and the run
   is compared with the last good run of the same recipe on the same machine.
   Slower than the recipe's band (10%) is a REVIEW: a lesson to explain, not a
   failure.

Numbers from these recipes are **TPC-derived**, never TPC results: the data and
queries follow TPC-H, TPC-DS, TPC-C and TPC-E, but nothing here is an audited
TPC benchmark.

## 1. The cookbook words

| Cookbook word | Here |
| --- | --- |
| Recipe | one row of `tools/recipes/recipes.csv`, loaded into the x64 table `SYSRECIPE` |
| Ingredients | FAMILY (data set), SCALE, SEED |
| Equipment | PATH (how the engine is driven), FLAVOR, PARALLEL, ORACLE |
| Method | the data set's own bundle scripts, wrapped by one adapter per family |
| Serving | REPEATS (median per item), BAND_PCT (the compare band) |
| Kitchen | `run_recipe.py` |
| Recipe log | `SYSBENCHRUN` (one row per cook), `SYSBENCHITEM` (one row per query per repeat) |

## 2. Syntax

Run from the clone root. On Windows use the repository's Python 3.12
(`.venv312\Scripts\python.exe`); on Linux, `python3`.

```text
run_recipe.py list [--tier daily|weekly|milestone|manual]
run_recipe.py show <recipe id>
run_recipe.py run <recipe id>... | --tier <tier>  [--milestone] [--rebuild] [--keep-going] [--dry-run]
                                                   [--engine <exe>] [--duckdb <exe>]
run_recipe.py compare <run A> <run B> | prev last --recipe <recipe id>  [--band <pct>]
run_recipe.py status
run_recipe.py import <recipe id> --from <folder> --exe-sha <sha256>  [--started <iso time>] [--label <text>]
run_recipe.py cards [--write | --check]
run_recipe.py seed
```

- `run` refuses a milestone recipe (scale factor 1 and up) without
  `--milestone`.
- `--keep-going` reports a recipe that cannot cook as `VERDICT ERROR` and still
  cooks the rest. The scheduled passes use it.
- `--engine` defaults to the newest built `dottalkpp` under `build*/`. The
  runner always copies it to `dottalkpp/bench_engine/` and records its SHA-256.
  It never runs the engine through `datarun.ps1`, because the launcher's own
  cost would be timed.
- `import` puts older evidence into the ledger as a run, graded by the same
  parser as a fresh cook. The folder holds what one repeat leaves behind, for
  example an `oracle_report.txt`.

Exit codes: 0 all OK, 3 a REVIEW, 4 a FAIL, 2 the runner refused or a recipe
could not cook.

## 3. Example: cook the daily recipes

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\recipes\run_recipe.py run --tier daily
```

Each recipe prints its steps, a compare table when there is an earlier run,
and one verdict line. From the Grimwood run of 2026-12-16 (full transcript in
the proof below):

```text
VERDICT OK RCP.TPCH.SF0_01.SQLSEL: 23/0/0 pass/fail/gap; engine 4.78 s vs duckdb 0.23 s (answered, in-session, median); ...
VERDICT OK RCP.CASCADE.SQLSEL: 18/0/0 pass/fail/gap; engine 0.14 s vs sqlite 0.02 s (answered, in-session, median); ...
```

`23/0/0` counts passes, fails and gaps. A gap is a query the engine does not
answer yet (SQLSEL lacks the syntax); it is listed, never counted as a pass.

## 4. Readback: the ledger is x64 tables

The tables live in `dottalkpp/data/bench/` (machine state, not in git). Read
them like any table:

```text
SETPATH DBF bench
USE SYSBENCHRUN
SQLSEL SELECT RECIPE_ID, VERDICT, N_PASS, N_FAIL, ENGINE_S, ORACLE_S FROM SYSBENCHRUN ORDER BY RECIPE_ID LIMIT 5
USE SYSBENCHITEM
SQLSEL SELECT ITEM, ENGINE_MS, ORACLE_MS FROM SYSBENCHITEM ORDER BY ENGINE_MS DESC LIMIT 5
```

`run_recipe.py status` prints the last run of every recipe, and
`compare prev last --recipe <id>` shows item by item what changed.

How a compare becomes a REVIEW:

- Only items timed on both sides count toward the total, so a query that
  starts being answered is not a slowdown.
- A run under 1 second in total on both sides is never judged on speed
  (smoke size: the machine's own jitter is bigger than the band).
- The oracle ran on the same machine at the same time, so it is the load
  meter: when it slowed too, its slowdown is taken off the engine's before the
  band is applied. A back-to-back Grimwood run on 2026-12-16 with the same
  engine came back 15-60% slower on 7 of 8 recipes while DuckDB slowed as well;
  these rules exist because of it.

### SYSRECIPE (rebuilt from `recipes.csv` on every run)

| Field | Meaning |
| --- | --- |
| RECIPE_ID | `RCP.<FAMILY>.<SCALE>.<PATH>` |
| VERSION | bumped whenever a change can move the numbers; runs compare only within a version |
| FAMILY | tpch, tpcds, tpcc, tpce, chinook, northwind, psap, cascade |
| TITLE | one line |
| SCALE | `key=value` words, separated by `;` (sf=0.01, w=1;mini;txns=200, customers=200;days=2) |
| SEED | generator seed, where the family has one |
| PATH | how the engine is driven: sqlsel, sqlsel-per-query, engine-pipe, odbc |
| FLAVOR | index flavor of the build the numbers came from (lmdb) |
| PARALLEL | SET PARALLEL for the engine side |
| ORACLE | duckdb, sqlite or none |
| ORA_THRDS | oracle thread settings (`default,1` runs DuckDB both ways) |
| REPEATS | repeats per cook; the median is kept per item |
| TIMEOUT_S | per-statement timeout, seconds |
| BAND_PCT | compare band, percent |
| TIER | daily, weekly, milestone or manual |
| EST_MIN | rough minutes on Grimwood |
| EXTERNAL | a kit the recipe needs, such as `egen:$X64BASE_EGEN_KIT` |
| STATUS | active, draft or retired |
| NOTES | free text |

### SYSBENCHRUN (one row per cook or import, append-only)

| Field | Meaning |
| --- | --- |
| RUN_ID | `<UTC start>.<recipe id>` |
| RECIPE_ID, RECIPE_VER | which recipe and version |
| STARTED, ENDED | UTC times |
| HOST, OS, CORES | the machine |
| EXE_SHA, COMMIT, ENGINE_VER | the exact engine and tree |
| FLAVOR, PARALLEL | copied from the recipe |
| ORACLE, ORACLE_VER | the oracle and its version |
| REPEATS | repeats cooked |
| N_ITEMS, N_PASS, N_FAIL, N_GAP, N_ERROR | counts from the worst repeat |
| ENGINE_S, ORACLE_S | answered items' in-session time, median over repeats |
| VERDICT | OK, REVIEW or FAIL |
| BASE_RUN | the run it was compared with |
| RUN_DIR | the folder with the raw reports |
| NOTE | why REVIEW or FAIL, the family metric (new orders per minute, read-only transactions per minute), or IMPORTED |

### SYSBENCHITEM (one row per item per repeat)

| Field | Meaning |
| --- | --- |
| RUN_ID | the run |
| ITEM | query id (Q01), transaction type (T.NEW_ORDER), load check (PK.trade) |
| REPEAT | 1..REPEATS |
| VERDICT | PASS, PASS-EMPTY, FAIL, GAP, ERROR |
| ROWS | rows answered |
| ENGINE_MS, ORACLE_MS | in-session time of this item |
| PEAK_MB | peak memory, where measured (TPC-H per-query path) |
| WHY | a failure's or gap's reason |

## 5. Scheduled runs

Two maintenance passes cook recipes on their own, through the daily
"x64base Pass Runner" task (`tools/passes/passes.csv`):

| Pass | When | Cooks |
| --- | --- | --- |
| PASS.RECIPES.DAILY | every day | `run --tier daily --keep-going` |
| PASS.RECIPES.WEEKLY | Mondays | `run --tier weekly --keep-going` (TPC-C mini over ODBC) |

A wrong answer or a recipe that could not cook is a FAIL finding and is posted
to the BBS and by email. A REVIEW (slower than the band) is recorded in
`SYSPASSFIND` without an alert. Run one by hand with
`tools/passes/run_passes.py run PASS.RECIPES.DAILY`.

## 6. Caveats

- **TPC-derived, never TPC results.** Do not quote these numbers as TPC
  results.
- **One repeat is noisy.** Daily recipes cook once, so a single item can swing
  20-30% between runs; the verdict uses the total of items timed on both sides.
  Milestone recipes cook three times and keep the median.
- **The oracle needs its tools.** TPC-H, TPC-DS and TPC-E need the DuckDB CLI
  (`--duckdb`, `X64BASE_DUCKDB`, the PATH, or `%LOCALAPPDATA%\duckdb\cli`). The
  ODBC recipe needs Windows and the installed x64base ODBC driver.
- **EGen stays outside every repository.** The TPC-E milestone recipe needs the
  EGen kit under the TPC EULA; set `X64BASE_EGEN_KIT` to its folder, and
  `X64BASE_TPC_DATA` to a data folder outside the clone.
- **Cascade ERP does not run on Linux yet**: the battery opens tables in upper
  case and the files are mixed case (OI-097).
- **In-session timing** measures query time inside one engine session and one
  oracle session; process start-up is not counted on either side.

## 7. Credits

DuckDB (TPC-H and TPC-DS generators and oracle), SQLite (replay and query
oracle), the Chinook sample database (MIT licence, Luis Rocha), the Northwind sample
database (MIT licence, Microsoft), and the TPC
specifications the derived data sets follow. The recipe and ledger shape
borrows from BenchBase, HammerDB and ClickBench. Pseudo-SAP is S/4-style test
data, not affiliated with SAP.

## 8. The recipes

<!-- recipe-cards:begin (generated by tools/recipes/run_recipe.py cards --write; do not edit) -->

### Daily recipes

#### `RCP.TPCH.SF0_001.SQLSEL` (version 1)

TPC-H-derived SF 0.001: SQLSEL vs DuckDB in one session.

| Part | Value |
| --- | --- |
| Ingredients | family `tpch`, scale `sf=0.001` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle DuckDB (threads default and 1) |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 1 min |
| Status | active |
| Notes | Smoke size: proves the kitchen works; times are too small to compare |

Cook it: `run_recipe.py run RCP.TPCH.SF0_001.SQLSEL`

#### `RCP.TPCH.SF0_01.SQLSEL` (version 1)

TPC-H-derived SF 0.01: SQLSEL vs DuckDB in one session.

| Part | Value |
| --- | --- |
| Ingredients | family `tpch`, scale `sf=0.01` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle DuckDB (threads default and 1) |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 2 min |
| Status | active |
| Notes | The day-to-day recipe (small SF policy 2026-12-15) |

Cook it: `run_recipe.py run RCP.TPCH.SF0_01.SQLSEL`

#### `RCP.TPCDS.SF0_01.SQLSEL` (version 1)

TPC-DS-derived SF 0.01: 99 queries + load check; SQLSEL vs DuckDB in one session.

| Part | Value |
| --- | --- |
| Ingredients | family `tpcds`, scale `sf=0.01` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle DuckDB (threads default and 1) |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 5 min |
| Status | active |
| Notes | First cook builds the 24 tables (about 3 min on Grimwood); reference 12-15: engine 60.4 s |

Cook it: `run_recipe.py run RCP.TPCDS.SF0_01.SQLSEL`

#### `RCP.TPCC.W1_MINI.PIPE` (version 1)

TPC-C-derived W=1 mini: 200 transactions; engine pipe vs SQLite replay.

| Part | Value |
| --- | --- |
| Ingredients | family `tpcc`, scale `w=1;mini;txns=200`, seed `20261210` |
| Equipment | path `engine-pipe`, flavor `lmdb`, SET PARALLEL OFF; oracle SQLite |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 4 min |
| Status | active |
| Notes | Metric: new orders per minute (TPC-C-derived); grading = replay output by output + consistency conditions |

Cook it: `run_recipe.py run RCP.TPCC.W1_MINI.PIPE`

#### `RCP.TPCE.STANDIN.SQLSEL` (version 1)

TPC-E-derived read-only on made-up stand-in data (never a result).

| Part | Value |
| --- | --- |
| Ingredients | family `tpce`, scale `customers=200;days=2;count=100;source=standin`, seed `20261212` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle DuckDB (threads default) |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 4 min |
| Status | active |
| Notes | Proves the TPC-E kitchen without EGen; data under X64BASE_TPC_DATA (outside the tree) |

Cook it: `run_recipe.py run RCP.TPCE.STANDIN.SQLSEL`

#### `RCP.CHINOOK.SQLSEL` (version 1)

Chinook (MIT; Luis Rocha): 14 SQLSEL queries vs SQLite.

| Part | Value |
| --- | --- |
| Ingredients | family `chinook`, scale `full` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle SQLite |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 1 min |
| Status | active |
| Notes | Tables ship in the tree; times are tiny: correctness is the point |

Cook it: `run_recipe.py run RCP.CHINOOK.SQLSEL`

#### `RCP.NORTHWIND.SQLSEL` (version 1)

Northwind (MIT; Microsoft): 27 questions vs the saved SQL Server answers.

| Part | Value |
| --- | --- |
| Ingredients | family `northwind`, scale `full` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle SQLite |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 1 min |
| Status | active |
| Notes | Correctness only: no times are taken; tables ship in the tree |

Cook it: `run_recipe.py run RCP.NORTHWIND.SQLSEL`

#### `RCP.PSAP.SF0_01.SQLSEL` (version 1)

Pseudo-SAP SF 0.01 (S/4-style; not affiliated with SAP): 19 queries vs SQLite.

| Part | Value |
| --- | --- |
| Ingredients | family `psap`, scale `sf=0.01`, seed `3250` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle SQLite |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 2 min |
| Status | active |
| Notes | Own seeded generator (55 tables); first cook generates and builds |

Cook it: `run_recipe.py run RCP.PSAP.SF0_01.SQLSEL`

#### `RCP.CASCADE.SQLSEL` (version 1)

Cascade ERP: SQLSEL_CASCADE battery (18 queries) vs the engine's SQLite twin.

| Part | Value |
| --- | --- |
| Ingredients | family `cascade`, scale `full` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle SQLite |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 1 min |
| Status | active |
| Notes | Real Cascade data in the tree; both sides run in one engine session (AIF-169) |

Cook it: `run_recipe.py run RCP.CASCADE.SQLSEL`

### Weekly recipes

#### `RCP.TPCC.W1_MINI.ODBC` (version 1)

TPC-C-derived W=1 mini: 200 transactions over ODBC vs SQLite replay.

| Part | Value |
| --- | --- |
| Ingredients | family `tpcc`, scale `w=1;mini;txns=200`, seed `20261210` |
| Equipment | path `odbc`, flavor `lmdb`, SET PARALLEL OFF; oracle SQLite |
| Serving | 1 repeat(s), median per item; compare band 10%; timeout 600 s per statement |
| Time | about 4 min |
| Status | active |
| Notes | Windows only (the x64base ODBC driver); uses the installed driver build |

Cook it: `run_recipe.py run RCP.TPCC.W1_MINI.ODBC`

### Milestone recipes

#### `RCP.TPCH.SF1.SQLSEL_PQ` (version 1)

TPC-H-derived SF 1: one engine process per query vs DuckDB.

| Part | Value |
| --- | --- |
| Ingredients | family `tpch`, scale `sf=1` |
| Equipment | path `sqlsel-per-query`, flavor `lmdb`, SET PARALLEL OFF; oracle DuckDB (threads default) |
| Serving | 3 repeat(s), median per item; compare band 10%; timeout 3600 s per statement |
| Time | about 40 min |
| Status | active |
| Notes | Milestone only; reference baseline = tag comparison-baseline-2026-12-15 (692 s) |

Cook it: `run_recipe.py run RCP.TPCH.SF1.SQLSEL_PQ --milestone`

#### `RCP.TPCDS.SF1.SQLSEL` (version 1)

TPC-DS-derived SF 1: SQLSEL vs DuckDB in one session.

| Part | Value |
| --- | --- |
| Ingredients | family `tpcds`, scale `sf=1` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle DuckDB (threads default) |
| Serving | 3 repeat(s), median per item; compare band 10%; timeout 3600 s per statement |
| Time | about 240 min |
| Status | draft |
| Notes | Never cooked: SF 1 build size and query time unmeasured; activate after a sized plan |

Cook it: `run_recipe.py run RCP.TPCDS.SF1.SQLSEL --milestone`

#### `RCP.TPCC.W1.PIPE` (version 1)

TPC-C-derived W=1: 100 transactions; engine pipe vs SQLite replay.

| Part | Value |
| --- | --- |
| Ingredients | family `tpcc`, scale `w=1;txns=100`, seed `20261210` |
| Equipment | path `engine-pipe`, flavor `lmdb`, SET PARALLEL OFF; oracle SQLite |
| Serving | 3 repeat(s), median per item; compare band 10%; timeout 3600 s per statement |
| Time | about 60 min |
| Status | active |
| Notes | First cook builds 599170 rows (about 8 min on Grimwood); same 100-transaction stream as the 12-15 baseline (79.7 new orders/min pipe) |

Cook it: `run_recipe.py run RCP.TPCC.W1.PIPE --milestone`

#### `RCP.TPCE.C1000_D10.SQLSEL` (version 1)

TPC-E-derived read-only: EGen 1000 customers x 10 days vs DuckDB.

| Part | Value |
| --- | --- |
| Ingredients | family `tpce`, scale `customers=1000;days=10;count=100;source=egen`, seed `20261212` |
| Equipment | path `sqlsel`, flavor `lmdb`, SET PARALLEL OFF; oracle DuckDB (threads default) |
| Serving | 3 repeat(s), median per item; compare band 10%; timeout 3600 s per statement |
| Time | about 30 min |
| Needs | `egen:$X64BASE_EGEN_KIT` (kept outside every repository) |
| Status | active |
| Notes | EGen under the TPC EULA stays outside every repository; reference 12-15: 218.2 RO txn/min |

Cook it: `run_recipe.py run RCP.TPCE.C1000_D10.SQLSEL --milestone`

### Manual recipes

#### `RCP.SQLD.CASCADE.JS` (version 1)

SQL server over Cascade ERP: five small jobs from the JavaScript client.

| Part | Value |
| --- | --- |
| Ingredients | family `sqld`, scale `rounds=50` |
| Equipment | path `js-client`, flavor `lmdb`, SET PARALLEL OFF; oracle none |
| Serving | 3 repeat(s), median per item; compare band 20%; timeout 600 s per statement |
| Time | about 1 min |
| Status | active |
| Notes | Speed only; a scratch server from sqld_test_host; needs Node.js and .\build.ps1 -WithTests; runs differ about 15% on Grimwood |

Cook it: `run_recipe.py run RCP.SQLD.CASCADE.JS`

<!-- recipe-cards:end -->

## Proof

- `proofs/user_recipes_grimwood_r2_v1.console.txt`: the Grimwood run of
  2026-12-16 (development f35639a79): list, import of the 2026-12-15 series,
  every daily recipe cooked, the weekly ODBC recipe, a compare, the
  `run_tpch.ps1` wrapper, and `status`.
- `proofs/user_recipes_readback_v1.dts` and its console capture: the SQLSEL
  readback of section 4 over a ledger.
