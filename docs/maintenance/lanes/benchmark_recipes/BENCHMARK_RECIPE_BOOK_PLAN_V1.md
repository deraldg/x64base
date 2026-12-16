# Benchmark recipe book: plan and proposed rulings (V1)

Lane: AIF-207 (`benchmark_recipes`), claim `coordination/aif/AIF-207.claim`.
Status: rulings R-a..R-l APPROVED as proposed (owner card "Accept all, start R1", 2026-12-16 1:56 PM PT).
R1 built: `tools/recipes/` (see section 8). Written 2026-12-16 (Pacific).
Measured against D:\code\ccode at 0bb031a7d (development, 2026-12-16 1:37 PM PT), read only.

## 1. The idea in plain words

Today every benchmark run is hand-assembled: you pick a run script, pass it a
scale factor, remember which engine copy to point at, remember the traps
(datarun vs `--engine`, a held `bin\dottalkpp.exe`, AppCompat flags), and the
numbers end up in a text report, a results `.md` and, by hand, the Pinocchio page.

A recipe book turns each run into a **named, versioned recipe** that anyone,
a student included, can cook the same way and get comparable results:

| Cookbook word | What it means here | Example |
| --- | --- | --- |
| Recipe | one row in a catalog: what to run and how | `RCP.TPCH.SF0_01.SQLSEL` v1 |
| Ingredients | dataset, generator, scale, seed | TPC-H-derived, DuckDB dbgen, SF 0.01 |
| Equipment | engine flavor and build, oracle, host | lmdb build, DuckDB 2.0.1, Grimwood |
| Method | the steps the runner calls | gen, build, oracle (all existing bundle steps) |
| Serving | what is recorded | verdict counts, per-query times, exe SHA, ledger rows |
| Kitchen | the one runner | `run_recipe.py list/show/run/compare/status` |
| Recipe log | the results ledger, x64 tables | `SYSBENCHRUN`, `SYSBENCHITEM`, queried with SQLSEL |

The main gain is teaching: a student reads a recipe card in the manual, runs one
command, and gets a run row they can compare with ours. The second gain is
honesty: the runner encodes the traps we already paid for, so a wrong run is
refused instead of silently published.

## 2. Prior art in our tree (measured)

Rule: build new only for named gaps. Everything below already exists and the
plan reuses it.

| What | Where | What it gives the recipe book |
| --- | --- | --- |
| TPC-H-derived bundle | `dottalkpp/data/systems/tpch_derived/` (`tpch_bundle.py gen|oracle`, `--sf --engine --per-query --engine-parallel --duckdb-threads`) | Method steps for H. DuckDB oracle, PASS/FAIL/GAP grading, in-session timing |
| SF1 per-query runner | `tpch_derived/scripts/tpch_sf_per_query.py` | Process per query, timeout, peak working set, optional Access column: the "large SF" method |
| Access and RelTalk legs | `tpch_derived/access/`, `tpch_derived/reltalk/` | Optional comparison legs (other "paths") |
| TPC-DS-derived bundle | `systems/tpcds_derived/` (same CLI shape as H) | Method steps for DS |
| TPC-C-derived bundle | `systems/tpcc_derived/` (`tpcc_bundle.py gen|sqlite|snapshot|run|check|replay`, `--w --seed --mini --backend sqlite|engine|odbc --txns`) | Method steps for C; SQLite replay oracle; 3 paths |
| TPC-E-derived read-only | `systems/tpce_derived/` (`tpce_bundle.py standin|load|build|pycheck|inputs|oracle|all`, `--customers --days --count --seed`) | Method steps for E; EGen kept outside the tree (D:\tpc) |
| pseudo-SAP, Chinook, Cascade | `systems/s4style_erp/`, `systems/chinook/`, `systems/cascade_erp/` | SQLite-oracle families, small and fast: good "daily" recipes |
| Run scripts | `run_tpch.ps1`, `run_tpcds.ps1` (`-SF`), `run_tpcc.ps1` (`-W -Txns -NoOdbc`), `run_tpce.ps1` (`-Customers -Days -Standin`), `run_s4style.ps1` (`-SF -Seed`) | The parameters a recipe must hold. Five scripts, five parameter names for "scale" |
| Scheduled passes | `tools/passes/` (`passes.csv` -> `SYSPASS`, append-only `SYSPASSRUN`, `SYSPASSFIND`, `run_passes.py`, verdict words, exit codes 0/3/4/2) | **The pattern to copy**: CSV catalog as source, x64 tables rebuilt from it, append-only run log written through the engine (`Store` class) |
| Demos | `tools/demos/run_demo.py`, `; @dottalk.demo v1` header, CURRENT/DRIFTED | Precedent for a catalog that renders into the manual and for a self-describing header |
| Scale-verb ledger | `docs/maintenance/PINOCCHIO_SCALE_VERB_BENCHMARKS_V1.csv` (121 rows: measure_id, rows, verb, elapsed, correctness, evidence_tier, build_stamp) | Precedent for a measurement ledger with evidence tier and build stamp |
| Accomplishments ledger | `SYSACCOMP`/`SYSACCANCH`, `labtalk/registries/proofs.yaml` | Where milestone runs get anchored (every entry needs a checkable anchor) |
| Pinocchio page | site `docs/engine/pinocchio-benchmarks` | Consumer: Derald's rule "record every run, progression not endpoint" |
| Build matrix | `SYSBUILDOPT`/`SYSBUILDMX` | Vocabulary for "engine flavor" (lmdb, nolmdb, parallel) |
| DDL + IMPORTSQL + BUILDLMDB | engine | How every bundle already builds its tables (dogfood) |
| Check-script rules | memory `check-scripts` | Runner must stage its own exe copy, fail on a held exe, log with `REGRESSION ... QUIET LOG` |
| Reference baseline | tag `comparison-baseline-2026-12-15`, `results/TPC_COMPARISON_2026-12-15.md` | The first "compare against" target |
| Name precedent | `docs/datadict/DDICT_METADATA_RECIPE_BOOK_V1.md` (manual chapter) | "Recipe book" is already a house word for an ordered, repeatable procedure |
| pydottalk | `bindings/pydottalk` | Optional fast read of the ledger from Python |

