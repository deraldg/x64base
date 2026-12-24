# DEV-50 Coordination: Queues, Landing and Upkeep

```yaml
page_id: DEV-50
title: "Coordination: Queues, Landing and Upkeep"
status: DRAFT
review: PENDING
anchor: ANCHOR-COORDINATION
last_verified: 2026-12-23
evidence_classes: [SOURCE, PROCESS]
lane: AIF-050
related_lanes: [AIF-082, AIF-096, AIF-193, AIF-195, AIF-208]
related_chapters: [DEV-39, DEV-40]
summary: "How several AI agents and one owner share one repository: a dev queue picks the next job, pull requests land it in order, a lease lock takes turns, and scheduled passes keep it tidy."
```

"Coordination" is the house name for the way several agents (Claude threads,
Codex, Copilot, Grok) and the owner share one repository. This chapter
condenses it for a developer. It does not replace the maintained documents;
each section points at the one that owns the rules, and where this page and
that document disagree, the document wins. The front door for the whole
workflow is `docs/maintenance/COORDINATION_WORKFLOW_V1.md`.

## 1. Why: many sessions, one tree, one owner

A chat cannot remember itself; the project does. The two Coordination manuals
build on that model (`COORDINATION_ONTOLOGY_TWO_ATOMS_V1.md`, AIF-096): the
*chat* acts and forgets, the *project* records and does nothing on its own, so
every identity and state fact lives as a file under `coordination/`, and a
session's first move is to read those files.

| Path under `coordination/` | Meaning | Lifetime |
| --- | --- | --- |
| `aif/AIF-NNN.claim` | lane number allocation | durable (tracked) |
| `lineage/<run>.yaml` | birth record of a run | durable (tracked) |
| `active_sessions/<run>.yaml` | presence and heartbeat | transient (gitignored) |
| `quips/<run>/*.quip` | one ephemeral note per file | transient (gitignored) |
| `locks/*` | advisory file locks | transient (gitignored) |

The tool is `tools/coordination/session_coordinator.py` (stdlib only):
`wake`, `claim-aif`, `checkin`, `checkout`, `status`, `lock` / `unlock`,
`quip send` / `quip read`. Two invariants a developer must not regress
(`COORDINATION_DEVELOPER_MANUAL_V1.md` section 5):

- **Allocation is atomic and monotonic.** `claim-aif` creates the claim file
  with `O_CREAT|O_EXCL` and takes max+1, never a gap. Grep is never an
  allocator.
- **Report effects, not intentions.** `quip read --ack` prints `acked N of M`;
  `checkout` says so when it cannot remove a presence file.

The flow the rest of this chapter walks, from `COORDINATION_WORKFLOW_V1.md`
section 2:

```
claim -> worktree -> work -> conch -> lane branch + PR -> PR queue -> merge -> sync -> promote
  |                                                        ^
  +--------------------------- dev queue ------------------+
                   upkeep passes watch every step
```

## 2. The dev queue: what to work on next

Source: `docs/maintenance/COORDINATION_DEV_QUEUE_V1.md` (AIF-208, rulings
DQ-a..DQ-h); code `tools/git/dev_queue.py`; wrapper `.\Dev-Queue.ps1`.

- **The truth is a git file**, `coordination/DEV_QUEUE.csv`, edited only by
  pull request (DQ-a). An item is one deliverable step that ends in a PR, id
  `DQ-0001`, never reused (DQ-b). Lanes stay in the intake queue; each item
  names its lane.
- **A second source is read in place**: `coordination/OPEN_ITEMS.md` (DQ-c).
  Every OI row is an item of kind `open_item`, priority P3; a NEXT LOOK date
  that has not arrived means WAIT.

The CSV columns: `ITEM, TITLE, KIND, LANE, PRIORITY, SIZE, DEADLINE, STATUS,
OWNER, DEPENDS, NEEDS_RULING, RAISED, SOURCE, NOTE`.

| Column | Values (from the dev-queue doc) |
| --- | --- |
| KIND | feature / fix / chore / doc / test / check |
| PRIORITY | P1 / P2 / P3, set by the owner |
| SIZE | S / M / L |
| STATUS | open / doing / parked / done / dropped; done and dropped leave the queue; doing needs an OWNER |
| DEPENDS | `DQ-nnnn`, `#N` (a PR), `AIF-nnn` (every live item of that lane), `OI-nnn` |
| NEEDS_RULING | blank, or the ruling it waits for (makes it BLOCKED) |

