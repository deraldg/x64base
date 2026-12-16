# Pre-Push Gate -- Mechanism Reference V1

    status      : review-needed -- reference, derived from source 2026-08-01,
                  re-derived from HEAD ecf15a700 on 2026-12-06 (see amendment)
    authority   : tools/staging/prepush_gate.py IS the authority. This document
                  describes it; where they disagree, the source wins and this
                  document is wrong.
    policy home : AI_PORTAL.md "Pre-Push Gate" (the rule and the why)
    this doc    : the mechanism (order, severities, triggers, exit codes)
    explanation : docs/manuals/developer/dev/dev-40-gates-and-jobs.md (DEV-40)
                  -- hooks, the gate, the supporting tools and the scheduled jobs

---

## Amendment 2026-12-06 (AIF-181 slice C, dev-40)

The 2026-08-01 edition described thirteen steps at line numbers read from
`99b32f5e6`. By `ecf15a700` the gate had grown to roughly thirty checks, the
HARD `index.lock` check had been REMOVED from the gate (R138; it is now run by
hand, sec 2a), and every `:line` cite below had moved. Sections 1-5, 7-9 and 12
were re-derived from the COMMITTED file at `ecf15a700` (1205 lines). Line
numbers are for that commit.

**Landed 2026-12-16 (was pending).** On 2026-12-06 the working tree of the
development clone carried an uncommitted edit to `prepush_gate.py` by another
session that adds two stages after the seed budget -- progress-authority age
(ADVISORY, `tools/staging/check_progress_authority_age.py`) and the
fullstack_docs test suite (HARD, `tools/fullstack_docs/run_fullstack_tests.py`,
override `X64BASE_ALLOW_TESTFAIL=1`). Both stages, both scripts and the suite
fixes they depended on were committed together on 2026-12-16 (lane
`claude/aif-156-fullstack-gate-stages`), keeping the file's `@dottalk.file`
banner, after the suite was measured green on a clean clone (267 tests, 0
failures). Line numbers below are still those of `ecf15a700`.

---

## 0. Why this document exists

`AI_PORTAL.md` "Pre-Push Gate" states the rule. The gate as implemented runs
many more checks than the policy names, across several families, so an agent
reading the policy alone cannot predict a block.

This document carries the mechanism only. It deliberately restates no doctrine.

---

## 1. What it inspects, and the trap in that

```
default:    git diff --cached --name-only --diff-filter=ACMR      (prepush_gate.py:292)
--range R:  git diff --name-only --diff-filter=ACMR R             (prepush_gate.py:290)
```

**It reads the STAGED INDEX, not the working tree.** An edit you have made but
not staged is invisible to the gate, will not be reported, and will not be
committed. A green gate says nothing about unstaged work.

**`--diff-filter=ACMR` covers Added, Copied, Modified, Renamed. Deletions are
NOT inspected.** A commit that only removes files passes every content check
trivially.

Corollary worth internalising: the gate answers *"is what I am about to commit
acceptable?"*, never *"is what I changed committed?"* Those are different
questions and only `git status --short -uall` answers the second.

