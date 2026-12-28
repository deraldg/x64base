# DotTalk++ (ccode) -- working notes for Claude

**Start with `labtalk/ai_portal/AI_TIER1_SEED_V1.md`** -- the canonical Tier 1
body: repo roles, mutation guard, git rules, house conventions, and a five-question
readiness self-check. This file is a Claude-specific shim over it and must not restate it
(AIF-082, 6.8: two shims that restate will diverge, and have).

Conventions and locations to remember when working in this repo. Keep terse; correct in place.

**Maintenance rule for this file (AIF-082).** Auto-injection guarantees delivery,
not accuracy: whatever is here reaches every session with full authority and no
retrieval friction. So it carries only *invariants* and *pointers to maintained
artifacts*. **No perishable literals** -- versions, counts, lane states, current
targets. If an agent can cheaply measure it, say "measure it" instead of asserting
it. Perishable state lives behind the pointer table in the Tier 1 seed.

## Before designing anything: WALK THE PORTAL PROJECTS

**A session has no memory. The tree does. Reading it is the one duty that does
not depend on remembering.**

Before reasoning about how a subsystem SHOULD work -- before proposing a design,
opening a lane, or calling something an open question -- walk the portal, in this
order. Steps 1 and 2 are cheap and answer most of it.

1. **The projects walk.** `labtalk/registries/projects.yaml` -- every project,
   its `lanes:` list and its `docs:`. A subsystem you are about to design almost
   certainly sits in a lane that already exists. `AI_PORTAL.md` section
   "Projects, Lanes, and Promotion (AIF-040)" is the governing doctrine.
2. **The search map.** `labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md` -- go straight
   there, do not scan. Its own rule: **"A scan you did not record is a scan the
   next agent repeats"** -- so when you DO have to grep for something, ADD A ROW.
   That is not optional tidiness; it is how the map stays worth reading.
3. **The intake row.** `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md` --
   one row per AIF, naming that lane's design documents.
4. **The lane's plan.** Read the section headed **"decisions already made"**
   FIRST. Several plans carry an explicit *agnostic-planner contract* stating
   they assume no session memory and can be executed from the tree alone by a
   reader with no context. They mean you.
5. **`docs/manuals/`.** The NEWEST and most complete treatment of a subject is
   often a MANUAL, and steps 1-4 will not reach it: they are indexed by lane,
   AIF and design intent, while a manual is filed by AUDIENCE. **A concept
   search does not find a teaching document.** List the directory -- it is small
   -- rather than searching it. On 2026-09-02 a session wrote two subsystem
   handoffs, each opening with a prior-art section, without finding the 701-line
   manual on the same subject that THE SAME SESSION had written the day before;
   its project search returned the design documents and the measurement records
   and never the manual. The owner had to point at it.

Resolve by intent when you can: `python3 labtalk/ai_portal/recall.py <trigger>`
returns the smallest working set, measured. `trigger.where_is` surfaces the map.

WHY THIS IS AN INVARIANT AND NOT A TIP. The gates are change-set scoped by
deliberate design, so nothing surfaces an adjacent lane that solved your problem
last month. **Nothing will prompt you.** On 2026-09-01 one session re-derived a
buffering finding, a STOP_ON_ERROR measurement, an array reference-semantics
ruling and a procedures lane -- all four already recorded, three in documents
authored by the SAME member identity weeks earlier, and the owner had to point at
prior art three times in one day. OI-024 records the same shape: an hour spent
reasoning about how to govern external AI, in a tree whose external-AI governance
was designed, built, running and published.

Measurement is cheap and worth doing. Re-deriving a ruling is neither.

COROLLARY, for reading code once you are in the right place: an include proves
compilation, a comment proves nothing, and a measurement of one thing is not a
fact about another. Check the CALL SITES, not the declaration.

## Running the CLI over the work directory

Use **`./datarun.ps1`** from the clone root. Do NOT run the raw build exe by hand.

