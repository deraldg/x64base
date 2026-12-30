# DEV-40 Gates and Jobs

```yaml
page_id: DEV-40
title: Gates and Jobs
status: ACCEPTED
review: ACCEPT
accepted_by: member.derald (2026-12-07)
review_note: "Owner accepted without line review, 2026-12-07; Known-gaps decisions remain open."
anchor: ANCHOR-GATES-AND-JOBS
last_verified: 2026-12-06
evidence_classes: [SOURCE, MEASURED]
lane: AIF-181
related_lanes: [AIF-100, AIF-050, AIF-082]
```

What checks a change before it becomes a commit, what checks a push, and what
runs on a clock with nobody at the keyboard: the git hooks, the change-set gate
they call, the tools around it, the Windows scheduled tasks the project relies
on, and the GitHub workflows.

**This chapter was written from the source and from fresh measurements, not
from memory.** Every path, line and ruling below was read out of
`tools/staging/prepush_gate.py`, `tools/staging/repository_role_guard.py`,
`tools/staging/refresh-tier0.ps1`, `labtalk/ai_portal/generate_tier0_state.py`,
`tools/gates/run_gates.py`, `tools/ci/source_policy.py`, the `check_*` scripts
the gate calls, `tools/reports/run_daily_reports.py`,
`tools/reports/build_contract_change_audit.py`,
`tools/reports/check_codex_tracker.py`, the four files in `.github/workflows/`,
the hook files installed in the development clone's `.git/hooks`, and the
scheduled tasks as Windows reports them. **The gate is described as committed
at `ecf15a700`**, and its `:line` cites are for that commit. Other scripts are
cited as of the commit that carries this chapter, which adds `@dottalk.file v1`
banners to several of them and so moves their lines; the function names next to
them will not move.

**Documents this commit corrects**, because they disagreed with the scripts
(same precedent as DEV-39, where the owner ruled to fix stale documents in the
chapter commit): `docs/maintenance/PREPUSH_GATE_REFERENCE_V1.md`, whose stage
table was four months behind the gate and still listed a HARD check that had
been removed, and two facts in `CLAUDE.md` (what `--install-hook` installs, and
when DotTalkBBSD starts).

The measurements are in `docs/manuals/developer/evidence/dev-40/` and were
taken the same day on the Windows host, PowerShell 7, read-only.
`capture_dev40.ps1` there re-runs all of them (section 10).

## 1. Why this exists

The project's rules are enforced in three places, and they are easy to confuse:

```
git commit  --> .git/hooks/pre-commit  --> repository_role_guard.py
                                        --> prepush_gate.py (the change-set gate)
                                        --> tier0-refresh block
git push    --> .git/hooks/pre-push    --> repository_role_guard.py --pre-push
                                        --> git-lfs (preserved hook)
a clock     --> Windows Task Scheduler  --> daemon, daily reports, weekly audit
github      --> .github/workflows       --> build, ctest, release (main and tags only)
```

- **The hooks are per clone.** `.git/hooks` is not tracked and
  `core.hooksPath` is unset, so a fresh clone enforces nothing until someone
  installs them (section 2).
- **The gate runs at commit time**, despite the name. Its docstring says so
  (`prepush_gate.py:15-26`); the AI_PORTAL rule it enforces is called the
  Pre-Push Gate and the gate moved earlier than its rule's name did.
- **The jobs are per host.** They are registered on the Windows machine, and
  no tracked script registers any of them (section 5).
- **CI does not run the house gates**, and no workflow runs on `development`
  at all (section 6).

## 2. Hooks

### What is installed

Measured in the development clone (`hooks_installed.console.txt`):

| Hook | Calls | Installed by |
| --- | --- | --- |
| `pre-commit` | `repository_role_guard.py`, then `prepush_gate.py`, then the tier0-refresh block | `prepush_gate.py --install-hook`, then `refresh-tier0.ps1 -InstallHook` |
| `pre-push` | `repository_role_guard.py --pre-push` with git's update records on stdin, then `pre-push.x64base-preserved` | `prepush_gate.py --install-hook` |
| `pre-push.x64base-preserved` | `git lfs pre-push` | git-lfs; moved aside by the installer |
| `post-checkout`, `post-commit`, `post-merge` | `git lfs ...` | git-lfs |