### Named gaps (the only things to build)

- **G1. No recipe definition.** The parameters of a run live in five scripts,
  under different names, with Grimwood paths hard-coded (`D:\code\ccode`,
  the DuckDB path).
- **G2. Engine choice is inconsistent.** `run_tpch.ps1` and `run_tpcds.ps1`
  build through datarun (the 2026-12-10 launcher trap); `run_tpcc.ps1` and
  `run_tpce.ps1` hard-code `build\src\Release`. Only the Python bundles take
  `--engine`.
- **G3. No queryable results.** Runs end as text reports and hand-written
  `.md`; nobody can ask "show TPC-H SF0.01 engine seconds for the last 20 runs"
  with SQLSEL.
- **G4. No uniform fingerprint.** Exe SHA, commit, host, cores, oracle
  version, flavor and parallel setting are recorded in some reports, not all.
- **G5. The scale-factor policy is a memory note, not a rule the tool knows**
  (small SF day to day, SF1 only at milestones).
- **G6. Students cannot reproduce it.** The method only runs on Grimwood paths,
  and only from PowerShell.
- **G7. No compare step.** Run-to-run drift is about 10% (measured 12-15:
  692 / 667 / 630 s), but nothing says whether a change is inside that band.

## 3. Prior art outside the tree

| Project | What it does | What we borrow | Credit line needed |
| --- | --- | --- | --- |
| TPC kits (dbgen/qgen, dsdgen, EGen) and the TPC run rules | Generators, query templates, power/throughput tests, Full Disclosure Report | The idea of a **disclosure** per run (everything needed to reproduce it). Not the metrics: never QphH/tpmC/tpsE | Already credited (TPC, EGen) |
| DuckDB benchmark runner (`benchmark/*.benchmark`, `benchmark_runner`, regression script comparing two builds) | Text file per benchmark with `name`, `group`, `load`, `run`, `result` sections; runner compares an old and a new binary | Recipe with named sections; **compare two builds on the same recipe** | DuckDB (credited) |
| sqllogictest (SQLite) | Query plus expected result in a text file; record and verify modes | Record a golden answer once, verify later (our oracles already do this live) | SQLite (credited) |
| BenchBase (CMU, formerly OLTPBench) | One XML config per run: scale factor, terminals, mix weights, duration; results folder with summary + raw CSV | Config holds **scale, terminals, mix**; summary + raw detail split | New credit line |
| HammerDB | TPROC-C and TPROC-H: TPC-derived workloads under their own names | Precedent for our "TPC-derived" naming discipline | New credit line |
| ClickBench | One folder per system with install/load/run scripts; results JSON with machine, three runs per query (cold + hot); website rendered from the JSON | **Repeats per query, machine description in the result, page rendered from data** | New credit line |
| pgbench / sysbench | Built-in scripts, `-s` scale factor, rate and duration | Short, memorable scale knob | New credit line if cited |
| ACM artifact badges | "Available", "Evaluated", "Results reproduced" | Student-facing reproducibility levels (optional, R-k) | Cite if used |

