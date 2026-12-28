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
| `run_passes.py` | the runner: `seed`, `due`, `run`, `record`, `status`, `service-due` |
| `glossary_audit.py` | PASS.GLOSSARY.CHECK: glossary terms parse, reach a home, carry a credit line; product glossary consistent; public index in sync; new coined terms. `--push` is the full-stack doc push step (after the manual, before the website) |
| `glossary_coverage.py` | G8 of the glossary pass: every identifier family, recall trigger, recurring coined phrase and curated abbreviation the house uses has a glossary entry; decisions in `labtalk/registries/glossary_coverage.csv`; `--candidates` lists the harvest |
| `claims_audit.py` | PASS.CLAIMS: AIF claims with no intake row; GitHub branches with no live PR (merged and left, pushed after merge, closed unmerged, never a PR); linked worktrees landed, idle or gone. Report only |
| `handoffs_audit.py` | PASS.HANDOFFS (`handoffs`): hand-offs on board.worklog nobody answered, REVIEW after `unacked_review` days, FAIL after `unacked_fail`; the reading and the rules are `tools/bbs/handoff_status.py`. Also (`proposed`) passes proposed `proposed_review` days ago with ENTRY `(new)` and never built, reported under PASS.WATCH; the date comes from git. Report only |
| `live_links.py` | PASS.LIVELINKS: every junction or symbolic link in TEMP, `tmp`, `.tmp`, the data TMP slot, the worktrees and the scratch copies whose target is live data. FAIL, with the command that removes the link and leaves the data. The nightly backup runs it too. Never goes inside a link; read-only |
| (`tools/backup_tools/restore_backup.py`) | PASS.BACKUP.RESTORE: restores the newest whole nightly backup in full into `D:\backups\restore_test`, compares each repository's commit with the manifest, counts the records of the BBS, login and 25 other tables with the engine, then removes the folder. FAIL when anything differs or the newest whole backup is over 3 days old. Metric = tables read with the right count |
| `bloat_audit.py` | PASS.BLOAT: reads every LMDB index file under the data root and reports space reserved but unused, and freed pages a BUILDLMDB would give back. Read-only, seconds, no engine. Metric = MB reserved but unused |
| `bloat_compare.py` | the comparison behind PASS.BLOAT, run by hand: the same rows and indexes loaded into one engine (`sqlite`, `duckdb`, `mssql`, `lmdb`, `access`, `x64base`), rows and indexes sized apart. Writes only under `--work`; `mssql` uses a scratch database it drops |
| (`run_passes.py` `check_temp`) | PASS.TEMP (AIF-204 A5): runs the CLEANUP agent as a dry run (`AGENT CLEANUP TEMP DAYS n`, then `TRASH`) through the engine and reports old temp files and kept trash runs. Never APPLY: moving stays a person's step. REVIEW past `files_review`, `mb_review` or `trash_review`; FAIL only when the agent's lines are missing. Metric = old files |
| `bloat_reference.csv` | the comparison's results, one row per engine and scale, with date and source |
| `portal_audit.py` | PASS.DOCS.LINKS (`links`): repo paths cited by labtalk/, docs/manuals/, .claude/skills/ and the root portal files that do not resolve, one finding per citing document (moved / deleted / never / widow; reuses `check_cited_paths.py`). PASS.TIER0 (`tier0`): Tier 0 snapshot age (stale past `age_review` days) and the byte budgets of the seeds `check_seed_budget.py` guards (FAIL over, REVIEW when tight) |
| `schema_audit.py` | PASS.SCHEMA.CHECK: every dogfood table registered, seeded and documented field by field; `--suggest`, `--write-catalog` |
| `upkeep_audit.py` | PASS.PRQUEUE (PR queue: conflicts, red checks, stale or draft PRs, out-of-order merges; records the `SYSQ*` ledger, QUEUE `pr`, daily), PASS.DEVQUEUE (dev queue, AIF-208: lint, broken dependencies, DOING with no PR, rulings waiting; records the `SYSQ*` ledger daily) and PASS.WORKTREE (uncommitted edits in the checkout: safe to clear, stale, hook files). Thresholds are `name=N` words in `passes.csv` ENTRY |
| (`tools/recipes/run_recipe.py`) | PASS.RECIPES.DAILY and PASS.RECIPES.WEEKLY: the benchmark recipe book cooks its daily or weekly tier (`pass_check`); a wrong answer is FAIL, slower than the band is REVIEW |
| `service_calendar.csv` | the first-due Monday of each SERVICE pass, two weeks apart; after its first run a pass moves by its cadence |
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

## The schedule (2026-12-17)

- **Checks** run in the daily `x64base Pass Runner` task (07:15 PT), each on its own
  cadence (`daily`, `weekly:mon`, ...).
- **Jobs with their own task** (`RUNNER task:<name>`: daily reports, the weekly contract
  audit, the backup, the Copilot bridge) are not run again. `PASS.WATCH` records each new
  run of theirs as a run row.
- **Service passes** are started by the weekly Claude service run (Mondays). Git is their
  ledger: the pass's commit carries a `Pass: PASS.<ID>` line, and it counts as done once
  merged into `development`.

The weekly Claude service run, step by step (an agent with no context can follow this):

```bash
git fetch --shallow-since=2026-12-10 origin development
python3 tools/passes/run_passes.py service-due --ref origin/development
python3 tools/passes/run_passes.py service-due --ref origin/development --pick --skip <ids already in an open PR>
```

1. Open PRs whose body has a `Pass: PASS.<ID>` line are "already in an open PR": pass those
   ids to `--skip`. `none` = stop and report that nothing is due.
2. Otherwise do that ONE pass as its `passes.csv` row says (TITLE, READS, LANDS), on a branch
   `claude/pass-<id>-<yyyymmdd>` from `development`, within the house rules (`CLAUDE.md`).
3. Every commit message of the pass ends with the line `Pass: PASS.<ID>`; the PR body
   repeats it. The owner merges; the next run of the calendar sees it.

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\passes\run_passes.py service-due --ref origin/development
```