### How they are installed, and in what order

1. `python tools/staging/prepush_gate.py --install-hook`. This only delegates
   (`install_hook`, `:412`) to `repository_role_guard.py --root <root>
   --install-hooks`, which validates the clone's role first and then runs
   `install_hooks` (`repository_role_guard.py:646`). It writes **both**
   `pre-commit` and `pre-push`. An existing pre-push without the managed
   marker is moved to `pre-push.x64base-preserved` (`:719`) and is called from
   the new one; an existing pre-commit without a recognised marker makes it
   refuse rather than overwrite.
2. `pwsh tools/staging/refresh-tier0.ps1 -InstallHook`. This appends (or
   replaces) a marked `# >>> tier0-refresh >>>` block at the end of
   `pre-commit` (`refresh-tier0.ps1:67`).

**The order matters.** Step 1 writes `pre-commit` whole, so running it again
drops the tier0 block, and step 2 has to be run again after it. Nothing records
this except `PREPUSH_GATE_REFERENCE_V1.md` sec 8, `CLAUDE.md` and OI-058.

Both managed hooks are `/bin/sh` and pick the interpreter as
`PY="$(command -v python3 || command -v python)"`, the fix that made WSL
commits work (`install_hooks` comment). On Windows `python3` is often a
different interpreter from the PowerShell `python`, with different packages.

### The tier0 block

The block runs `generate_tier0_state.py --write`, `git add`s
`labtalk/ai_portal/TIER0_STATE.md`, and prints
`tier0-refresh: TIER0_STATE.md regenerated -- rides in this commit (by design)`.
It runs AFTER the gate, so the gate never inspects the regenerated file, and it
discards its own errors. Two consequences:

- The staged set is never empty, so git's "nothing to commit" can never catch an
  accidental re-run. The gate's TIER0-only check (section 3, step 4) is the
  substitute.
- The block in this clone calls a bare `python`, not the managed `$PY`, so on a
  host with only `python3` it fails silently. `refresh-tier0.ps1` also sets
  `$repo = 'D:\code\ccode'` (`:27`), which is wrong on the travelling card
  clone (OI-059).

### What a hook runs is the working tree

`pre-commit` calls `$ROOT/tools/staging/prepush_gate.py`, the file on disk. An
uncommitted edit to the gate therefore changes what every commit in that clone
is checked against, and a stage whose script is untracked runs in one clone and
not another (section 3, "Pending"; OI-057).

## 3. The commit gate

`tools/staging/prepush_gate.py`, entry `cli()` (`:1190`) -> `main()` (`:459`).
It reads the staged index (`git diff --cached --name-only --diff-filter=ACMR`,
`:292`), or a range with `--range`; deletions are never inspected.

### Stages, in order

Severity: **HARD** sets exit 2; **ACK** sets 3 only if nothing harder is set
and is cleared by an acknowledgement; **ADVISORY** prints and never changes the
exit code.