**It runs at COMMIT time.** `.git/hooks/pre-commit` calls it; `.git/hooks/pre-push`
does not (the file's own docstring, `:15-26`). The name is historical.

---

## 2. Execution order

Order matters because the first failure can short-circuit everything after it.
Severity: HARD sets exit 2; ACK sets 3 only if nothing harder is set; ADVISORY
prints and never changes the exit code.

| # | Check | Severity | Runs when | Source |
|---|---|---|---|---|
| 0 | `--install-hook` | n/a, exits | flag given | `:515` |
| 1 | **repository role guard** | **HARD, short-circuits** | always | `:518` |
| 2 | collect paths; empty set exits 0 | n/a | always | `:525-529` |
| 3 | list staged paths by name | info | 15 paths or fewer | `:547` |
| 4 | **TIER0_STATE.md is the only staged file** | **HARD, returns** | staged index only, unless acknowledged | `:571` |
| 5 | hard-block classification | **HARD** | always | `:580` |
| 6 | data/fixture churn | ACK | always | `:591` |
| 7 | mass change (> 60 paths) | ACK | always | `:603` |
| 8 | embedded UTF-8 BOM | **HARD** | C/C++ files in set | `:612` |
| 9 | AIF-number collision (`tools/coordination/aif_collision_gate.py`) | **HARD** | unless `--skip-aif` | `:626` |
| 10 | AI report-audit (`labtalk/ai_portal/audit_trail.py`) | **HARD** | set touches the report surface, unless `--skip-report-audit` | `:636` |
| 11 | portal feed contract (feeds, assertions, status `--check`) | ADVISORY | set touches the feed surface | `:647-650` |
| 12 | normalization: refcheck / normcheck / edrefcheck | ADVISORY (HARD with `--strict-norm`) | set touches the command surface, unless `--skip-norm` | `:661` |
| 13 | house style (added lines) | **HARD** | unless `--skip-portal` | `:712` |
| 14 | version coherence | **HARD** | unless `--skip-portal` | `:730` |
| 15 | mandatory set tracked | **HARD** | unless `--skip-portal` | `:741` |
| 16 | Session Log row | ADVISORY | unless `--skip-portal` | `:752` |
| 17 | cited paths | ADVISORY | unless `--skip-portal` | `:790` |
| 18 | header reachability | ADVISORY | unless `--skip-portal` | `:841` |
| 19 | field-write callers | ADVISORY | unless `--skip-portal` | `:865` |
| 20 | append callers | ADVISORY | unless `--skip-portal` | `:893` |
| 21 | x64 memo slot predicate (R149) | **HARD** | unless `--skip-portal` | `:923` |
| 22 | register row dates (R152) | **HARD** | unless `--skip-portal` | `:951` |
| 23 | soak evidence | **HARD** | unless `--skip-portal` | `:972` |
| 24 | published site artifacts | **HARD** when a fact moved, ADVISORY when only the stamp is behind | unless `--skip-portal` | `:1004` |
| 25 | manual link integrity | **HARD** | unless `--skip-portal` | `:1037` |
| 26 | self-declared byte budgets | **HARD** | unless `--skip-portal` | `:1046` |
| 27 | open items past NEXT LOOK | ADVISORY | unless `--skip-portal` | `:1065` |
| 28 | R-number collision | **HARD** on a collision, ADVISORY on the backlog | unless `--skip-portal` | `:1105` |
| 29 | new intake rows cite a claimed AIF | **HARD** | unless `--skip-portal` | `:1118` |
| 30 | AI orthogonality (6b) | **HARD** (stale allowlist line ADVISORY) | unless `--skip-portal` | `:1140` |
| 31 | publication receipt fresh (`generate_public_manifest.py --check`) | **HARD** | only when `MANIFEST.txt` is staged, unless `--skip-portal` | `:1169` |

Every script in steps 13-31 is run through `_run_portal_check` (`:429`): the
script path is relative to the repository root, and the step names its own file
in the source line cited.

### 2a. What is NOT in the gate any more

**The stale `index.lock` check was removed (R138).** The hook runs inside a
commit git has already begun, so `.git/index.lock` is always present and always
git's own; the check could only ever see the one innocent lock (`:679-707`).
Run it by hand when a commit has already failed on a lock, or at session start:

```
python tools/staging/check_sandbox_git_guard.py --lock-only
```

**Step 1 short-circuits.** If the repository role guard fails, `main()` returns 2
immediately and **nothing else runs**. A sandbox mount fails here, which is why
an agent on a mounted copy sees only that one line.

**Step 4 returns.** A staged set that is exactly `labtalk/ai_portal/TIER0_STATE.md`
is an accidental re-run of a commit that already succeeded; the gate returns 2
without running the rest (`:89-129`, `:571`).

**A hard block does not stop the run otherwise.** Steps 5 onward set `exit_code`
and continue, so one invocation reports every problem. `exit_code = 2` dominates
a previously-set 3; an ACK only sets 3 `if exit_code == 0` (`:600`, `:609`).

---

## 3. Exit codes

| Code | Meaning |
|---|---|
| 0 | clean, or every ACK acknowledged |
| 2 | hard-blocked, or a configured portal check did not complete (`cli()`, `:1190-1202`) |
| 3 | ACK needed (`--allow-data` / `--allow-mass`) |
| 4 | usage or git error (git absent, git command failed) |

---

## 4. The conditional sub-gates -- why sections appear and vanish

Several sub-gates run only when the change set touches their surface. This is why
two consecutive runs can print different sections, which reads as
non-determinism and is not.

**AI report-audit** (`:636`) runs only if some path starts with one of
`REPORT_SURFACE_PREFIXES` (`:203`):

```
docs/maintenance/SESSION_CLOSEOUT_
docs/maintenance/external_ai_intake/
labtalk/ai_portal/
labtalk/registries/ai_report_audit.yaml
labtalk/registries/ai_report_index.yaml
labtalk/registries/projects.yaml
```

**Portal feed contract** (`:647`) runs only if some path starts with one of
`PORTAL_FEED_SURFACE_PREFIXES` (`:219`): the feed contract and lane documents,
the three feed scripts and their tests, the feed/assertion registries and the
generated status reports.

**Normalization guards** (`:661`) run only if some path starts with one of
`NORM_RELEVANT_PREFIXES` (`:257`):

```
include/   src/cli/   src/ext/   src/help/
dottalkpp/data/metadata/   tools/fullstack_docs/
```

**The publication receipt check** runs only when `MANIFEST.txt` itself is staged
(`:1169`). Between promotions the receipt is expected to trail the tree.

Many portal checks also scope themselves to the change set and print
"nothing to check" when it misses their surface (cited paths, header
reachability, row dates, soak evidence, Session Log row, AIF claimed).

---

## 5. Classification (steps 5-8)

**HARD BLOCK** (`:133-167`) -- build trees and binaries:
directory segments `/CMakeFiles/`, `/build-msvc/`, `/_tvision_local/`;
path prefixes `build/ out/ dist/ bin/ obj/`;
prefix globs `build-* build_* cmake-build-*`;
suffixes `.exe .dll .lib .pdb .obj .ilk .exp .pch .sln .vcxproj* .recipe .tlog .lastbuildstate .mdb`;
basenames `CMakeCache.txt cmake_install.cmake CTestTestfile.cmake build.ninja`.

**ACK / data fixtures** (`:170-186`) -- suffixes `.dbf .dbt .fpt .cnx .cdx .inx .mdx`,
or any path containing `/data/{dbf,indexes,lmdb,help,metadata,manuals}/`.
Cleared with `--allow-data`, which means *the task named this mutation*.

**Mass change** -- more than **60** paths (`MASS_CHANGE_THRESHOLD`, `:76`).
Cleared with `--allow-mass`.

**Embedded BOM** (`:266-270`, `:338`) -- a UTF-8 BOM at any offset **after
byte 0** in a staged `.h .hpp .hh .hxx .ipp .inl .c .cc .cpp .cxx`. Byte 0 is
legal; mid-file is the AIF-062 regression that breaks MSVC with C3872/C2014.

---

## 6. House style, and the whole-file trap

`check_house_style.py` checks **ADDED LINES ONLY**. The existing non-ASCII
backlog never blocks anyone; new violations become impossible.

**The trap:** staging a previously-**untracked** file makes *every* line an added
line. Correcting one word in an untracked document therefore submits the entire
document to the check, and it will be blocked for characters you did not write.

That is the gate working correctly. The right response is almost never to
sanitise someone else's document -- it is to unstage it, because tracking a
document you did not author is a separate decision from fixing a typo in it.

---

## 7. Missing versus broken -- a real asymmetry

**A missing sub-script is skipped, never fatal.** `_run_portal_check`
(`:429-456`) prints `(skipped: <path> not present)` and returns 0 when the script
does not exist; `run_aif_collision_gate` (`:350`), `run_report_audit_gate`
(`:367`) and `run_normalization_guards` (`:381`) each skip a missing script the
same way. The rationale is argued in the docstring: the portal checks are newer
than the gate, and hard-failing because an optional check is absent would wedge
exactly the people it protects. The consequence is that a stage whose script is
untracked runs on one clone and is silently absent on another.

**For portal checks, a script that EXISTS and exits outside its declared set is
now a gate failure** (fail-closed, 2026-09-16): `_run_portal_check` raises
`PortalCheckExecutionError`, and `cli()` reports
`BLOCKED -- a configured portal check did not complete` (`:1190-1202`).

**The report-audit and normalization calls still read any non-zero as a finding.**
`run_report_audit_gate` returns the subprocess exit code and `:636-641` renders
any non-zero as:

> BLOCKED -- AI report-audit found hard findings (a closeout is missing its
> `ai_report_audit` envelope, or a report id is duplicated).

Observed 2026-08-01: `audit_trail.py` exited non-zero with
`ModuleNotFoundError: No module named 'yaml'`, and the gate reported the message
above. **Neither named cause was true.** The validator never ran. Still open for
those two call sites; see sec 11 defect 1.

---

## 8. Hook installation, and which Python runs

```
python tools/staging/prepush_gate.py --install-hook
```

delegates to `repository_role_guard.py --install-hooks` (`install_hook`, `:412`).
That writes **both** hooks:

- `.git/hooks/pre-commit`: `repository_role_guard.py`, then `prepush_gate.py`.
- `.git/hooks/pre-push`: `repository_role_guard.py --pre-push` reading git's
  update records, then a preserved `pre-push.x64base-preserved` if present
  (an existing unmanaged pre-push, such as git-lfs's, is moved aside to that
  name on first install).

Both are `/bin/sh` and select the interpreter as:

```sh
PY="$(command -v python3 || command -v python)"
```

**`python3` is preferred.** On Windows that frequently resolves to a *different*
interpreter than the `python` on the PowerShell PATH -- and therefore a different
site-packages. A gate that passes when run by hand and fails under the hook is
this, not a code difference.

**The hook runs the WORKING-TREE `prepush_gate.py`**, not the committed one. An
uncommitted edit to the gate changes what every commit in that clone is checked
against (see the amendment).

**Re-running `--install-hook` rewrites pre-commit whole and drops the
tier0-refresh block** that `tools/staging/refresh-tier0.ps1 -InstallHook`
appends. Re-run `refresh-tier0.ps1 -InstallHook` afterwards.

Hooks are not version-controlled. `--install-hook` is per-clone, per-worktree.

---

## 9. Flags and environment overrides

| Flag | Effect |
|---|---|
| `--range R` | inspect a commit range instead of the staged index |
| `--allow-data` | acknowledge intentional data/fixture changes |
| `--allow-mass` | acknowledge a change set over 60 paths |
| `--allow-tier0-only` | acknowledge a commit whose only staged file is TIER0_STATE.md |
| `--strict-aif` | promote AIF ledger/intake reconciliation to hard failure |
| `--skip-aif` | skip the AIF-number collision gate |
| `--skip-report-audit` | skip the portal report-hygiene gate |
| `--skip-norm` | skip refcheck/normcheck/edrefcheck |
| `--strict-norm` | promote catalog drift to a hard block (exit 2) |
| `--skip-portal` | skip every check in steps 13-31 |
| `--install-hook` | install managed commit + push hooks, then exit |

The hook calls the gate with **no arguments**, so the three acknowledgements are
also read from the environment (`:502-513`), announced on stdout, and never
bypass a hard block:

| Variable | Same as |
|---|---|
| `X64BASE_ALLOW_MASS=1` | `--allow-mass` |
| `X64BASE_ALLOW_DATA=1` | `--allow-data` |
| `X64BASE_ALLOW_TIER0_ONLY=1` | `--allow-tier0-only` |

`X64BASE_ALLOW_STAGING_BRANCH=1` is read by `repository_role_guard.py`, not by
the gate.

`git commit --no-verify` bypasses the hook entirely. Legitimate when the gate has
been run standalone against the same staged set and passed -- record why in the
commit message.

---

## 10. Severity design

The AIF-082 comment block records the measurement behind the severities:
obligations carrying a gate held 83-94 percent compliance; the one without a gate
held 33. Severities differ deliberately and each is argued in place, notably the
Session Log row -- a closeout landing without one is ADVISORY because "refusing
it would punish the sessions doing the most work."

---

## 11. Known defects

1. **Crash reported as finding** (sec 7). `ModuleNotFoundError` renders as
   "a closeout is missing its envelope, or a report id is duplicated".
   **Narrowed 2026-09-16:** the portal checks now fail closed with a correct
   message; the report-audit and normalization call sites still do not.
2. ~~**The gate emits non-ASCII while enforcing ASCII.**~~ **FIXED 2026-08-12**
   by `member.ai.claude.cowork` as a coworker. `prepush_gate.py` carried
   em-dashes in its own output strings, including the PASS line, which mojibaked
   on a non-UTF-8 console codepage. `check_house_style.py` inspects added
   *documentation* lines, so the gate's own source escaped the rule it enforces,
   though `AI_ENGINEERING_STANDARDS_SEED_V1.md` sec 4 covers scripts too.

   Measured before the fix: 85 non-ASCII bytes across four gate-estate scripts --
   `prepush_gate.py` 57, `aif_collision_gate.py` 10, `session_coordinator.py` 12,
   `audit_trail.py` 6. Repaired with the project's own `ascii_normalize.py`
   (AIF-090), which refused one item as an editorial choice rather than a
   transliteration: `U+2717 BALLOT X` in the hard-block path list. Decided in
   context and by hand as `X`, because the neighbouring marker for an ordinary
   staged path is `=` and the column alignment carries meaning; the tool's
   suggested `no` would have broken both.

   String-only. No control flow, exit code, severity, or classification list was
   touched. Verified after: 0 non-ASCII in all four, all four compile,
   `test_session_coordinator.py` passes, `audit_trail.py` reports
   `enforced=106 valid=106 findings=0` on the live tree, and the collision gate
   still fails in both directions -- `HARD FAIL ... AIF-001` rc=1 on a seeded
   duplicate, `no duplicate AIF numbers OK` rc=0 on the control. Detection
   proven, not assumed, per the seen-it-FAIL rule.

   **Completed 2026-08-13, and the paragraph above was premature until then.**
   The 2026-08-12 pass was left uncommitted, and when it was measured again on
   2026-08-13 the count was not zero: `prepush_gate.py` 14, `aif_collision_gate.py`
   2, `session_coordinator.py` 2 (`audit_trail.py` alone had reached 0). All 18
   were `U+2014 EM DASH`, and **8 of the 14 in `prepush_gate.py` were in output
   strings**, including the PASS line -- so the gate that enforces ASCII printed
   an em dash on every successful run for two days, in full view of every
   session that read its output, this one included. Finished with the same tool
   (`ascii_normalize.py`, no editorial exceptions needed this time; the 18 map
   cleanly to `--`), and the verification above was re-run rather than inherited:
   0 non-ASCII in all four, all four compile, the coordinator test passes, and
   `audit_trail.py` still reports `enforced=106 valid=106 findings=0`.

   NOT re-proven here: the collision gate's failure direction. Proving it needs
   a duplicate AIF number seeded into the live intake queue, and this tree is
   shared with concurrent sessions -- the rc=1 evidence above stands on the
   2026-08-12 run, not on a 2026-08-13 repeat. Flagged rather than quietly
   carried forward, because inheriting someone else's green is how the first
   half of this entry came to overstate itself.

   Recorded because the failure has a shape worth naming: a fix that is real,
   measured, and half-finished reads exactly like a fix that is complete, once
   the summary is written before the last pass. The summary was accurate about
   what was done and wrong about what remained.

3. ~~**`AI_PORTAL.md` "Pre-Push Gate" names two guards; twelve checks run**~~
   **ALREADY FIXED** before this entry was re-read; the pointer landed at
   `AI_PORTAL.md:1019`. This row was stale and is corrected here rather than
   left to mislead the next reader into re-fixing it.

4. **This document went four months stale** (found 2026-12-06). It listed a HARD
   `index.lock` check R138 had removed, and none of its line cites matched. A
   reference that cites line numbers needs a re-derive whenever the gate gains a
   stage; DEV-40 records the census and `capture_dev40.ps1` reruns the checks.

Defect 1 remains open for its two remaining call sites and is deliberately
untouched: distinguishing "guard could not run" from "guard ran and found drift"
is a logic change at the call site and belongs to its owning lane, not to a
passing coworker. It has been observed a second time, on `normcheck_v1.py`,
which dies with `FileNotFoundError` on any clone because
`dottalkpp/data/metadata/SYSCMD.dbf` is unpublished. See
`BETA1_E1_GATE_FALSIFICATION_FINDINGS_2026-08-09.md` sec 7.

Defects 2 and 3 were AIF-082's surface; AIF-100 (gate governance) is the
successor lane and the right home for the registry row and known-bad proof this
fix should become.

---

## 12. Evidence tier

**Source-evidenced.** Every `:line` claim cites `tools/staging/prepush_gate.py`
as committed at `ecf15a700` (re-derived 2026-12-06; the first edition read
`99b32f5e6`, 2026-08-01). The sec 7 crash is **runtime-observed** -- it blocked
a real commit. A read-only run of each sub-check on the Windows host is in
`docs/manuals/developer/evidence/dev-40/`.

Not verified here: the internals of the delegated sub-scripts. This document
describes how they are *invoked* and how their exit codes are *interpreted*, not
what they check.
