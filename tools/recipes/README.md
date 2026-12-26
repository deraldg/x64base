# tools/recipes -- the benchmark recipe book (AIF-207)

A recipe is a named, versioned benchmark run that anyone can cook the same way:
which data set and scale, which engine path, flavor and parallel setting, which
oracle, how many repeats, which tier. One runner cooks every recipe and records
the result in x64 tables you can read with SQLSEL.

Plan, prior art and the owner's rulings R-a..R-l (all approved 2026-12-16 PT):
`docs/maintenance/lanes/benchmark_recipes/BENCHMARK_RECIPE_BOOK_PLAN_V1.md`.

| Cookbook word | Here |
| --- | --- |
| Recipe | one row of `recipes.csv` (the reviewable source of `SYSRECIPE`) |
| Ingredients | FAMILY, SCALE, SEED |
| Equipment | PATH, FLAVOR, PARALLEL, ORACLE, ORACLE_THREADS |
| Method | the family's own bundle scripts, wrapped by an adapter (see the table below) |
| Serving | REPEATS (median per item), BAND_PCT (compare band), the ledger rows |
| Kitchen | `run_recipe.py` |
| Recipe log | `SYSBENCHRUN` (one row per cook), `SYSBENCHITEM` (one row per query per repeat) |

## Files

| File | What it is |
| --- | --- |
| `recipes.csv` | the catalog. Adding or changing a recipe is a row and a PR; bump VERSION when a change can move the numbers |
| `run_recipe.py` | the runner: `list`, `show`, `run`, `compare`, `status`, `seed`, `import`, `cards` |
| `sqld_timing.mjs` | times the SQL server from the JavaScript client; the sqld recipe calls it, and it can time a running server too |
| `tests/test_run_recipe.py` | unit tests, plus a ledger round trip through the engine when `DOTTALKPP_EXE` is set |

## Families (R2)

| Family | Bundle | Oracle | Needs |
| --- | --- | --- | --- |
| tpch | `dottalkpp/data/systems/tpch_derived` | DuckDB | DuckDB CLI |
| tpcds | `dottalkpp/data/systems/tpcds_derived` | DuckDB | DuckDB CLI |
| tpcc | `dottalkpp/data/systems/tpcc_derived` | SQLite replay | ODBC path: Windows and the installed driver |
| tpce | `dottalkpp/data/systems/tpce_derived` | DuckDB | DuckDB CLI; data in `X64BASE_TPC_DATA` (default `~/x64base-tpc`); EGen kit in `X64BASE_EGEN_KIT` for the milestone |
| chinook | `dottalkpp/data/systems/chinook` | SQLite | nothing extra |
| northwind | `dottalkpp/data/systems/northwind` | saved SQL Server answers, plus SQLite | nothing extra |
| psap | `dottalkpp/data/systems/s4style_erp` (S/4-style, not affiliated with SAP) | SQLite | nothing extra |
| cascade | `dottalkpp/data/systems/cascade_erp` + `scripts/sqlsel_cascade_oracle_regression.dts` | the engine's SQLITE SELECT | nothing extra |
| sqld | `sqld_timing.mjs` over `dottalkpp/data/systems/cascade_erp` | none, speed only | Node.js 20.9 and `sqld_test_host` beside `x64base_sqld` (`.\build.ps1 -WithTests`), or their folder in `X64BASE_SQLD_DIR` |

Tables live in `dottalkpp/data/bench/` (gitignored). Each cook keeps its raw
reports in `dottalkpp/data/bench/runs/<run id>/`. The staged engine copy lives
in `dottalkpp/bench_engine/` (gitignored).

## Rules the runner enforces

- The engine is always a staged copy with its SHA-256 recorded, never datarun.
- Milestone recipes (scale factor 1) need `--milestone`; small scale factors are the day-to-day tier.
- One cook at a time on a data root.
- An external kit (EGen) must sit outside every git work tree.
- A wrong answer is FAIL (exit 4). Slower than the band against the last good cook of the same
  recipe version on the same host is REVIEW (exit 3): answer the four questions, it is not a failure.
- Results are TPC-derived, never TPC results.

## Use (Grimwood)

Every block stands alone.

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\recipes\run_recipe.py list
```

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\recipes\run_recipe.py run --tier daily
```

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\recipes\run_recipe.py status
```

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\recipes\run_recipe.py compare prev last --recipe RCP.TPCH.SF0_01.SQLSEL
```

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\recipes\run_recipe.py run RCP.TPCH.SF1.SQLSEL_PQ --milestone
```

The engine defaults to the newest built `dottalkpp.exe` under `build*\`; pass
`--engine <path>` to cook a different build. DuckDB comes from `--duckdb`,
`X64BASE_DUCKDB`, the PATH, or `%LOCALAPPDATA%\duckdb\cli\<version>\duckdb.exe`.

Linux works the same with `python3 tools/recipes/run_recipe.py ...`.

Put older evidence in the ledger (the folder holds what one repeat leaves: an
`oracle_report.txt`, a `per_query_detail.json`, or TPC-C `summary_*.json` + replay):

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
$sha = 'C3A40C85AAF75C72004066CA90F2678FA00C6D6187EDDC4F83228FE2390F54E4'
& $py12 .\tools\recipes\run_recipe.py import RCP.TPCH.SF0_01.SQLSEL --from .\tmp\comparison_2026-12-15\h_sf001\proofs_after_run --exe-sha $sha --label 'baseline 2026-12-15'
```

Read the ledger like any table:

```
SETPATH DBF bench
USE SYSBENCHITEM
SQLSEL SELECT ITEM, ENGINE_MS, ORACLE_MS FROM SYSBENCHITEM WHERE RUN_ID = '<run id>' ORDER BY ENGINE_MS DESC LIMIT 5
```

## Manual and schedule (R3, R4)

- The user manual page is `docs/manuals/user/benchmark-recipes.md`. Its recipe cards are
  generated: after changing `recipes.csv`, run `run_recipe.py cards --write`. CI runs
  `cards --check` and the unit tests.
- Two maintenance passes cook on their own through the daily "x64base Pass Runner" task:
  `PASS.RECIPES.DAILY` (`run --tier daily --keep-going`) and `PASS.RECIPES.WEEKLY` (Mondays).
  A wrong answer or a recipe that cannot cook is a FAIL finding (BBS + email); a REVIEW is
  recorded, never alerted.
- A REVIEW needs the engine to be slower than the band after the oracle's own slowdown is
  taken off, and a run of at least 1 s in total (see the manual page, section 4).

Exit codes: 0 all OK, 3 a REVIEW, 4 a FAIL, 2 the runner refused or failed.