| # | Stage | Script | Severity | Runs when | Line |
| --- | --- | --- | --- | --- | --- |
| 1 | repository role | `repository_role_guard.py` | HARD, returns at once | always | `:518` |
| 2 | collect paths | -- | empty set exits 0 | always | `:525` |
| 3 | list staged paths by name | -- | info | small sets | `:547` |
| 4 | TIER0_STATE.md is the only staged file | -- | HARD, returns | staged index, unless acknowledged | `:571` |
| 5 | build trees, binaries, IDE files, `.mdb` | -- | HARD | always | `:580` |
| 6 | data and runtime fixtures | -- | ACK | always | `:591` |
| 7 | mass change | -- | ACK | over `MASS_CHANGE_THRESHOLD` (`:76`) | `:603` |
| 8 | UTF-8 BOM after byte 0 in C/C++ | -- | HARD | C/C++ in set | `:612` |
| 9 | AIF-number collision | `tools/coordination/aif_collision_gate.py` | HARD | unless `--skip-aif` | `:626` |
| 10 | AI report audit | `labtalk/ai_portal/audit_trail.py` | HARD | report surface touched | `:636` |
| 11 | portal feed contract | `validate_portal_feeds.py`, `validate_portal_assertions.py`, `build_portal_feed_status.py --check` | ADVISORY | feed surface touched | `:647` |
| 12 | normalization | `refcheck_v1.py`, `normcheck_v1.py`, `edrefcheck_v1.py` | ADVISORY, HARD with `--strict-norm` | command surface touched | `:661` |
| 13 | house style, added lines | `tools/staging/check_house_style.py` | HARD | portal block | `:712` |
| 14 | version coherence | `tools/staging/check_version_coherence.py` | HARD | portal block | `:730` |
| 15 | mandatory set tracked | `labtalk/ai_portal/check_mandatory_tracked.py` | HARD | portal block | `:741` |
| 16 | Session Log row | `tools/coordination/check_session_log_row.py` | ADVISORY | portal block | `:752` |
| 17 | cited paths | `tools/staging/check_cited_paths.py` | ADVISORY | portal block | `:790` |
| 18 | header reachability | `tools/staging/check_header_reachability.py` | ADVISORY | portal block | `:841` |
| 19 | field-write callers | `tools/staging/check_field_write_callers.py` | ADVISORY | portal block | `:865` |
| 20 | append callers | `tools/staging/check_append_callers.py` | ADVISORY | portal block | `:893` |
| 21 | x64 memo slot predicate (R149) | `tools/staging/check_memo_slot_predicate.py` | HARD | portal block | `:923` |
| 22 | register row dates (R152) | `tools/staging/check_row_dates.py` | HARD | portal block | `:951` |
| 23 | soak evidence | `tools/staging/check_soak_evidence.py` | HARD | portal block | `:972` |
| 24 | published site artifacts | `tools/staging/check_site_artifacts.py` | HARD on a moved fact, ADVISORY on a stale stamp | portal block | `:1004` |
| 25 | manual link integrity | `tools/staging/check_manual_link_integrity.py` | HARD | portal block | `:1037` |
| 26 | self-declared byte budgets | `tools/staging/check_seed_budget.py` | HARD | portal block | `:1046` |
| 27 | open items past NEXT LOOK | `tools/coordination/check_open_items.py` | ADVISORY | portal block | `:1065` |
| 28 | R-number collision | `tools/coordination/r_collision_gate.py` | HARD on a collision, ADVISORY on the backlog | portal block | `:1105` |
| 29 | new intake row cites a claimed AIF | `tools/coordination/check_aif_claimed.py` | HARD | portal block | `:1118` |
| 30 | AI orthogonality (6b) | `tools/staging/check_ai_orthogonality.py` | HARD, stale allowlist line ADVISORY | portal block | `:1140` |
| 31 | publication receipt fresh | `tools/staging/generate_public_manifest.py --check` | HARD | `MANIFEST.txt` staged | `:1169` |

"Portal block" means stages 13-31, all inside `if not args.skip_portal`
(`:676`), so `--skip-portal` turns every one of them off. Each is run through
`_run_portal_check` (`:429`). The surfaces for stages 10-12 are the prefix
tuples `REPORT_SURFACE_PREFIXES` (`:203`), `PORTAL_FEED_SURFACE_PREFIXES`
(`:219`) and `NORM_RELEVANT_PREFIXES` (`:257`). Many portal checks also scope
themselves to the change set and print "nothing to check".

A hard block does not stop the run after stage 4: every stage reports, and the
worst exit wins.

### Exit codes

| Code | Meaning |
| --- | --- |
| 0 | clean, or every ACK acknowledged |
| 2 | hard block, or a configured portal check exited outside its declared set (`cli()` catches `PortalCheckExecutionError`) |
| 3 | ACK needed |
| 4 | git missing or a git command failed |

### Acknowledgements and overrides

The hook calls the gate with no arguments, so the three acknowledgements are
also read from the environment (`:502-513`), announced, and never clear a HARD
stage:

| Flag | Environment | Clears |
| --- | --- | --- |
| `--allow-mass` | `X64BASE_ALLOW_MASS=1` | stage 7 |
| `--allow-data` | `X64BASE_ALLOW_DATA=1` | stage 6 |
| `--allow-tier0-only` | `X64BASE_ALLOW_TIER0_ONLY=1` | stage 4 |

Skips: `--skip-aif`, `--skip-report-audit`, `--skip-norm`, `--skip-portal`.
Promotions: `--strict-aif`, `--strict-norm`. `X64BASE_ALLOW_STAGING_BRANCH=1`
belongs to the role guard (`repository_role_guard.py:772`).
`git commit --no-verify` skips the whole hook.