## 4. Proposed design

### 4.1 Recipe catalog

`tools/recipes/recipes.csv` is the source (the `passes.csv` pattern). Every run
of the tool rebuilds the x64 table `SYSRECIPE` from it, so they cannot drift.
Adding or changing a recipe is a CSV row and a PR. Changing anything that
affects numbers bumps `VERSION`.

Proposed columns:

| Column | Example | Notes |
| --- | --- | --- |
| RECIPE_ID | `RCP.TPCH.SF0_01.SQLSEL` | family.scale.path |
| VERSION | 1 | bump on any change that moves numbers |
| FAMILY | tpch | tpch, tpcds, tpcc, tpce, psap, chinook, cascade |
| TITLE | TPC-H-derived, SF 0.01, SQLSEL vs DuckDB | shown on the recipe card |
| SCALE | `sf=0.01` | `sf=`, `w=`, `customers=1000;days=10`, `mini` |
| SEED | 20261210 | generator seed where the family has one |
| PATH | sqlsel | sqlsel, sqlsel-per-query, odbc, pipe, reltalk, access |
| FLAVOR | lmdb | from SYSBUILDOPT vocabulary |
| PARALLEL | OFF | OFF, ON, n |
| ORACLE | duckdb | duckdb, sqlite, none |
| ORACLE_THREADS | default,1 | as today's `--duckdb-threads` |
| REPEATS | 1 | runs per recipe cook; median reported when more than 1 |
| TIMEOUT_S | 600 | per query or transaction |
| TIER | daily | daily, weekly, milestone, manual |
| EST_MIN | 2 | expected minutes on Grimwood, shown before cooking |
| EXTERNAL | | e.g. `egen:D:\tpc\egen` (must be outside every work tree) |
| STATUS | active | active, proposed, retired |
| NOTES | | free text; lessons go to Pinocchio footnotes, not here |

The method steps are not in the CSV: each family has one small adapter in the
runner that calls the bundle CLIs that already exist (`tpch_bundle.py gen`,
`oracle --engine ...`; `tpcc_bundle.py gen|run|replay|check`; and so on). The
bundles stay the single owner of their logic.

### 4.2 Runner

`tools/recipes/run_recipe.py` (Python, `.venv312` on Windows, system Python on
Linux, so students on either can cook):

- `list [--tier daily]` and `show RCP...` (prints the recipe card and the exact commands it will run)
- `run RCP... | --tier daily [--engine <exe>] [--milestone] [--dry-run]`
- `compare <run-id|baseline> <run-id>` (per item, flags changes outside the noise band)
- `status` (last run per recipe, like `run_passes.py status`)

Rules the runner enforces (these are the traps we already paid for):

1. Always an **explicit engine copy**: it copies the exe to its own run folder,
   records its SHA256 and `VERSION` line, and never runs through datarun.
   It throws on a held `bin\dottalkpp.exe` and on a leftover engine process.
2. **Tier gate**: `milestone` recipes (SF1, W=1 full, TPC-E 1000x10) refuse to
   run without `--milestone`, and print EST_MIN first. This encodes the
   small-SF-daily, large-SF-at-milestones rule.
3. **One cook at a time** (lock file), because two checks on the same data root
   collided on 2026-12-12.
4. **External kits stay outside**: refuses an EXTERNAL path inside any git work tree.
5. Exit codes follow passes: 0 all OK, 3 a REVIEW (slower than the band), 4 a FAIL (wrong answer), 2 the runner failed.
6. Correctness and speed are separate: a wrong answer is FAIL; slower is
   REVIEW and gets the four-question write-up, never "failure".

### 4.3 Recipe log (results ledger)