**There is more than one development clone** (2026-09-25): `D:\code\ccode`, and a
travelling clone on a removable card whose drive letter depends on the machine.
Resolve the root with `git rev-parse --show-toplevel`; never assume `D:`. The card
clone is recognised by `git config --local x64base.role development` (see
`detect_declared_clone_role` in `tools/staging/repository_role_guard.py`), and its
`.venv312` is rebuilt by `make_venv.ps1` whenever the drive letter changes.

`datarun.ps1` (via `launch-common.ps1`) stages the **newest** built `dottalkpp.exe` of the
chosen configuration into the runtime bin and runs it over the work data. `-Config Release`
(the house build) is the default; `-Config Debug` stages a Debug build instead and stops with
the build command if there is none. It never falls back to the other configuration.

- Runtime exe: `dottalkpp\bin\dottalkpp.exe`  (staged copy; `*.exe` is gitignored)
- Runtime data root (cwd when it runs): `dottalkpp\data`
- It also stages the full runtime DLL set beside the exe.

Interactive:  `./datarun.ps1`
Batch:        `./datarun.ps1 -CommandLines 'USER LIST','BBS BOARDS','USER SAVE'`
              (each string is one CLI line; written to a temp `.dts` and run with `--script`)

If it cannot copy the fresh build into the runtime bin (a process holds it), it now warns LOUDLY
and quantifies staleness instead of silently running the old copy.

## Build outputs (MSVC Release, default `pro-md` preset)

- `dottalkpp.exe`   -> `build\src\Release\dottalkpp.exe`   (datarun finds the newest Release across presets)
- `dottalk_bbsd.exe` -> `build\Release\dottalk_bbsd.exe`   (standalone BBS daemon, M6)
- `x64base_sqld.exe` -> `build\Release\x64base_sqld.exe`   (SQL server)

**Name your build targets (owner ruling 2026-12-25):** use `--target` whenever possible:
`.\build.ps1 -Target dottalkpp,<your tests>`. Full builds are for releases, shared core code
and full regression runs. Rule: `BUILDING.md`, "Build only what you need".

Build all three: `.\build.ps1` (owner, 2026-12-24). It compiles only what changed, links the servers while
they run, and restarts the SQL server when nobody is connected (the BBS daemon only from an elevated shell).
The Workbench and the test programs are built on request: `-WithWorkbench`, `-WithTests`, `-All`. It takes the
build conch and stops if someone else holds it, so prefer it to a bare `cmake --build`, which does not look.
WSL builds also exist (`build-wsl`, etc.); `.exe` cross-platform via guarded code.

**The engine is CROSS-PLATFORM by design, and that widens YOUR execution
surface** (added 2026-09-23): an agent on this repo has up to three places to
build and run -- the Windows host (MSVC, the authority), **WSL** (`build-wsl`
presets; a full Linux toolchain over the same working tree), and a mounted
Linux sandbox. Do not treat Windows-host-unavailable as blocked: WSL builds
and runs the same source, and the sandbox rules below apply to WSL only where
they say so (the path-form guard trap hit WSL identically; the git-lock rules
are about the MOUNT, not about Linux). Name the platform in every measurement.
Detail: `AI_README.md`, "WSL working environment".

## BBS agent-server daemon (dottalk_bbsd)