### What is manual, not in the gate

- **The stale `index.lock` check** was removed from the gate (R138; comment at
  `:679-707`): inside a commit the lock is always git's own. Run
  `python tools/staging/check_sandbox_git_guard.py --lock-only` when a commit
  has already failed on a lock, or at session start.
- **`tools/gates/run_gates.py`** (section 4) is invoked by nobody.
- **The TIER0 freshness check**, `generate_tier0_state.py --check`, is not a
  stage; the hook block regenerates instead.

### Missing versus broken

A missing sub-script is skipped with one `(skipped: ... not present)` line and
exit 0 (`_run_portal_check`, `:429-456`; the same in `run_aif_collision_gate`,
`run_report_audit_gate` and `run_normalization_guards`). A portal check that
exists and exits outside its declared codes fails the gate (fail-closed since
2026-09-16). The report-audit and normalization calls still read any non-zero
exit as a finding, so a crashed checker is reported with the wrong cause
(`PREPUSH_GATE_REFERENCE_V1.md` sec 11, defect 1).

### Pending, not in HEAD (another session's uncommitted work) -- LANDED 2026-12-16

Update 2026-12-16: the edit below was committed together with both scripts,
the suite fixes it relied on and the banner kept (lane
`claude/aif-156-fullstack-gate-stages`); a fresh clone now runs the same two
stages. The text below is the 2026-12-06 record.

On 2026-12-06 the working tree held an uncommitted edit to `prepush_gate.py` by
another session. It is NOT described above as gate behaviour, and this chapter
does not touch it. It:

- adds **progress-authority age** (ADVISORY) after stage 26, calling the
  untracked `tools/staging/check_progress_authority_age.py`, which reports NOT
  MEASURED without a site tree (`X64BASE_SITE_ROOT` or `--site-root`);
- adds **the fullstack_docs test suite** (HARD) after that, calling the
  untracked `tools/fullstack_docs/run_fullstack_tests.py`, with a new
  acknowledgement `X64BASE_ALLOW_TESTFAIL=1`;
- **removes the file's `@dottalk.file` banner**, which `ecf15a700` committed.

Because the hook runs the working-tree file, commits in that clone already run
both stages: the owner's log for `ecf15a700` opens with
`fullstack-tests: PASS`, from a stage the committed gate does not have. If the
edit is committed as it stands, the stages land without their scripts and the
banner is lost.

## 4. Supporting gate tools

| Tool | Entry | Invoked by | What it does |
| --- | --- | --- | --- |
| `tools/staging/repository_role_guard.py` | `python tools/staging/repository_role_guard.py [--pre-push] [--install-hooks]` | both hooks; the gate's stage 1 | Declares the roles: `D:\code\ccode` pushes `development`, `C:\x64base` pushes `main`, a clone with local `x64base.role=development`, and a branch cut from `origin/main` (`detect_role` `:141`, `detect_declared_clone_role` `:169`, `detect_branch_cut_role` `:295`). `--pre-push` checks every pushed ref (`validate_push_updates` `:484`). Exit 0, 2 blocked, 4 error. |
| `tools/staging/refresh-tier0.ps1` | `pwsh tools/staging/refresh-tier0.ps1 [-InstallHook]` | manual | Regenerates `TIER0_STATE.md` and checks its stamp; `-InstallHook` writes the tier0 block. |
| `labtalk/ai_portal/generate_tier0_state.py` | `--check` or `--write` | the tier0 block, `refresh-tier0.ps1`, manual | Generates the Tier 0 state projection; `--check` exits 3 when stale. |
| `tools/gates/run_gates.py` | `python tools/gates/run_gates.py [--advisory] [--only census,registry]` | manual | The static drift gates: the `@dottalk.file` census (`source_census.py --strict`) and registry citations (`validate_registries.py --strict`). Strict by default; exit 1 on a failing gate. |
| `tools/staging/check_sandbox_git_guard.py` | `--lock-only` | manual | The lock check removed from the gate. |
| `tools/coordination/session_coordinator.py` | `claim-aif`, `quip`, `status` | manual; its ledger feeds stage 29 | Allocates AIF numbers atomically; `tools/coordination/next_r.py` does the same for R numbers. |
| `tools/ci/source_policy.py` | `python tools/ci/source_policy.py` | the `repository-policy` job in `ci.yml` | Asserts the licensing posture of `LICENSE` and `README.md`. Runs on GitHub, not in a hook. |

