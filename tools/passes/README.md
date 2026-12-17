# tools/passes -- scheduled maintenance passes (AIF-193)

Like checking your oil every week and changing it every three months:

- a CHECK is the dipstick -- quick, read-only, frequent, needs no AI, gives a
  verdict (OK, REVIEW, FAIL);
- a SERVICE is the oil change -- deep, rare, usually needs an AI or the owner,
  and ends in a pull request, never a direct change to `development`.

Concept, the owner's rulings P-a..P-j (all as recommended, 2026-12-10) and the
P1 build record: `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`.

## Files

| File | What it is |
| --- | --- |
| `passes.csv` | the catalog, source of the x64 table `SYSPASS`. Adding a pass is a row here and a PR. Only `active` rows run |
| `watch.csv` | what `PASS.WATCH` watches on Grimwood (scheduled tasks, the BBS daemon, the backup log) |
| `run_passes.py` | the runner: `seed`, `due`, `run`, `record`, `status` |
| `glossary_audit.py` | PASS.GLOSSARY.CHECK: glossary terms parse, reach a home, carry a credit line; product glossary consistent; public index in sync; new coined terms. `--push` is the full-stack doc push step (after the manual, before the website) |
| `glossary_coverage.py` | G8 of the glossary pass: every identifier family, recall trigger, recurring coined phrase and curated abbreviation the house uses has a glossary entry; decisions in `labtalk/registries/glossary_coverage.csv`; `--candidates` lists the harvest |
| `schema_audit.py` | PASS.SCHEMA.CHECK: every dogfood table registered, seeded and documented field by field; `--suggest`, `--write-catalog` |
| `upkeep_audit.py` | PASS.PRQUEUE (PR queue: conflicts, red checks, stale or draft PRs, out-of-order merges; records the `SYSQ*` ledger, QUEUE `pr`, daily), PASS.DEVQUEUE (dev queue, AIF-208: lint, broken dependencies, DOING with no PR, rulings waiting; records the `SYSQ*` ledger daily) and PASS.WORKTREE (uncommitted edits in the checkout: safe to clear, stale, hook files). Thresholds are `name=N` words in `passes.csv` ENTRY |
| (`tools/recipes/run_recipe.py`) | PASS.RECIPES.DAILY and PASS.RECIPES.WEEKLY: the benchmark recipe book cooks its daily or weekly tier (`pass_check`); a wrong answer is FAIL, slower than the band is REVIEW |
| `register_pass_runner.ps1` | registers the daily `x64base Pass Runner` task (owner, once per machine) |
| `tests/test_run_passes.py` | unit tests plus an engine round trip when a binary is present |

Tables live in `dottalkpp/data/passes/` (gitignored): `SYSPASS`, `SYSPASSRUN`
(append-only run log), `SYSPASSFIND` (one row per finding).

## Use

Every block stands alone (house rule).

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\passes\run_passes.py due
```

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\passes\run_passes.py run --due --dry-run
```

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\passes\run_passes.py status
```

An existing job or an agent that finished a SERVICE pass records its run:

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\passes\run_passes.py record PASS.MSG.SERVICE --verdict OK --run-by member.ai.claude.cowork --summary "Added 326 en-US texts; PR 30"
```

Exit codes: 0 all OK, 3 a REVIEW, 4 a FAIL, 2 the runner failed.