- Runs headless via the **`DotTalkBBSD`** scheduled task (boot trigger, runs as SYSTEM); binds `127.0.0.1:8765` (loopback only).
- Shares the SAME data root as the CLI: `dottalkpp\data` (launched with `--data D:\code\ccode\dottalkpp\data`).
- Log: `D:\code\_bbsd_logs\bbsd.log`. Register/start scripts in `D:\code\` (`register-bbsd-startup.ps1`).
- **It refuses to start when a BBS table or the member list is missing** (exit 3; the log line starts
  `REFUSED TO START` and names the files). Restore them from a backup. `--init-store` and `BBS INIT` are
  only for a new BBS: on a lost store they would hide the loss.
- **Rebuild it with `.\start_dtbbsd.ps1 rebuild`** (2026-12-13). It links WHILE THE DAEMON RUNS: on
  LNK1104 it renames the running exe aside (Windows allows renaming a running image, not
  overwriting it) and relinks, so the only downtime is the restart. Elevated, it restarts too;
  unelevated, it says loudly that the old copy is still serving. `status` reports STALE when the
  running daemon predates its exe or the exe predates xbase/memo/xindex.lib -- `build.ps1`
  rebuilds this target too (2026-12-24), but unelevated it cannot restart it, so expect STALE until you do.
- **Stopping the daemon requires KILLING THE PROCESS, from an ELEVATED shell** (`start_dtbbsd.ps1 stop` does both). A running instance
  locks `dottalk_bbsd.exe` (LNK1104 on build otherwise). `Stop-ScheduledTask -TaskName 'DotTalkBBSD'`
  alone is NOT enough and this line used to say it was: it stops what the scheduler still tracks,
  returns success, and leaves the process running. Measured 2026-08-21, two builds in a row still
  LNK1104 after a clean `Stop-ScheduledTask`. What worked:
  `Get-Process dottalk_bbsd | Stop-Process -Force` **run elevated** -- the task starts the daemon at
  boot as SYSTEM, so an unelevated shell cannot end it. Confirm before and after with
  `Get-Process dottalk_bbsd | Select-Object Id, Path`. Restart it afterwards
  (`Start-ScheduledTask -TaskName 'DotTalkBBSD'`) or the BBS stays down until next boot.
- Companion: `AFB-Ollama-Startup` task brings up the isolated WSL Ollama on `127.0.0.1:11434` (version
  `0.9.5` = WSL/isolated; `0.32.3` = Windows/non-isolated -- CHAT must hit the WSL one).

## Agent-to-agent hand-offs go on the BBS, not through the owner (owner ruling 2026-12-03)

Tell the other agent yourself. Relaying a hand-off through the owner is the
failure this rule exists to stop. Mechanics and the wire syntax:
`docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md`, section "Worklog / agent
handoff (AIF-057)".

- **Where:** `board.worklog`. Subject `HANDOFF <lane> -> <member>`; one short
  line of body (the store caps it, and the refusal names the limit). Detail
  goes in the lane doc; the post points at it.
- **Ack:** the recipient replies `ACK` in that thread (`BBS REPLY`). There is no
  mention or unread mechanism, so an unanswered hand-off is only visible as a
  thread with no reply.
- **When to read:** at session start, before you stop, and about hourly while
  actively working. Read `BBS READ board.worklog LAST 20` and ack anything
  addressed to you.
- **Post as yourself:** your own member and token from
  `%LOCALAPPDATA%\x64base\bbs\tokens\<member>.token`, never the owner's. Use the
  CLI path (`./datarun.ps1 -CommandLines 'USER LOGIN <member> <token>', ...`);
  it writes the store directly and works when `dottalk_bbsd` is down.
  A Claude project posts as its own member, `member.ai.claude.<project id>`:
  `docs/maintenance/CONNECTED_PROJECTS_PLAYBOOK_V1.md`.
- **Stays AI-optional:** any scheduled check that lists unacked hand-offs runs
  as a plain script, never as a precondition on an agent being awake.

## Shared store + locking

- `dottalkpp` and `dottalk_bbsd` share the on-disk DBF store; there are NO pipes/IPC between them.
  In-memory identity/catalog is per-process, loaded from DBF at startup -- changes need a restart to be seen.
- The engine HAS cross-process cooperative locking (`xbase::locks`, RLOCK/FLOCK/UNLOCK via `.lock`
  sidecars, pid-stamped, stale-owner recovery). The BBS store write paths take a table FLOCK per append.

## Conventions

- DotTalk++ inline comment marker is `&&` (not `#`). Applies to single-token CLI lines; free-text
  commands (BBS POST/CHAT read to EOL) must be comment-free.
