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
| Method | the family's bundle scripts (TPC-H: `tpch_bundle.py`, `tpch_sf_per_query.py`) |
| Serving | REPEATS (median per item), BAND_PCT (compare band), the ledger rows |
| Kitchen | `run_recipe.py` |
| Recipe log | `SYSBENCHRUN` (one row per cook), `SYSBENCHITEM` (one row per query per repeat) |

## Files

| File | What it is |
| --- | --- |
| `recipes.csv` | the catalog. Adding or changing a recipe is a row and a PR; bump VERSION when a change can move the numbers |
| `run_recipe.py` | the runner: `list`, `show`, `run`, `compare`, `status`, `seed` |
| `tests/test_run_recipe.py` | unit tests, plus a ledger round trip through the engine when `DOTTALKPP_EXE` is set |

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

Read the ledger like any table:

```
SETPATH DBF bench
USE SYSBENCHITEM
SQLSEL SELECT ITEM, ENGINE_MS, ORACLE_MS FROM SYSBENCHITEM WHERE RUN_ID = '<run id>' ORDER BY ENGINE_MS DESC LIMIT 5
```

Exit codes: 0 all OK, 3 a REVIEW, 4 a FAIL, 2 the runner refused or failed.
