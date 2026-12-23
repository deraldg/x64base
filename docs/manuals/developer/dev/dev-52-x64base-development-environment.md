# DEV-52 The x64base Development Environment (x64de)

```yaml
page_id: DEV-52
title: The x64base Development Environment (x64de)
status: DRAFT
review: PENDING
anchor: ANCHOR-COORDINATION
last_verified: 2026-12-17
evidence_classes: [SOURCE, MEASURED]
lane: AIF-050
related_lanes: [AIF-082, AIF-193, AIF-195, AIF-208]
related_chapters: [DEV-40, DEV-50]
queue_items: [DQ-0064, DQ-0066, DQ-0067, DQ-0068, DQ-0039]
```

How the project is built, day to day: which script to run, in what order, and
how a change gets from a working tree to `development`. This is the house
process written down, so it does not live only in the owner's head or only in
an agent's session. The owner put it this way on 2026-12-17: "You and I know
all of this together, if either one of us is missing the work suffers."

**This chapter was written from the tree, not from memory.** Every count
below was measured on 2026-12-17 PT at `development` 34952878a with
`.\x64de.ps1 scripts` and `python tools/x64de/check_x64de.py`. If a number
here disagrees with those two commands, the commands are right and this page
is the one to fix.

## 1. What x64de is, and what it is not

| Ruling (owner, 2026-12-17 PT) | Decision |
| --- | --- |
| Name | "x64base development environment", short id `x64de`. The first working name, "DevTalk", was retired as "too cutesy". |
| Nature | A stable process framework: a front door, a registry, and this chapter. Not a RAD IDE ("maybe we will evolve that someday but it is not on our radar"). |
| Placement | A project-wide umbrella. Not a LabTalk campus building. |
| Website | One `/docs/dev/` index page under Developer Resources; no home-page product card. It takes over DQ-0039 (a "Development Environment" section for outside readers). |
| Registry | No new script list. Scripts are described by their own `@dottalk.file` banners; processes by one table, `coordination/X64DE_PROCESSES.csv`. |

The scoping record, with both rounds of Grok's answer, Claude's measured
review and the rulings, is `docs/maintenance/DEVTALK_SCOPING_V1.md`.

x64de sits on top of **Coordination** (AIF-050), the name the tree already
used for how several agents and the owner share one repository. Coordination
owns the pieces (claims, worktrees, the conch, lane PRs, the queues, the
passes), and DEV-50 is its chapter; x64de puts those pieces in the order a
person runs them and says which root scripts are current. The front door for
the pieces themselves is `docs/maintenance/COORDINATION_WORKFLOW_V1.md`.

## 2. The front door: `.\x64de.ps1`

One script at the repo root. It reads the process table and the banners and
holds no process logic of its own.

| Command | What it does |
| --- | --- |
| `.\x64de.ps1` | Lists the processes and how many steps each has |
| `.\x64de.ps1 land` | The ordered steps of one process: who runs it, the command, what proves it worked, a note |
| `.\x64de.ps1 land -Step 2` | One step in full |
| `.\x64de.ps1 build -Step 4 -Run` | Runs that step's command from the repo root and returns its exit code. A leading `python` runs under `.venv312` when it exists |
| `.\x64de.ps1 scripts [-Status S]` | Every tracked root script with the status from its banner |
| `.\x64de.ps1 check` | The registry check (section 5) |

`-Run` refuses a step whose command still has a part in angle brackets, such
as `<lane>` or `<worktree>`, and exits 3. Those steps are copy-and-fill: copy
the command, fill it in, run it yourself. That is deliberate. A landing step
with a guessed lane name is worse than no step.

## 3. The processes

The table is `coordination/X64DE_PROCESSES.csv`, columns
`PROCESS,STEP,TITLE,WHO,COMMAND,SCRIPT,PROOF,NOTE`. Measured: 5 processes,
17 steps (housekeeping added 2026-12-17 PT).

### land -- get a change into `development`