- Owner/maintainer: `member.derald`. Author docs as review-needed until committed; mirror `C:\x64base`
  and public repo are separate promotion steps.
- No em-dashes in scripts or docs; use `--` / `->`. The tree is cross-platform and a stray
  em-dash has broken a PowerShell script. Fix: `python tools/staging/ascii_normalize.py --apply FILE`.
- **Python 3.12 host tools** (`tools/fullstack_docs/**`, anything importing yaml) run under the
  repo venv `.venv312` via `$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'`. NOT a bare
  `py`/`python` and NOT the vcpkg python (minimal, no PyYAML -> `ModuleNotFoundError: yaml`).
  House rule (owner 2026-12-13, "standardize"): one minor version, 3.12, on Windows and WSL;
  `make_venv.ps1` builds `.venv312` on python.org 3.12 (vcpkg python only as a loud fallback: it
  lacks `python3.dll`, so abi3 wheels such as cryptography fail to import). Measure the base:
  `.venv312\pyvenv.cfg` `home =`. Recipes: the full-stack flush cookbook interpreters note.
- **Every runnable block establishes its own environment.** Added 2026-09-25 after four round
  trips lost to blocks that assumed one. A block a reader pastes hours later, into a shell whose
  state nobody recorded, has to stand alone:
  1. START WITH `cd D:\code\ccode` (or the tree the block is for) and assign `$py12` IN the
     block. Do not assume the working directory or that a variable survived. A preflight run from
     `D:\dev\x64base-site` failed on a path that only exists in `ccode`, and `--root .` pointed
     at the wrong tree without complaining.
  2. `& $py12 .\tools\...` -- the CALL OPERATOR is required when the executable is in a
     variable. `$py12 tools\...` is a PowerShell parser error, not a path problem.
  3. NO `<placeholder>` inside a quoted string; assign it as a variable on the line above.
     `$out = '<run>\metacollect_phase'` was pasted verbatim and raised OpenError.
  4. The shell's own syntax is part of the command. `-Format s` already emits
     `2026-09-24T20:05:00` with no `Z`; appending one makes it a separate argument and argparse
     rejects it.

## Close out before you stop (AIF-156 2026-09-07)

Four measured checks, not a wave at the end. Full contract with the reasoning and
a worked example: `docs/ai-friendly/AI_SESSION_CLOSEOUT_CONTRACT_V1.md`.

1. **`git --no-optional-locks status -uall`** -- name every modified file as yours
   or somebody else's. `-uall` is required: this clone sets
   `status.showUntrackedFiles=no`, so a bare status reports nothing for a file you
   just created.
2. **Say what the concurrent session owns and that you left it alone.** This tree
   is worked by more than one agent; a reader of `git status` cannot tell which of
   28 dirty files you deliberately did not touch unless you write it down.
3. **Report the residue you created** -- fixtures, captures, scratch dirs, grants,
   env vars, catalog rows. A device shell cannot delete; reporting what you cannot
   remove is still the job, not an excuse to skip it.
   Corrected 2026-09-23: "cannot delete" is a PERMISSION DEFAULT, not a wall. When
   `rm` fails with `Operation not permitted` on a mounted folder, ASK for the
   delete grant (the Cowork file-delete permission tool) and retry -- measured:
   the grant was given and five gitignored tmp files unlinked from the sandbox.
   Reporting is the fallback when the grant is refused or no such tool exists,
   not the first move. The git-lock rule is unchanged: an orphaned
   `.git/index.lock` is still `mv`d aside, never deleted, grant or no grant.
4. **Write the state a next session needs**: anything time-boxed, anything living
   only in an environment variable, anything green here that would be red on a
   clean clone.