**The `check_*` family.** Every script in stages 9-31 carries an
`@dottalk.file` banner; the `invoked_by:` line names the gate (`gate` on the
older ones, `tools/staging/prepush_gate.py` on the three this commit filled in).
Each prints a one-line verdict and uses the exit codes the gate expects of it,
listed in the stage's `_run_portal_check` call. Several are baselined ratchets
(header reachability, field-write callers, append callers): they report what
MOVED against a baseline file rather than a backlog.

**Untracked, not part of the gate at HEAD:** besides the two pending scripts in
section 3, `tools/staging/check_declaration_order.py` (a declaration-order lint
for `src/cli/cmd_regression.cpp`, run by hand) and
`tools/staging/check_untracked_contracts.py` (finds untracked files that carry a
banner) sit untracked under `tools/staging/`, from other sessions.

## 5. Scheduled jobs

Read with `Get-ScheduledTask`, `Get-ScheduledTaskInfo` and
`Export-ScheduledTask` on the Windows host (`scheduled_tasks.console.txt`,
`task_*.xml`). Nothing was registered, started or stopped.

| Task | Trigger | Runs as | Action | Script | Registrar | Last result (2026-12-06) |
| --- | --- | --- | --- | --- | --- | --- |
| DotTalkBBSD | at boot | SYSTEM, highest | `cmd.exe /c` `build\Release\dottalk_bbsd.exe --data dottalkpp\data --port 8765 ...` appending to `D:\code\_bbsd_logs\bbsd.log` | the daemon (DEV-38) | `D:\code\register-bbsd-startup.ps1`, outside the repo | running |
| DotTalkDailyReports | daily 06:30 | the logged-on user, limited | `.venv312\Scripts\pythonw.exe tools\reports\run_daily_reports.py` | `run_daily_reports.py` | none | success |
| DotTalkWeeklyContractAudit | Mondays 07:00 | the logged-on user, limited | `pythonw.exe tools\reports\build_contract_change_audit.py --weekly --notify-bbs --notify-email` | `build_contract_change_audit.py` | none | never run yet |
| AFB-Ollama-Startup | at logon | the user, highest | `wscript.exe D:\code\afb-startup.vbs` | the house Ollama (DEV-38) | `D:\code\register-afb-startup.ps1`, outside the repo | success |
| DotTalkBBSMail | -- | -- | -- | -- | `D:\code\register-bbs-mailcheck.ps1`, outside the repo | **not registered on this host** |
| DotTalkpp Essential Backup | -- | -- | -- | -- | `tools/register_backup_schedule.ps1` (tracked) | **not registered** |

The backup tasks came after this table was measured: `x64base Grimwood Backup`, its hourly
catch-up, and the two for the versioned copies. DEV-54 covers them. The last row above is an
older job; do not register it beside them.

The two report tasks run only while the user is logged on, so a weekend with
the machine at the lock screen still runs them, but a logged-off machine does
not.

### What each writes or sends

- **DotTalkBBSD** writes the shared data root and its log; DEV-38 covers what
  it serves. `start_dtbbsd.ps1` starts and stops it through the task.
- **DotTalkDailyReports** runs `build_open_items_report.py`,
  `build_contract_inventory_report.py` and `check_codex_tracker.py`, each with
  `--daily`. Live pages go to `docs/reports/`; dated snapshots, history rows and
  `run.log` go to `docs/reports/daily/` (gitignored). `check_codex_tracker.py`
  posts one `TRACKER-CHECK` to `board.worklog` every day and emails only when
  Codex's 06:00 tracker run is not OK, which includes a finding with no
  dev-queue number or no owner
  (`docs/maintenance/CODEX_DAILY_TRACKER_TAKEOVER_RUNBOOK_V1.md`). Exit 1 if any
  report failed, which is what the scheduler records.
- **DotTalkWeeklyContractAudit** reads committed content only and writes the
  dated report, JSON, a history row and `run.log` to `docs/reports/weekly/`. It
  posts one summary line to `board.worklog` as the service member
  `member.svc.contract_audit` and emails the summary to the clone's
  `git config user.email`, both best effort. Exit 3 when anything is FAIL,
  LIKELY_STALE or REVIEW.