| Step | Command | Proof |
| --- | --- | --- |
| 1 | `.\Dev-Queue.ps1 -Next` | prints one READY item `DQ-nnnn` |
| 2 | `pwsh -NoProfile -File tools/git/New-LanePR.ps1 -Lane <agent>/<lane> -Files <paths> -MessageFile <msg.txt> -Item DQ-nnnn -DryRun`, then without `-DryRun` | the dry run lists exactly the named files; the real run prints the PR URL |
| 3 | `.\PR-Queue.ps1 -Next` (owner) | the PR is READY or WAIT with its reason |
| 4 | `.\Sync-Development.ps1 -DryRun`, then the real run (owner) | the tree ends at `origin/development` |

What sits under each step is the Coordination workflow, condensed for a
developer in **DEV-50 "Coordination: Queues, Landing and Upkeep"**: the dev
queue and its states (section 2), landing by pull request, the PR queue and
batches, which land several pull requests with one merge (section 3), and the conch, the lease that lets one landing at a time touch a
shared repository (section 4). This chapter does not restate them. Two
things to know at the keyboard: `development` and `main` are PR-only for
everyone, the owner included, and the PR body line `Item: DQ-n` is what ties
a pull request to its queue item.

From a cloud container the same flow runs by hand: own clone, lane branch,
push, open the PR through the GitHub API. Never run mutating git over the
`D:\code\ccode` mount. The cloud version is in the lane workflow doc,
section "The flow in a cloud thread".

### sync -- bring the shared tree up to date

| Step | Command | Proof |
| --- | --- | --- |
| 1 | `.\Sync-Development.ps1 -DryRun` | lists what would be cleared; changes nothing |
| 2 | `.\Sync-Development.ps1` | HEAD equals `origin/development` |
| 3 | `.\Sync-SetAside.ps1 -DryRun`, then the real run | ends at `origin/development` with other lanes' uncommitted edits restored |

Step 3 is for the shared tree that several sessions use at once: it backs
other lanes' uncommitted edits up to `%TEMP%` first, then restores them.

### build -- build and prove the engine

| Step | Command | Proof |
| --- | --- | --- |
| 1 | `cmake --build build --target dottalkpp --config Release` | `build\src\Release\dottalkpp.exe` is newer than the last source change |
| 2 | `.\build.ps1 -Config Release -NoTests` | `build.ps1` prints Built OK |
| 3 | `.\datarun.ps1 -CommandLines 'REGRESSION CURATED SUITE'` | every spec PASS |
| 4 | `python tools/gates/run_gates.py` | All gates pass |