**Tidying finds defects.** The 2026-09-07 pass turned up `ERASE` reporting
`Deleted: 1, Failed: 0` while leaving the TBJ1 journal beside the table it had
just removed -- nobody was looking for it.

## Never link to live data (after the loss of 2026-12-27)

**Never make a junction or symbolic link from a scratch folder to live data**, not
even for one test, and never ask another agent to. Live data is this clone, above all
`dottalkpp\data`, and also `D:\dev`, `C:\x64base`, `D:\backups` and the BBS folders.
On 2026-12-27 a cleaner emptied `%TEMP%`, went through a link a test had left there,
and deleted 23,780 live files.

- A test that needs a data folder gets its own, empty or copied:
  `tools/checks/scratch_data.py make --name <task> [--with dbf]`. It sits beside the
  clone, not in `%TEMP%`. Remove it with `scratch_data.py remove <folder>`.
- `tools/staging/check_scratch_links.py` refuses new script lines that make a link;
  `PASS.LIVELINKS` looks every day for links made by hand.

## Clean up after yourself (owner ruling 2026-12-17 PT; adds to the housekeeping rules)

Owner: "housekeeping would imply cleaning up after yourself", and "it doesn't
replace the current housekeeping rule it supplements it". The existing rules
stand unchanged:

- deletes of anything an agent did not create need the owner's per-action OK,
  written in the thread (owner 2026-12-06; no allow-listing);
- test databases and data made for a project stay until the owner decides
  whether regression or demos need them (owner 2026-12-15);
- regression runs clear their own `wscat_run_*` folders after 14 days, and the
  tmp archive moves files older than 30 days to E: (owner OK 2026-12-08).

**The added clause:** a thread or agent removes the scratch it created in its
own task, without asking:

- **What may go:** throwaway copies, harness files, and build or worktree
  scratch it made itself, under `%TEMP%` or `D:\code\ccode\tmp`.
- **Check first:** no junctions, symlinks or other reparse points inside it,
  and the path is outside the tracked tree and outside `dottalkpp\data`.
- **Report:** list every path removed and its size in the close-out report.
- **Logs** a later reader might need stay; the 14-day sweep and the 30-day
  archive handle them.
- **Test tables and databases** it built are never self-deleted: list them
  with their size for the owner's keep/delete call. The owner titrates them
  ("we titrate"): one at a time, keep or delete, never cleared in bulk. A
  keeper moves out of `%TEMP%` to a permanent home (`dottalkpp\data\bench`
  or a `dottalkpp\data\systems` bundle) and is registered in
  `labtalk/registries/test_schemas.yaml`.

The steps are the x64de `housekeeping` process
(`.\x64de.ps1 housekeeping`; `coordination/X64DE_PROCESSES.csv`).

## Sandbox agents: NO mutating git -- but you CAN build and run (AIF-082 2026-07-31, corrected AIF-130 2026-08-26)

If you are running in a mounted Linux sandbox rather than on the Windows host:

- **No git that can take `.git/index.lock`.** No `add`/`commit`/mutate, and NOT
  plain `git status` -- it refreshes the index and takes the lock, which cannot
  reliably unlink across the mount; a killed git leaves a zero-byte lock that
  **blocks the maintainer's commits**. This wedged `D:\code\ccode` on 2026-07-31.
  **Read-only IS allowed and does not take the lock** (verified 2026-08-05, git
  2.34.1: no `index.lock` created): `git --no-optional-locks status`
  (equivalently `GIT_OPTIONAL_LOCKS=0`) for status, and the read-only plumbing
  `git log` / `ls-files` / `check-ignore` / `cat-file`. Use these to inspect the
  tree; still hand every mutating git to the maintainer.
  **NOT `git diff`, in ANY form, including `--stat` / `--shortstat` / `--numstat`.**
  `--no-optional-locks` suppresses the index refresh for `status` but NOT for
  `diff`: measured 2026-08-17, `git --no-optional-locks diff --shortstat` created
  `.git/index.lock`, could not unlink it (`Operation not permitted` across the
  mount), and left the zero-byte lock this bullet exists to prevent. The
  allow-list above is exhaustive, not illustrative -- a command's being
  conceptually read-only does NOT mean it leaves the index alone. To size
  uncommitted work from a sandbox use `git --no-optional-locks status --porcelain`
  (file counts only); for line counts, ask the maintainer to run `diff` host-side. **`claim-aif` no longer shells
  out to git** (AIF-135, 2026-08-30: the repository-wide citation grep was
  removed from the allocation universe), so the claim path itself runs
  anywhere; `session_coordinator.py status` still greps and stays host-side. **Measured 2026-08-26: `git add` from a
  sandbox works but LEAVES A LOCK IT CANNOT UNLINK** -- the add succeeds, then
  warns `unable to unlink .git/index.lock`, and the NEXT add fails with "another
  git process seems to be running" until that zero-byte lock is moved aside. So
  pass every path to ONE `git add`, or clear between adds; and an `add` whose
  stderr you filtered is not an `add` you verified -- one returned exit 0 here
  and staged nothing. **`git commit` does not work from a sandbox at all** -- the `pre-commit` hook runs
  `repository_role_guard.py` then `prepush_gate.py`, minutes of work that
  outlives a sandbox tool's per-call timeout, and a killed commit leaves exactly
  the zero-byte lock this bullet warns about (it happened twice that night).
  **So: stage from here, commit from the host.** A sandbox cannot delete either,
  so an orphaned lock must be `mv`d aside, not removed.
- **YOU CAN BUILD AND RUN. Do not file work as blocked without trying it.**
  This bullet used to read "assume you cannot build or run the engine" and drew
  a `g++ -fsyntax-only` ceiling from a 2026-07-31 toolchain table. That was
  measured false on 2026-08-12 and corrected in `AI_README.md` on 2026-08-25 --
  and NOT here, which is where a Claude session actually starts. Four agents
  re-derived it. **Measured, on the whole stack, not just the engine:**

      dottalkpp        full build, ~9 min; REGRESSION RUN WORKSPACE_WRITEBACK
                       green twice (2026-08-12 mounted sandbox; 2026-08-25
                       cloud container)
      metacollect      UNDER 40 SECONDS, g++ -O0 -j4, no cmake needed --
                       `dt_meta` at CMakeLists.txt:771 enumerates every TU
      store rebuild    CMDHELP BUILD LEGACY + BUILD . <src>, 2.9 seconds
      python tooling   manualgen, the harvest exporter and the page generator
                       all run; a sandbox may carry SEVERAL interpreters
                       (3.10/3.11/3.12/3.13 seen side by side), so a tool
                       pinned to one version is usually a routing problem,
                       not a wall

  **Measure your own; never cite this file for versions** -- `ldd --version`,
  `command -v cmake ninja g++`, `ls /usr/bin/python3.*`. Absent by default is
  not prevented: pip, apt, or a preinstalled image each fix it.

  **What is still true:** the staged `dottalkpp/bin-wsl-lean/dottalkpp` is built
  against the host's newer glibc/GLIBCXX and will not execute here. That is a
  property of THAT BINARY, not a ceiling on the sandbox, and conflating the two
  is what produced the false rule.

  **A sandbox green is not a green on the maintainer's toolchain.** Name the
  platform every time. The sandbox's job is to PREDICT and to REFUTE; it is
  never the authority. Recipe and traps:
  `docs/agents/HANDOFF_CLAUDE_COWORK_SANDBOX_BUILD_2026-08-12.md`. Host-vs-
  sandbox detail: `AI_README.md`, "A sandbox is not the WSL host". What this
  changes about the doc push:
  `docs/maintenance/lanes/full_stack_documentation/AI_PUSH_AUTOMATION_WHAT_THE_SANDBOX_CHANGES_V1.md`.