Two x64 tables, written through the engine (the `Store` class from
`run_passes.py`, moved to a shared module so both tools use it):

- `SYSBENCHRUN`, one row per cook: RUN_ID, RECIPE_ID, RECIPE_VER, STARTED,
  ENDED (T), HOST, CORES, OS, EXE_SHA, COMMIT, ENGINE_VER, FLAVOR, PARALLEL,
  ORACLE_VER, N_PASS, N_FAIL, N_GAP, ENGINE_S, ORACLE_S, METRIC (e.g. new orders
  per minute, TPC-C-derived), VERDICT, NOTE (M).
- `SYSBENCHITEM`, one row per query or transaction type: RUN_ID, ITEM (Q01,
  NewOrder), VERDICT, ENGINE_MS, ORACLE_MS, PEAK_MB, ROWS, REPEAT.

Students and AIs then ask with SQLSEL, for example
`SQLSEL ITEM, ENGINE_MS FROM SYSBENCHITEM WHERE RUN_ID = '...' ORDER BY ENGINE_MS DESC LIMIT 5`.

The raw files (transcripts, `oracle_report.txt`) stay where the bundles
write them; the run row points to them.

### 4.4 Serving: what reads the log

- Recipe cards in the manual: one generated page per active recipe (like the
  demos catalog), plus a short "How to cook a benchmark" chapter.