**Order** (DQ-f): dependencies first, then priority P1-P3, then the oldest
RAISED date, then the id. **States** printed by the tool: READY (pick it up),
DOING, WAIT, BLOCKED (needs a ruling, a dropped or unknown dependency, or a
cycle), PARKED. `--agent codex` shows only SIZE S items with no DEADLINE,
because time-sensitive work never goes to Codex.

**Linking a PR to an item** (DQ-g): a PR body line `Item: DQ-n`, written by
`tools/git/New-LanePR.ps1 -Item`. An open PR makes the item DOING; a merge
takes it out as done and prints a NOTE to set STATUS done in the CSV.

**The ledger.** Every run is recorded in the house queue ledger, three x64
tables shared by both queues and keyed by a QUEUE column (`dev` or `pr`):
`SYSQRUN` (one row per run), `SYSQITEM` (one row per open item per run) and
`SYSQDONE` (one row per item that left the queue, with IN_ORDER yes/no). The
seed is `dottalkpp/data/scripts/metadata/SYSQ_SEED_v1.dts`; the append-only
log CSVs are machine-local and gitignored. The shared method lives in
`tools/git/queue_core.py`, split out of `pr_queue.py` (step Q0), so every
queue is ordered and recorded the same way.

## 3. Landing by pull request, and the PR queue

Source: `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md` (AIF-082, rulings
P1-P8).

**The rule.** Every AI lane works on its own branch, `<agent>/<lane>`, in its
own linked worktree cut from `origin/development`, and opens a pull request
into `development`. The owner reviews and merges on GitHub; the merge is the
per-action approval. GitHub rulesets refuse every other way of moving
`development` (no bypass, the owner included, P3). Merge commits only (P4);
lane branches are deleted after merge (P7). Reserved names the guard refuses:
`main`, `development`, `codex/work`, `promote/*`, `promotion/*`.

On the house Windows host, `tools/git/New-LanePR.ps1` does the landing: it
takes the conch, creates the lane worktree, copies only the named files,
commits (the hooks run the role guard and `prepush_gate.py`), builds the gate
table, pushes and opens the PR. Always dry-run first (`-DryRun`), then the
same line without it. A cloud thread clones `development` itself and opens its
PR with `gh`; it never runs mutating git over the shared mount.

**The PR queue** orders the owner's merges of PRs that are already open
(`.\PR-Queue.ps1` -> `tools/git/pr_queue.py`). It only reads GitHub (`gh api`
GET) and never merges, edits or comments. Order, in priority:

1. **Stacked PRs** -- a PR whose base is another open PR's head waits for it.
2. **Declared dependencies** -- a line `Depends-on: #291` in the PR body,
   written by `New-LanePR.ps1 -DependsOn`.
3. **Shared files** -- two open PRs changing the same path are flagged.
4. **Otherwise oldest first.**

States: READY, WAIT, BLOCKED (draft, conflict, red checks, a dependency closed
unmerged, or a cycle). **Every agent that opens a PR writes a `Depends-on: #N`
line for each open PR its change needs merged first**: a stacked base is found
anyway, a dependency on a sibling PR's file is not.