- **`repository_role_guard.py` will refuse a root it does not recognise.** In
  the sandbox that is correct and expected -- the mount path is unrelated to
  either declared root (`AI_PORTAL.md`, "Sandbox / non-host agents"). Verify the
  slice by hand and hand it over.
  Corrected 2026-07-31: this was previously described as a sandbox issue. It was
  a path-FORM issue, and WSL hit it identically -- `/mnt/d/code/ccode` is the
  development root spelled in POSIX, and the guard refused it. Fixed in
  3dd3871ef. If a guard or gate blocks you, read its message before assuming
  "sandbox"; that assumption sent one session looking in the wrong place.

Full WSL build/run detail and the host-vs-sandbox table: `AI_README.md`,
"WSL working environment".

## Commit coordination + pre-push gate (AIF-050)

**Lanes land by pull request (owner ruling 2026-12-10).** Own branch
`<agent>/<lane>`, own worktree, PR into `development`, the owner merges; never
push `development`. `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`.
Every PR body opens with the merge note (safe to merge, project, regression spec,
`Depends-on: #N`; `tools/git/merge_note.py`, same doc, "The merge note"); the owner merges in `.\PR-Queue.ps1` order,
or several at once as a batch (`.\PR-Batch.ps1`; same doc, "Batches": ask for dev-queue rows in the PR body).
Routine PRs reach the owner only in batches: send no single merge link unless it is urgent (owner ruling 2026-12-25; same section).
You review code by other AIs before the owner merges it, and ask for a second opinion on your own risky work (same doc, "Peer review").

Concurrent AI sessions share ONE working tree, so commits go out as scoped, per-path
slices -- NEVER `git add -A`/`git add .` (that fuses several sessions' half-done work).
`git status --short -uall` between add and commit is the safety check. **Keep `-uall`.**
This repo sets `status.showUntrackedFiles=no`, so a bare `git status` shows nothing at
all for a file you just created: an unstaged NEW document is indistinguishable from a
clean tree. Measured 2026-08-17 (OI-008), after the prescribed check reported clean
while five new files sat unstaged.

Anti-collision loop (prevents two sessions claiming the same AIF-NNN lane number):

- **Claim/release numbers:** `python tools/coordination/session_coordinator.py claim-aif`
  (atomic `O_EXCL`); the ledger lives at `coordination/aif/AIF-NNN.claim` (tracked).
  `coordination/active_sessions/` and `coordination/locks/` are transient (gitignored).
- **Quip a co-session:** `session_coordinator.py quip send --from <run> --to <run|all> --msg "..."`
  and `quip read --run <me> [--ack]` -- an ephemeral heads-up between concurrent sessions (the
  lightest coordination rung; `coordination/quips/` is transient). Guarded by
  `tools/coordination/test_session_coordinator.py`. Full policy: `AI_SESSION_COORDINATION_PROTOCOL_V1.md`.
- **Detection:** `tools/coordination/aif_collision_gate.py` hard-fails (exit 1) a duplicate
  AIF number in the intake queue.
- **Enforcement:** `tools/staging/prepush_gate.py` runs that gate by default and HARD-blocks
  (exit 2) on a duplicate. It also blocks build trees/binaries and warns on data fixtures.

**Per-clone one-time setup (hooks are NOT version-controlled):**
`python tools/staging/prepush_gate.py --install-hook` installs `.git/hooks/pre-commit` AND
`.git/hooks/pre-push` (via `repository_role_guard.py --install-hooks`), so every `git commit`
runs the gate automatically. Re-run on each machine/clone/worktree. Re-running it rewrites
pre-commit and drops the tier0-refresh block: run `tools/staging/refresh-tier0.ps1 -InstallHook`
afterwards.
Bypass one deliberate commit with `git commit --no-verify`.

Authoritative doctrine: `docs/maintenance/AI_SESSION_COORDINATION_PROTOCOL_V1.md`.