Step 1 is the fast path (owner rule 2026-12-10: build `dottalkpp` plus the
lane's own targets in the existing build directory, not every test exe).
Step 2 is for configuration changes or many targets. `datarun.ps1` stages
the newest Release build before it runs, so step 3 tests what step 1 built.
The gates in step 4 are described in DEV-40.

### docs -- the full-stack documentation run

| Step | Command | Proof |
| --- | --- | --- |
| 1 | `python tools/fullstack_docs/run_fullstack_docs.py --worktree <worktree> --base <sha> [--stages ...]` | each stage writes `tmp/fullstack_run/<run-id>/<stage>/result.json` with PASS; the run stops at the first non-PASS |
| 2 | `.\start-ai.ps1` (owner) | the owner reviews the site on `http://localhost:3000` and says go |

The stages follow the owner's pipeline: mark the source, harvest and curate
with SelfDoc, organize with the MDO, build the manual, the glossary pass, then
the website. Their order and meaning are in the driver's docstring and
`docs/maintenance/lanes/full_stack_documentation/`. **Site changes are
always reviewed in dev before anything is published.**

### housekeeping -- clean up after yourself

| Step | Command | Proof |
| --- | --- | --- |
| 1 | `Get-ChildItem -Force -LiteralPath <scratch-path>` | every path was made in this task, under `%TEMP%` or `D:\code\ccode\tmp`, and none is in the tracked tree or `dottalkpp\data` |
| 2 | `Get-ChildItem -Recurse -Force -Attributes ReparsePoint -LiteralPath <scratch-path>` | prints nothing |
| 3 | size with `Measure-Object -Sum Length`, then `Remove-Item -Recurse -Force -LiteralPath <scratch-path>` | the path is gone; the close-out report lists it with its size |
| 4 | size each test table or database built for the project | the report lists them; nothing is deleted |

Owner ruling 2026-12-17 PT: "housekeeping would imply cleaning up after
yourself", and it supplements the existing housekeeping rules rather than
replacing them. A thread or agent deletes only the throwaway copies, harness
files and build or worktree scratch it made in its own task. Anything it did
not create still needs the owner's per-action OK (2026-12-06), test databases
and data stay until the owner decides (2026-12-15) and are titrated one at a
time, keep or delete, never cleared in bulk (a keeper moves to
`dottalkpp\data\bench` or a `dottalkpp\data\systems` bundle and is registered in
`labtalk/registries/test_schemas.yaml`), and logs are left to the
14-day `wscat_run_*` sweep and the 30-day tmp archive. Every step has a path
to fill in, so `-Run` never runs them. The rule itself is in `AGENTS.md` and
`CLAUDE.md`, section "Clean up after yourself".

## 4. The scripts and their status

Every tracked `*.ps1` at the repo root opens with an `@dottalk.file v1`
banner (`subsystem`, `layer`, `owns`, `project`, `lane`, `owner`, `status`,
`entry`, `invoked_by`). The same banners feed the x64 table `SYSSCRIPT`
(`tools/fullstack_docs/source_census.py --emit-sysscript`), and
`tools/selfdoc/audit_contracts.py --scripts` reports coverage across every
script type.

Measured 2026-12-17 PT: 58 root scripts, all bannered.

| Status | Count | Meaning |
| --- | --- | --- |
| candidate | 29 | current; run it |
| supported | 1 | current and proven by its own soak |
| experimental | 8 | works, not part of a house process (GUI launchers, source flatten tools) |
| review-needed | 9 | the owner decides keep, fix or retire: `Test-All`, `rebuild`, `rebuild_ccode`, `run_all_tests`, `run_all_testsv2`, `run_phase1a_tests`, `run_tests`, `runsmoke`, `shakedown_ccode` |
| retired | 11 | kept for the record; do not run. The banner says why |

Before step 1 (DQ-0066), 18 of 57 root scripts had a banner and there was no
single list. That was the gap this lane was opened for.

## 5. The check that keeps it honest

`tools/x64de/check_x64de.py` (stdlib only) fails when:

1. a tracked root `*.ps1` has no banner, or its banner has no `status`;
2. a process step is missing PROCESS, STEP, TITLE, COMMAND or PROOF, or a
   process's steps are not numbered 1..n;
3. a step's SCRIPT is not a tracked file, or names a retired script;
4. the process table is missing.

It runs as the `x64de` gate in `tools/gates/run_gates.py` (build step 4).
Exit codes: 0 clean, 1 drift, 2 bad arguments or no git. Its tests are in
`tools/x64de/tests/` (the front-door tests need `pwsh` and skip without it).

## 6. Changing x64de

| To | Do |
| --- | --- |
| Add a step or a process | Add a row to `coordination/X64DE_PROCESSES.csv` by PR. The front door needs no change. |
| Add a root script | Give it an `@dottalk.file v1` banner with a `status`, or the gate fails. |
| Retire a script | Set `status: retired` and say why on the line after the banner. A process step may not name it. |
| Add a check on a calendar | A row in `tools/passes/passes.csv` under the Pass Runner, not a new scheduled task (Coordination front door, section 3). |

## 7. Known gaps (2026-12-17 PT)

- `docs 1` has no defaults for `--worktree` and `--base`. Until the owner
  approves defaults, it stays copy-and-fill.
- Nine root scripts await the owner's keep, fix or retire.
- The `registry` gate in `run_gates.py` already fails on `development`, for
  reasons outside this lane (proof citations). `x64de` and `census` pass.
- `prepush_gate.py` will not run in a cloud clone: the role guard refuses a
  root it does not recognise. Cloud PRs say so in their gate table.
- The website `/docs/dev/` page (DQ-0068, second half) is drafted for owner
  review in dev; it is not published.

## 8. Credit

The scoping was handed to Grok (xAI, member `member.ai.grok.xai`), who
answered two rounds on 2026-12-17 PT. The answers are filed verbatim under
`docs/agents/outside/member.ai.grok.xai/`. The owner ruled; Claude
(Anthropic) reviewed the answers against the tree and built the steps.
"Conch" is from William Golding, *Lord of the Flies* (1954). Merge queues are
standard practice (GitHub merge queue, Bors, Zuul); the PR and dev queues
are house-sized, read-only versions of that idea.