Since step Q4 of the dev queue the PR queue records into the same `SYSQ*`
tables with QUEUE = `pr` (its old `SYSPRQ*` tables are retired). GitHub stays
the source of truth; the tables are a history, never an input to the order.
(Not the conch's QUEUE: that orders who may write now; this orders merges.)

### Batches: one merge for several pull requests

Source: the same workflow document, section "Batches" (it owns the rules);
`.\PR-Batch.ps1` -> `tools/git/pr_batch.py`.

**Why.** Merging one by one makes the owner the bottleneck. Every merge moves
`development`, so the pull requests still open clash in the same few files (the
dev queue CSV, the portal search map), need refreshing, and build again. On
2026-12-22 PT the owner merged 96 by hand. A batch joins the ones that are ready
into one pull request: one more build, of the joined code, and one merge. GitHub
then marks each member merged.

**Running it takes no AI.** On the house Windows host:

1. `.\PR-Batch.ps1` prints what a batch would hold, and why anything is left out
   (a draft, checks still running or red, a clash, a dependency not merged). It
   changes nothing.
2. `.\PR-Batch.ps1 -Open` opens the batch and prints the one link to merge.
3. When the batch's checks are green, merge it on GitHub with "Create a merge
   commit".
4. `.\Sync-Development.ps1` brings the shared tree up to date.

The tool never merges. While a batch is open its members are drafts, so only the
batch shows a merge button. Pull requests that ride a batch leave
`coordination/DEV_QUEUE.csv` alone and ask for their rows in the PR body; the
batch writes them and gives out the numbers.

**When one member breaks the batch,** open its check log, find the member that
caused it, and open the batch again without it:
`.\PR-Batch.ps1 -Open -Replace <batch> -Without <PR>`. That closes the old batch.
The member left out is ready for review again, and its author fixes it there.

**What the first day showed** (2026-12-23 PT, from the first batch, opened at
1:15 AM, to 12:25 PM):

| Batch | Members | Outcome |
| --- | --- | --- |
| #782 | 2 | merged |
| #795 | 2 | merged |
| #801 | 7 | merged |
| #804 | 5 | merged |
| #811 | 5 | closed; members were merged one by one while it was building |
| #813 | 3 | merged; replaced #811 |
| #820 | 5 | merged |
| #832 | 5 | merged |

Seven merges landed 29 pull requests, and no batch was dropped for a failed
check. The day also changed the tool:

- Two pull requests that each add a row to the search map clashed as text though
  they do not disagree. New and reworded rows there and in the AIF intake queue
  now join by themselves (#796, #802).
- A member merged alone lost its dev-queue rows. The next batch now writes them
  (#812).
- Members kept their own merge buttons, which is what undid #811. They are now
  drafts while the batch is open (#814).

**Not shown yet.** All of these were opened from a cloud container on Linux, with
the Python tool. `PR-Batch.ps1` itself has not been run on Windows, nor has a
batch for the website branch (`-Site`).

## 4. The conch: one landing at a time

Source: `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md` (AIF-195,
rulings C-a..C-o); `AI_PORTAL.md`, section "The Conch". The name is credited
to William Golding, *Lord of the Flies* (1954).

The conch is a lease, "checked out like a library book, from one librarian":
the BBS daemon `dottalk_bbsd` is the only authority (C-d). It is a coarse,
advisory, turn-taking lock **above** git's own `.git/index.lock`, which stays.
It guards a whole landing (worktree add, commit, stash, merge, push), not
editing; git's lock covers only one write, so another session could slip a
`git add` between them.

| Point | Ruling |
| --- | --- |
| Granularity | one conch per repository, registered keys (`git:ccode`, `git:x64base-staging`, `git:x64base-site`, `git:dottalkpp-lean`; plus `data:ccode`, the development data tree that check scripts hold around spec and suite runs, and `build:ccode`, the build folder they and `build.ps1` hold around cmake; `build.ps1` stops instead of queueing, 2026-12-24); hierarchical keys with `PARENT_KEY` reserved for later (C-a, C-b) |
| Lease | TTL default 15 min, min 30 s, max 60 min; renew at one third of TTL (C-c) |
| Queue | FIFO; waiters keep alive every 60 s; 60 s pickup window on release (C-f) |
| Permission | `conch.take` for AI and service members that write git; `conch.break` owner only (C-i) |
| Daemon down | scripts warn, log a fallback row, continue under the local rule; `-RequireConch` stops instead (C-j) |
| Fencing | `Assert-GitReady` re-checks the lease right before commit and push (C-m) |

State lives in x64 tables in the BBS store. The code
(`src/bbs/conch_lease.cpp`) names them `SYSCONKEY`, `SYSCONCH`, `SYSCONQ`,
`SYSCONLOG`, as does the workflow front door; the scoping doc's ruling C-h
spells them `SYSCONCHKEY` ... `SYSCONCHLOG`.

**In practice:** `New-LanePR.ps1`, `.\Sync-Development.ps1` and
`.\Sync-SetAside.ps1` take and release it for you. Set your member first
(`$env:X64BASE_CONCH_MEMBER`), or they default to the old shared member. By
hand, at the dot prompt: `CONCH STATUS`, `CONCH TAKE git:ccode TTL 600 ::
<reason>`, `CONCH RELEASE git:ccode`; `CONCH USAGE` lists the rest
(`src/cli/cmd_conch.cpp`).

## 5. Connected projects

Source: `docs/maintenance/CONNECTED_PROJECTS_PLAYBOOK_V1.md`; skill `xconnect`.

The playbook is the one page every project connected to the tree reads first.
It answers four questions -- who am I on the BBS, how do I hold the conch, how
do I post, how do I commit -- and indexes the rules rather than restating
them. The common area has three layers: the rules (the playbook and the docs
it links), the `xconnect` skill (a short copy that points back), and
`board.worklog` on the BBS (live news: hand-offs, ACKs, landing notices).
Project memory is private to one project, so it is never the common area.

- **One BBS member per project**: `member.ai.claude.<project id>`. The old
  shared `member.ai.claude.cowork` stays for legacy scripts, but a project
  should not post as it, because the board cannot tell projects apart under
  one name. Only the owner adds a member (`USER ADD`, `USER ORG BIND`,
  `USER TOKEN`, `USER CAN bbs.post FOR ...`).
- **Read the board** at session start, before stopping and about hourly:
  `BBS READ board.worklog LAST 20`, and ACK anything addressed to you.
- **Hand-offs** go on the board, not through the owner: subject
  `HANDOFF <lane> -> <member>`, one short line, detail in the lane doc; the
  receiver replies `ACK`.
- **Commit** by pull request (section 3). Dev-queue items carry
  `Item: DQ-nnnn`; dependent PRs carry `Depends-on: #N`.

## 6. Scheduled passes: upkeep on a calendar

Source: `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`
(AIF-193, rulings P-a..P-j); `tools/passes/README.md`; catalog
`tools/passes/passes.csv`.

"Like checking your oil every week and changing it every three months":

| | CHECK (dipstick) | SERVICE (oil change) |
| --- | --- | --- |
| Cost | seconds to minutes | hours; an AI session or the owner |
| Writes | run row, findings, report; never a tracked file | a branch and a PR; never `development` |
| Verdict / output | OK, REVIEW, FAIL (also SKIPPED, MISSED) | a PR, OI rows, or a written "nothing to do" |

Windows Task Scheduler stays the clock. CHECKs run in one daily task,
`x64base Pass Runner`, each on its own cadence. Jobs that have their own task
are not re-run: `PASS.WATCH` records their runs. SERVICE passes are started by
a weekly Claude service run that picks one due pass; git is their ledger (the
commit carries a `Pass: PASS.<ID>` line, and the pass counts as done once its
PR is merged). `tools/passes/service_calendar.csv` gives each SERVICE pass a
first-due Monday, two weeks apart, so they never come due together.

The coordination passes, from `passes.csv` (all active):

| Pass | Watches |
| --- | --- |
| `PASS.PRQUEUE` | PR queue: conflicts, red checks, stale or draft PRs, merges out of order |
| `PASS.DEVQUEUE` | dev queue: lint, missing or circular dependencies, DOING with no PR (REVIEW 7 days, FAIL 14), rulings waiting (REVIEW 3 days) |
| `PASS.WORKTREE` | uncommitted edits in the main checkout: stale, safe to clear, hook files |
| `PASS.CLAIMS` | AIF claims with no queue row, branches with no PR, idle worktrees |
| `PASS.OPENITEMS` | overdue NEXT LOOK rows in the open-items register |
| `PASS.WATCH` | did every scheduled job run and succeed |

Other active passes in the catalog include `PASS.TIER0`, `PASS.DOCS.LINKS`,
`PASS.SCHEMA.CHECK`, `PASS.GLOSSARY.CHECK`, `PASS.MSG.CHECK`,
`PASS.CONTRACT.CHECK`, `PASS.RECIPES.DAILY`, `PASS.RECIPES.WEEKLY`, and the
SERVICE passes `PASS.MSG.SERVICE`, `PASS.GLOSSARY.SERVICE`,
`PASS.CONTRACT.SERVICE`, `PASS.SCHEMA.SERVICE`, `PASS.MEMORY`,
`PASS.CODE.SURVEY`. `PASS.HANDOFFS` (unacked hand-offs) is still `proposed`.
Measure the catalog rather than trusting this list.

Findings climb a ladder, lightest first: run row, daily report line, OI row
(by PR), BBS post, owner email (FAIL only), PR. Never a direct push to
`development`. **A dry run writes nothing anywhere** -- no run row, no queue
ledger rows, no message (`run_passes.py`, `--dry-run`). Exit codes: 0 all OK,
3 a REVIEW, 4 a FAIL, 2 the runner failed.

**Adding automation** (`COORDINATION_WORKFLOW_V1.md` section 3): a new check
is a row in `passes.csv` and code in `tools/passes/`, under the existing
runner, never a new scheduled task; a new queue reuses `queue_core.py` and the
`SYS*RUN` / `SYS*` / `SYS*DONE` ledger pattern; a new lock goes through the
conch; a new step in the flow adds a row to the front door's table.

## 7. The commands to run

Every block stands alone (house rule). Run from the clone root, `<repo>`.

What to work on next (dev queue):

```powershell
cd <repo>
pwsh -NoProfile -File .\Dev-Queue.ps1 -Next
pwsh -NoProfile -File .\Dev-Queue.ps1 -Agent codex
pwsh -NoProfile -File .\Dev-Queue.ps1 -Mode lint
```

Modes are `show` (default), `lint`, `rebuild`, `check`, `history`; switches
include `-All`, `-Markdown`, `-Json`, `-NoRecord`, `-Offline`.

Land a lane (dry run first, then without `-DryRun`):

```powershell
cd <repo>
pwsh -NoProfile -File .\tools\git\New-LanePR.ps1 -Lane claude/aif-nnn-topic -Aif AIF-nnn -Files docs/maintenance/X.md -MessageFile $env:TEMP\msg.txt -Item DQ-nnnn -DependsOn 291 -DryRun
```

Which PR to merge now, then sync (owner):

```powershell
cd <repo>
pwsh -NoProfile -File .\PR-Queue.ps1 -Next
.\Sync-Development.ps1
```

Several PRs at once (owner; look first, then open, then merge the link it prints):

```powershell
cd <repo>
.\PR-Batch.ps1
.\PR-Batch.ps1 -Open
```

`-Mode history` reads SYSQDONE; `-Mode check` fails when a table disagrees
with its CSV; `-Mode rebuild` rebuilds them. Passes:

```powershell
cd <repo>
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\tools\passes\run_passes.py due
& $py12 .\tools\passes\run_passes.py run --due --dry-run
& $py12 .\tools\passes\run_passes.py status
& $py12 .\tools\passes\run_passes.py service-due --ref origin/development
```

Session coordination: `python tools/coordination/session_coordinator.py status`
(and `claim-aif --member --run --lane`, section 1). At the dot prompt:
`BBS READ board.worklog LAST 20`, `CONCH STATUS`.

## 8. References

- `docs/maintenance/COORDINATION_WORKFLOW_V1.md` -- the front door; the flow table
- `docs/maintenance/COORDINATION_OPERATOR_MANUAL_V1.md` -- how to use the session coordinator
- `docs/maintenance/COORDINATION_DEVELOPER_MANUAL_V1.md` -- its internals, invariants, extension seams
- `docs/maintenance/COORDINATION_DEV_QUEUE_V1.md` -- dev queue rulings DQ-a..DQ-h, steps Q0-Q4, tables
- `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md` -- lane branches, rulings P1-P8, the PR queue, batches
- `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md` -- the conch, rulings C-a..C-o
- `docs/maintenance/CONNECTED_PROJECTS_PLAYBOOK_V1.md` -- one member per project; board, conch, post, commit
- `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md` -- passes, rulings P-a..P-j
- `docs/maintenance/AI_SESSION_COORDINATION_PROTOCOL_V1.md` -- the authoritative coordination doctrine
- Code: `tools/coordination/`, `tools/git/` (`dev_queue.py`, `pr_queue.py`,
  `pr_batch.py`, `queue_rows.py`, `queue_core.py`, `New-LanePR.ps1`), `tools/passes/`, `src/bbs/conch_lease.cpp`,
  `src/cli/cmd_conch.cpp`. Data: `coordination/DEV_QUEUE.csv`,
  `coordination/OPEN_ITEMS.md`, `labtalk/registries/dogfood_tables.csv`
- Credit: merge queues (GitHub merge queue, Bors, Zuul); topological ordering
  (Kahn, 1962); "conch" (William Golding, 1954).