- Pinocchio page: the runner drafts the dated progression row from the run
  row (Derald's "record every run" rule); Derald still reviews in dev before
  publish, as today.
- Milestone runs get an accomplishments-ledger anchor (the run row is the
  checkable anchor).
- Later: a `PASS.BENCH.DAILY` row in `passes.csv` cooks the daily tier on a
  schedule. Not in the first phases.

## 5. Phases

| Phase | Scope | Proof |
| --- | --- | --- |
| R0 | This plan; rulings | Derald's answers |
| R1 | `recipes.csv` + SYSRECIPE, SYSBENCHRUN, SYSBENCHITEM, runner, TPC-H adapter only, 3 recipes (SF0.001, SF0.01 daily; SF1 milestone) | Cloud cook + Grimwood check; SF0.01 numbers match a direct bundle run |
| R2 | Adapters for DS, C, E (stand-in and EGen), psap, Chinook; `compare`; baseline import of the 12-15 series as runs | Every family cooks its daily recipe green |
| R3 | Recipe cards in the manual, Pinocchio row drafts, ledger anchors | Full-stack doc push picks them up |
| R4 | Scheduled daily tier as a pass; Linux recipe check in CI | A week of daily rows |

The five `run_*.ps1` scripts stay working throughout; once R2 lands they can
become one-line wrappers around `run_recipe.py` (ruling R-d).

## 6. Rulings (all APPROVED as proposed, 2026-12-16 PT)

Each had a recommendation; the owner accepted every one. "Gold standard unless platinum" applied.

- **R-a. Name.** "Benchmark recipe book", IDs `RCP.*`, tool folder `tools/recipes/`.
  (Avoids "cookbook", already used by the full-stack flush cookbook and the C++ cookbook.) *Recommend: yes.*
- **R-b. Catalog source.** CSV in the tree as source, x64 table rebuilt from it
  (the passes pattern), rather than editing the x64 table directly. *Recommend: CSV source.*
- **R-c. Ledger.** New tables `SYSBENCHRUN` + `SYSBENCHITEM`, separate from
  `SYSPASSRUN` (benchmarks have per-item rows and metrics passes don't). *Recommend: separate tables, shared Store code.*
- **R-d. Bundles.** Runner wraps the existing bundle CLIs; no rewrite. The
  `run_*.ps1` scripts later become thin wrappers. *Recommend: yes.*
- **R-e. Engine.** Always an explicit staged copy with SHA recorded; datarun
  never used for timing. *Recommend: yes (encodes the 12-10 finding).*
- **R-f. Tiers.** daily (SF up to 0.01, TPC-C mini, E stand-in, psap, Chinook),
  milestone (SF1, W=1 full, E 1000x10) needing `--milestone`. *Recommend: yes.*
- **R-g. Repeats.** daily 1 run; milestone 3 runs, median reported, all three
  kept in the log (ClickBench style). *Recommend: yes.*
- **R-h. Noise band.** `compare` flags a change only outside 10% (the measured
  12-15 drift), per recipe overridable. *Recommend: 10% default.*
- **R-i. Where tables live.** `dottalkpp/data/bench/`, gitignored, like
  `data/passes/`; milestone run rows also exported to a committed CSV under
  `tpch_derived/results/` so the evidence is in history. *Recommend: yes.*
- **R-j. First slice.** R1 = TPC-H only, three recipes. *Recommend: yes.*
- **R-k. Student levels.** Optional: label each recipe card with what a student
  can do with it (run it, reproduce our numbers within the band, extend it),
  borrowing the ACM artifact-badge idea. *Recommend: later, after R3.*
- **R-l. Credits.** Add credit lines for BenchBase, HammerDB and ClickBench
  when the design doc lands. *Recommend: yes (house credit rule).*

## 7. Assumptions to check

- Recipes cook on Grimwood first; cloud cooks use the stand-ins already in use.
- The 12-15 comparison series is the reference baseline and can be imported
  as the first runs (R2).
- No engine change is needed for R1; only Python and x64 tables.
- TPC-E with real EGen stays Grimwood-only; its recipe row carries the external path.

## 8. R1 as built (2026-12-16 PT)

- `tools/recipes/recipes.csv`: three recipes, `RCP.TPCH.SF0_001.SQLSEL` and
  `RCP.TPCH.SF0_01.SQLSEL` (daily) and `RCP.TPCH.SF1.SQLSEL_PQ` (milestone, 3 repeats).
- `tools/recipes/run_recipe.py`: `list`, `show`, `run`, `compare`, `status`, `seed`.
  The TPC-H adapter calls `tpch_bundle.py gen` / `oracle --engine` and, at SF 1,
  `tpch_sf_per_query.py`; it builds with `build.dts` through the staged engine, never datarun.
- Tables `SYSRECIPE`, `SYSBENCHRUN`, `SYSBENCHITEM` in `dottalkpp/data/bench/` (gitignored),
  written with the `Store` of `tools/passes/run_passes.py` (imported, not copied).
  Raw reports per run in `dottalkpp/data/bench/runs/<run id>/`.
- Milestone runs also append to `dottalkpp/data/systems/tpch_derived/results/RECIPE_MILESTONE_RUNS.csv`
  (tracked; commit it by PR, ruling R-i).
- Found while building: `tpch_sf_per_query.py` read `Popen._handle`, which exists only on
  Windows, so the per-query runner could not run on Linux at all. Fixed (Linux reads VmHWM
  from `/proc/<pid>/status`); this is gap G6 closing for SF 1.
- Not in R1: other families (R2), `run_*.ps1` as wrappers (R2), recipe cards in the manual (R3),
  scheduled daily tier (R4).

## 9. R2 as built (2026-12-16 PT)

Derald's go: "yes and don't forget cascade erp". Every family now has an adapter and
at least one daily recipe; 13 recipes in all.

| Family | Recipes | Method (existing bundle tools, wrapped) | Oracle |
| --- | --- | --- | --- |
| TPC-H | SF0.001, SF0.01 daily; SF1 per-query milestone | `tpch_bundle.py`, `tpch_sf_per_query.py` | DuckDB |
| TPC-DS | SF0.01 daily; SF1 milestone (draft) | `tpcds_bundle.py` (same shape as TPC-H) | DuckDB |
| TPC-C | W=1 mini pipe daily; W=1 pipe milestone; W=1 mini ODBC weekly (Windows) | `tpcc_bundle.py` gen/snapshot/sqlite/run/replay | SQLite replay + consistency conditions |
| TPC-E | stand-in daily; EGen 1000 customers milestone (kit in `$X64BASE_EGEN_KIT`) | `tpce_bundle.py`; data under `$X64BASE_TPC_DATA`, never in a work tree | DuckDB |
| Chinook (MIT, Luis Rocha) | daily | `chinook_oracle.py --engine` | SQLite |
| Pseudo-SAP (S/4-style, not affiliated with SAP) | SF0.01 daily | `generate_s4style.py`, checks, feeds, `build.dts`, `s4style_oracle.py --engine` | SQLite |
| Cascade ERP | daily | the `SQLSEL_CASCADE` battery script as written, graded by `tools/cascade_erp/aif169/cmp.py` | engine `SQLITE SELECT` in the same session |

- In-session timing everywhere: the Chinook, pseudo-SAP and Cascade runs now set
  `SET TIMER ON`; `tpch_bundle.strip_timer` (shared) takes the ELAPSED lines out before grading.
- `cmp.py` became functions (`grade`) so the recipe runner reuses the battery's own grader;
  its command-line output is unchanged.
- Tracked proof files that bundles rewrite on every run (Chinook and pseudo-SAP proofs,
  TPC-C and pseudo-SAP contracts) are put back byte for byte after a cook; the fresh
  copies stay in the run folder.
- Ledger layout 2: `SYSBENCHITEM.ITEM` is C(40) (TPC-E load-check ids collided at 12);
  an older ledger is rebuilt in place on first use. `SYSRECIPE.SCALE` is C(60).
- `compare` totals only items timed on both sides, so a query that becomes answered is
  not read as a slowdown.
- `import <recipe> --from <folder> --exe-sha <sha>`: older evidence enters the ledger as a
  run, graded by the same parser as a cook (`parse_saved`). Used for the 2026-12-15
  comparison series (`D:\code\ccode\tmp\comparison_2026-12-15`, engine SHA C3A40C85...).
  TPC-C recipes use the same transaction counts as that series (W=1: 100, mini: 200), so
  the baseline and later cooks are the same dish.
- `run_tpch.ps1` and `run_tpcds.ps1` are now thin wrappers: they find the recipe for `-SF`
  and run it (ruling R-d). `run_tpcc.ps1` and `run_tpce.ps1` stay as they are for now
  (they also drive the ODBC leg and the EGen kit by hand).
- Cloud (Linux, 4 cores, engine at development 88a4edf, DuckDB stand-in): every daily recipe
  cooks with no wrong answer. Chinook 14/0/0, Cascade 18/0/0, pseudo-SAP 19/0/0,
  TPC-H SF0.001 23/0/0, TPC-DS SF0.01 100/0/0, TPC-C mini replay PASS, TPC-E stand-in 357/0/0.
- Prior art credited: BenchBase, HammerDB and ClickBench (section 3) for the
  recipe/ledger shape; DuckDB for the TPC-H and TPC-DS generators and oracle; SQLite for the
  replay and SQLite oracles; Chinook (MIT, Luis Rocha).
- Not in R2: recipe cards in the manual (R3), scheduled daily tier (R4).

## 10. R3 and R4 as built (2026-12-16 PT)

Derald's go: "yes" to both R3 and R4.

- **R3, the manual.** `docs/manuals/user/benchmark-recipes.md` (USER-BENCH-01, M4): purpose,
  syntax, an example, the ledger readback with SQLSEL and every field of the three tables,
  scheduled runs, caveats, credits, and one card per recipe. The cards are generated by
  `run_recipe.py cards --write` between markers; `cards --check` and a unit test fail when the
  page and `recipes.csv` disagree. Proofs: the Grimwood R2 run log and a readback script with its
  capture in `docs/manuals/user/proofs/`. The three tables are registered in
  `labtalk/registries/dogfood_tables.csv` with the page as their schema document.
- **R4, the schedule.** No new scheduled task (ruling P-c): two rows in `tools/passes/passes.csv`,
  `PASS.RECIPES.DAILY` and `PASS.RECIPES.WEEKLY`, run by the existing "x64base Pass Runner".
  `run_recipe.py pass_check` cooks the tier in a child process with `--keep-going` and turns each
  non-OK recipe into a finding: FAIL or ERROR is FAIL (BBS + email), REVIEW is recorded only.
- **Compare rules tightened** after Derald's third Grimwood run (2026-12-16 3:09 PM PT): the same
  engine came back 15-60% slower on 7 of 8 recipes while DuckDB slowed too (TPC-DS +18%,
  TPC-E read-only transactions per minute 9,804 -> 6,303). Now a run under 1 s in total is never
  judged on speed, and the oracle's own slowdown is taken off the engine's before the band.
  Daily stays at one repeat.
- **CI.** The repository-policy job on main runs the recipe unit tests and `cards --check`. Cooks
  stay on Grimwood: the CI build has no CDX/LMDB flavor and no oracle CLIs.
- **Found:** OI-097, the Cascade battery does not run on Linux (table name case).
- **Not done:** Pinocchio row (draft in project files only), ledger anchors for the News ledger.