- **AFB-Ollama-Startup** brings up the isolated WSL Ollama (DEV-38).

**None of the jobs uses an AI.** Each is a plain script; the commits that
added them say "no AI" in their subjects, and the AI orthogonality rule
(`docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md`, "The four layers") requires it.

## 6. GitHub Actions

Triggers only; DEV-39 covers what the release workflow builds and uploads.

| Workflow | Triggers | Runs |
| --- | --- | --- |
| `ci.yml` | push and pull request to `main`; manual | `tools/ci/source_policy.py`, then `core-vcpkg` build and ctest on Windows and Ubuntu |
| `build-windows.yml` | push to `main` or `dottalkpp-core`; pull request to `main` | MSVC build |
| `build-macos.yml` | push to `development` that touches code; push to `claude/macos-*`; by hand | macOS build and ctest; reports only, no ruleset requires it |
| `release.yml` | push of a `v*` tag | the release zip and draft release (DEV-39) |
| `copilot-setup-steps.yml` | manual (and GitHub, before a Copilot agent session) | environment setup only |
| `pay-run-cloud.yml` | push to `pay-run/**`; pull request to `development` that changes the pay run labs; manual | the pay run of the history lessons, and the tests of those labs |

**The compile cache.** `ci.yml` and `build-windows.yml` keep compiled files between runs with
ccache (`tools/ci/compile_cache.py`, `.github/actions/compile-cache`), on `development` and on pull
requests into it. A file is compiled again when its source, a header it includes, the options or the
compiler changed. The first `development` build of each UTC day compiles everything, builds of
`main` always do, and linking and tests are never cached. The run's summary says how many files were
compiled.

**No workflow triggers on `development`**, so the only check a development
push gets is whatever hooks the author's clone has (OI-061). Each workflow's
banner says it runs none of the house gates; whether they should is OI-024
decision 3.

## 7. Testing and evidence

All read-only; all in `docs/manuals/developer/evidence/dev-40/`, each file
starting with the exact command.

| File | What it shows |
| --- | --- |
| `head_and_remote.console.txt` | HEAD, `origin/development` and the live remote agree at `ecf15a700` |
| `hooks_installed.console.txt` | the hooks present, their bodies, `core.hooksPath` unset, no tracked hook path |
| `repository_role_guard.console.txt` | the development role passes |
| `prepush_gate_empty_index.console.txt` | the whole gate against an empty index: role guard, then clean |
| one `.console.txt` per gate script | each check in its default, read-only mode |
| `portal_feed_checks.console.txt` | the advisory feed findings: untracked evidence paths, expired assertions, stale status reports |
| `generate_public_manifest_check.console.txt` | the receipt is stale; the gate only blocks when `MANIFEST.txt` is staged |
| `tier0_state_check.console.txt` | the TIER0 stamp trails HEAD |
| `run_gates_advisory.console.txt` | the static drift gates, advisory run |
| `scheduled_tasks.console.txt`, `task_*.xml` | the tasks, their triggers and last results; exports with author, user id and SID redacted |
| `task_registrars.console.txt` | which tracked scripts register tasks, and the registrars outside the repo |
| `weekly_audit_reportonly.console.txt`, `contract_change_audit_reportonly.md` | the weekly audit run without `--weekly`, without notification and without the HELP drift step |
| `workflow_triggers.console.txt` | the `on:` block of each workflow |
| `check_open_items.console.txt` | the open-items check, due and `--all` |

**Not run, because no read-only mode exists:** the fullstack test suite
(pending and untracked), `refresh-tier0.ps1` (writes the state file and the
hook), `run_daily_reports.py` (writes `docs/reports/`), `--install-hook` and
`--install-hooks`, and the weekly audit with `--weekly` or a notify flag.

## 8. Known gaps

- **The hook runs the working-tree gate** (OI-057). Uncommitted gate edits
  change what commits are checked against, and a stage whose script is
  untracked is skipped silently on another clone. Section 3, "Pending".
- **Reinstalling the hooks drops the tier0 block** (OI-058).
- **The tier0 block calls a bare `python`, and `refresh-tier0.ps1` hardcodes
  `D:\code\ccode`** (OI-059).
- **No tracked script registers an active scheduled task** (OI-060). Two
  registrars live in `D:\code\` outside the repository and the report tasks
  have none, so a second host cannot rebuild the jobs from the tree.
- **No CI runs on `development`** (OI-061).
- **`docs/maintenance/MEMO_OBJECT_CHALLENGE_LANE_V1.md` (sec 9, line 376) says
  DotTalkBBSMail reads the boards daily at 07:30.** It is not registered on this
  host. Left as written; recorded here and in OI-060.
- **`run_daily_reports.py` says to see the schedule note under
  `report.open_items` in `labtalk/registries/portal.yaml` to register the
  task.** That note gives the time and the task name, not a registration
  command. Left as written.
- **The role guard runs twice per commit**, once from the hook and once as the
  gate's stage 1. Harmless, and slower.
- **A misplaced comment in the gate.** Comment block "5. SELF-DECLARED BYTE
  BUDGETS" sits above the cited-paths call, far from `check_seed_budget.py`
  (stage 26), which carries no comment of its own.
- **Untracked check scripts** sit under `tools/staging/` and
  `tools/fullstack_docs/` (sections 3 and 4). Two are wired into the pending
  gate edit; two are not wired into anything.
- **A crashed report-audit or normalization checker is reported with the wrong
  cause** (`PREPUSH_GATE_REFERENCE_V1.md` sec 11, defect 1).
- **Staging carries no hooks** (DEV-39 section 8), so none of this runs in
  `C:\x64base` unless run by hand.

## 9. Where to look

- `tools/staging/prepush_gate.py` -- the gate; its comments argue each stage's
  severity.
- `docs/maintenance/PREPUSH_GATE_REFERENCE_V1.md` -- the gate's mechanism
  reference, re-derived alongside this chapter.
- `docs/maintenance/GATE_GOVERNANCE_LANE_V1.md` -- AIF-100, the charter for
  governing the gate estate.
- `docs/maintenance/AI_SESSION_COORDINATION_PROTOCOL_V1.md` -- the AIF claim
  loop and the anti-collision gates.
- `docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md` -- "The four layers", the doctrine
  behind stage 30.
- `docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md` -- the roles the
  role guard enforces.
- `docs/maintenance/CODEX_DAILY_TRACKER_TAKEOVER_RUNBOOK_V1.md` and the
  `report.*` entries in `labtalk/registries/portal.yaml` -- the daily jobs.
- `coordination/OPEN_ITEMS.md` -- OI-024 (CI and the gates), OI-057 to OI-061.
- DEV-38 (BBS daemon and Ollama), DEV-39 (promotion and release).

## 10. Measuring

No count is stated above; each is one command away. Run from the clone root in
64-bit PowerShell 7, with `$py12 = Join-Path (git rev-parse --show-toplevel)
'.venv312\Scripts\python.exe'`.

| Quantity | Command |
| --- | --- |
| Everything in section 7 at once | `pwsh -NoProfile -File docs/manuals/developer/evidence/dev-40/capture_dev40.ps1 -Out <scratch dir>` |
| Hooks installed | `Get-ChildItem .git/hooks -File \| Where-Object Name -notlike '*.sample'` |
| The stages and their lines | `git show HEAD:tools/staging/prepush_gate.py \| Select-String '_run_portal_check\('` |
| Uncommitted change to the gate | `git diff --stat HEAD -- tools/staging/prepush_gate.py` |
| One check, read-only | `& $py12 tools/staging/<check>.py` (default mode of every check in stages 13-30) |
| The whole gate | `& $py12 tools/staging/prepush_gate.py` (staged index; see the warning below) |
| Scheduled tasks and last results | `Get-ScheduledTask -TaskName DotTalk* \| Get-ScheduledTaskInfo` |
| Workflow triggers | the `on:` block of each file in `.github/workflows/` |

**Rerunning safely.** `capture_dev40.ps1` is read-only and writes only into its
`-Out` folder. It runs the whole gate only when the staged index is empty,
because with staged paths the working-tree gate may run the pending test suite,
which is not read-only. It runs the weekly audit with `--no-drift` and no notify
flag, so nothing is posted or mailed. Never run `--install-hook`,
`refresh-tier0.ps1` or `run_daily_reports.py` to measure: each writes.
