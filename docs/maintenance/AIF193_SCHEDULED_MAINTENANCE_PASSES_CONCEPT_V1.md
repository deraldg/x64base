# Scheduled maintenance passes -- concept (AIF-193)

Status: rulings P-a..P-j GIVEN 2026-12-10 by the owner, "all as recommended"
(section 12). Phase P1 built in the same lane: `tools/passes/run_passes.py`,
the three x64 tables, `PASS.WATCH` and `PASS.OPENITEMS` (section 13). The
scheduled task is registered by the owner after merge.
Author: member.ai.claude.cowork, 2026-12-10 (Windows host, Grimwood).
Lane claim: `coordination/aif/AIF-193.claim`.
Tool home: `tools/passes/` (README, catalog `passes.csv`, watch list `watch.csv`,
runner `run_passes.py`, `register_pass_runner.ps1`, tests).

## 1. What was asked, and how I read it

The owner, 2026-12-10:

> make a x64base for scheduled passes. pass over the x64base and make sure all
> of the messaging is language current; pass over x64base and look for code
> optimization and refactor opportunities; pass over x64base and check the usage
> contracts; pass over x64base for ... like checking your oil every week and
> changing your oil every three months. conceptualize

And shortly after: "add it to tools".

My reading, which the rulings at the end let the owner correct:

1. **"make a x64base for" means dogfood it.** The register of passes and the
   record of every run live in x64 tables in the work data, the same way the
   accomplishments ledger (`SYSACCOMP`, AIF-033) and the build options table
   (`SYSBUILDOPT`) do. A CSV is the reviewable source; the tables are what the
   reports and the checker read, through SQLSEL.
2. **"add it to tools" means the runner and its catalog live in `tools/passes/`**,
   next to `tools/reports/` and `tools/coordination/`. This lane puts a README
   and a draft catalog there now so the home exists; the runner itself is phase
   P1 (section 11) and waits for the rulings.
3. **The oil analogy is the design.** Two kinds of pass, not one:
   - a **check** is the dipstick: quick, read-only, frequent, needs no AI, gives
     a verdict;
   - a **service** is the oil change: deep, rare, usually needs an AI or the
     owner, and ends in proposed changes (a PR), never in a silent edit.

   A check tells you a service is due. That is the whole relationship, and it is
   why the two are worth separating: you cannot afford to change the oil every
   week, and you cannot afford to not look at the dipstick.

## 2. Decisions already made that this inherits

An agnostic planner can execute this from the tree alone. These are rulings
elsewhere in the tree, not choices this lane gets to make:

- **Lanes land by pull request** into `development`; the owner merges. A pass
  never pushes `development` (`docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`,
  owner ruling 2026-12-10).
- **AI-optional.** Any scheduled check runs as a plain script and never needs an
  agent to be awake (CLAUDE.md, BBS hand-off section).
- **Agent hand-offs go on the BBS**, `board.worklog`, subject
  `HANDOFF <lane> -> <member>`, not through the owner (owner ruling 2026-12-03).
- **The open-items register nags, it never blocks**
  (`coordination/OPEN_ITEMS.md`): a gate that blocks on deferred items teaches
  people to delete rows. The same applies here to REVIEW-level findings.
- **No deadlines for Codex.** Codex picks up work when it wakes.
- **T fields hold UTC** (owner ruling 2026-12-04).
- **IMPORT silently truncates** a value wider than its C field, and EXPORT CSV
  writes a memo's block number, not its text (`SYSACCOMP_SEED_v1.dts`, measured
  2026-12-10). Field widths in section 6 leave room, and readers go through
  SQLSEL.
- **Gold unless platinum**: default to the complete fix; ask only when the cost
  is exceptional.

## 3. Prior art, measured 2026-12-10 on Grimwood

The house already runs passes. It just does not call them that, and each one
records its result somewhere different. Measured with `Get-ScheduledTask` /
`Get-ScheduledTaskInfo` and by reading the logs, 2026-12-10 about 17:30 PT.

| Job | When | What it does | Where the result goes | Last result |
| --- | --- | --- | --- | --- |
| `DotTalkDailyReports` | daily 06:30 | `tools/reports/run_daily_reports.py`: open items, contract inventory, Codex tracker check, other reports | `OPEN_ITEMS_REPORT.html` and siblings at localhost:3000/AI/ | 2026-12-10 06:30, rc 0 |
| `DotTalkWeeklyContractAudit` | Mondays 07:00 | `build_contract_change_audit.py --weekly --notify-bbs --notify-email`: was a source change matched by its contract | `docs/reports/weekly/` (gitignored) + `contract_change_audit_history.jsonl`, BBS, email | 2026-12-07 07:00, rc 3 (3 = findings present, by design) |
| `x64base Grimwood Backup` | daily 21:00 | `tools/backup_tools/grimwood_backup.ps1`: bundles, WIP, data zips, `github.zip` | `D:\backups\grimwood\logs\run_*.log`, Dropbox, E: card | **2026-12-09 21:00, rc 1: `status=PARTIAL errors=1`, "push refs to private off-site repo FAILED: ref reset failed"** |
| `x64base Copilot BBS Bridge` | daily 21:30 | `tools/bbs/copilot_inbox_bridge.ps1`: BBS inbox <-> GitHub issue | `%LOCALAPPDATA%\x64base\bridge\bridge.log` | never run by the scheduler yet (first trigger 2026-12-10 21:30); a manual run logged "nothing to file" |
| Codex `refresh-project-tracker` | daily 06:00, Codex desktop automation | refreshes the project tracker, posts to `board.worklog`, emails the owner | BBS + email; checked independently by `tools/reports/check_codex_tracker.py` in the daily reports | (checked by the daily reports) |
| Grok agent-sync watch | every 4 hours, cloud | reads x64base.com agent-sync, reports new items to Grok, read-only | Grok's own channel | outside this machine; listed in the member assets survey |
| Pre-commit / pre-push gate | every commit | `tools/staging/prepush_gate.py`: AIF collision gate, report audit, normalization guards, repository role guard, overdue open items (`check_open_items.py`) | the console of whoever commits | per commit |
| `coordination/OPEN_ITEMS.md` | NEXT LOOK dates | the house's own "remind me later" scheduler, 47 rows | surfaced by the gate and the daily report | -- |
| `SYSACCOMP` / `SYSACCANCH` | on landing | the accomplishments ledger, every news surface is a view of it | x64 tables, CSV source | -- |
| `SYSCONTRACTCHG` (proposed) | weekly | per-finding change log for the contract audit (thread "Log changes from the weekly contract audit") | x64 table, proposed | not built |

The messaging pass the owner named already has its measuring tool, and it is
report-only. `tools/fullstack_docs/message_inventory.py drift --report-only`,
run 2026-12-10:

```
en-US  registry 1332  store 1006  missing in store 326  untranslated    0
es     registry  327  store   66  missing in store 261  untranslated 1005
fr     registry  327  store   66  missing in store 261  untranslated 1005
it     registry  327  store   66  missing in store 261  untranslated 1005
stale text hash 18, placeholder mismatch 0, unhashed store texts 38, unreferenced ids 14
exempt bindings/odbc/ (ODBC diagnostics stay English, owner ruling 2026-12-09)
```

The weekly contract audit calls the same drift and deliberately keeps it out of
its exit code ("the messaging lane has its own gate"). So nothing schedules it
and nothing fails on it: a measurement with no cadence.

### What the inventory says

1. **Six jobs, six result shapes.** HTML, JSONL, a log, a BBS post, an email,
   console output. There is no one place to ask "what ran, what did it find,
   what is overdue".
2. **A failure went unseen.** Last night's backup finished PARTIAL with the
   off-site push failed. Its rc 1 sits in Task Scheduler and a log file; no
   report reads either. Nobody had to ignore it; nothing showed it. The first
   pass this lane proposes (`PASS.WATCH`) exists for exactly this.
3. **The open-items register is already a scheduler**, and a good one: a NEXT
   LOOK date, snoozing allowed, the RAISED date never moves. The pass catalog
   should borrow its shape (a next-due date per pass), not invent a new one.
4. **There is no deep pass at all.** Everything scheduled today is a check.
   Nothing ever does the oil change: nobody is due to translate the 1,005
   missing strings, or look at refactor candidates, or restore a backup to see
   that it restores.

## 4. The model

### 4.1 Two tiers

| | CHECK (dipstick) | SERVICE (oil change) |
| --- | --- | --- |
| Purpose | Is something wrong or drifting? | Fix or improve it |
| Cost | Seconds to minutes | Hours; an AI session or the owner's time |
| Cadence | Daily or weekly | Monthly or quarterly, or when a check says so |
| Writes | Run row, findings, report. Never a tracked file | A branch and a PR. Never `development` |
| Needs an AI | Never | Usually |
| If nobody is there | Runs anyway | Stays DUE; it is not "failed" |
| Output | A verdict: OK, REVIEW, FAIL | A PR, OI rows, or a written "nothing to do" |

A service pass may also be **triggered by a check**: the weekly messaging check
says "en-US missing in store went from 326 to 340", and the messaging service
becomes due early. That is the oil light coming on before the three months are
up.

### 4.2 The life of one run

```
due? --> run --> verdict --> findings --> landing --> recorded
 |                 |
 |                 +-- OK / REVIEW / FAIL / SKIPPED / MISSED
 +-- last good run in SYSPASSRUN + CADENCE, like OPEN_ITEMS NEXT LOOK
```

- **Due.** Each pass has a cadence and a next-due date. A run that succeeds
  moves next-due forward by the cadence. A run that does not happen leaves it
  where it is, so an overdue pass shows how overdue it is.
- **Verdict** vocabulary, deliberately the same as the contract audit's where it
  overlaps:
  - `OK` -- looked, nothing to report.
  - `REVIEW` -- something a person should look at; never blocks.
  - `FAIL` -- something is broken (a backup that did not go off-site).
  - `SKIPPED` -- not run on purpose (service pass, no agent free). Next-due
    stays put.
  - `MISSED` -- should have run and has no record. Only `PASS.WATCH` writes this
    verdict, about other passes.
- **Findings** carry a stable key (pass id plus what was found, for example
  `PASS.MSG.CHECK:es:missing_in_store`), so the same finding seen on Monday and
  again next Monday updates one row rather than posting twice.

### 4.3 No new scheduler

Windows Task Scheduler stays the clock, and the existing jobs keep their tasks.
What changes is that each job writes one row to the shared run log when it ends.
New checks hang off **one** new task, `x64base Pass Runner`, daily, which runs
whatever checks are due. Service passes are not run by the clock at all: the
runner only marks them due, and an agent or the owner claims one (section 7).

## 5. Where everything is recorded

| Kind of result | Goes to | Why there |
| --- | --- | --- |
| Every run, every pass | `SYSPASSRUN` (one row per run) | the single answer to "what ran and what happened" |
| A pass's detail, when it has a lot | its own table or file, pointed at by the run row (`SYSCONTRACTCHG` for the contract audit, the drift JSON for messaging) | the run log stays small and uniform |
| A finding a person should act on later | an OI row in `coordination/OPEN_ITEMS.md`, raised by the pass, with the finding key in it | the register that already nags |
| A FAIL | BBS `board.notice` (and email to the owner for FAILs the owner must fix, via `tools/notify/alert_owner.py`) | it should interrupt |
| A hand-off to an agent | BBS `board.worklog`, `HANDOFF PASS.<id> -> <member>` | house rule |
| A service pass that landed something | its PR; once merged, a `SYSACCOMP` row with the merge commit as anchor | it shipped; a check never gets a ledger row |
| The daily view | a "Passes" section in the daily reports (due, overdue, last verdict per pass) | where the owner already looks |

## 6. The tables

Three x64 tables in `dottalkpp/data/passes/`. As built in P1 (section 13) they
differ from the first draft of this section in one deliberate way: the folder is
**gitignored**, because a run must never dirty a tracked file and `SYSPASSRUN`
is written every day. `SYSPASS` is therefore not a tracked `.dbf`: the runner
rebuilds it from `tools/passes/passes.csv` on every invocation, so the table
always equals its reviewable source (ruling P-a holds: x64 tables, CSV source).
Every value is width-checked before IMPORT, which truncates silently.

**SYSPASS -- the catalog (one row per pass).** Changes by PR, like any registry.

| Field | Type | Notes |
| --- | --- | --- |
| PASS_ID | C(40) | `PASS.MSG.CHECK` |
| TIER | C(10) | `CHECK` or `SERVICE` |
| TITLE | C(100) | plain words (the draft C(80) was measured too narrow by the catalog itself) |
| CADENCE | C(12) | `daily`, `weekly:mon`, `monthly`, `quarterly`, `on-trigger` |
| RUNNER | C(40) | `script`, `member.ai.claude.cowork`, `member.ai.codex...`, `copilot`, `member.derald` |
| ENTRY | C(120) | the command or skill that runs it |
| READS | C(120) | what it looks at |
| LANDS | C(60) | `run-row`, `oi`, `bbs`, `pr`, combinations |
| TRIGGERS | C(40) | the service pass a check can make due early |
| OWNER_LANE | C(12) | the AIF of the subsystem it serves |
| STATUS | C(12) | `proposed`, `active`, `paused`, `retired`; only `active` passes run |

There is no stored next-due date. It is derived: the last run whose verdict
is OK, REVIEW or FAIL (it ran and looked), plus the cadence. A SKIPPED or
MISSED run does not move it. A stored date would either dirty a tracked table
or drift from the run log.

**SYSPASSRUN -- the run log (one row per run).** Append-only.

| Field | Type | Notes |
| --- | --- | --- |
| RUN_ID | C(60) | `PASS.WATCH-20261211013725` (pass id + UTC start) |
| PASS_ID | C(40) | |
| STARTED | T | UTC |
| ENDED | T | UTC |
| HOST | C(20) | `grimwood`, `surface`, `cloud`, `wsl` -- name the platform, house rule |
| RUN_BY | C(40) | member or `script` |
| VERDICT | C(8) | OK, REVIEW, FAIL, SKIPPED, MISSED |
| N_FIND | N(6) | findings raised or still open |
| METRIC | N(12,2) | the one number worth a trend line (missing strings, warnings, dead links) |
| DETAIL | C(160) | path or table holding the detail |
| COMMIT | C(12) | tree revision the pass looked at |
| SUMMARY | M | two or three plain sentences |

**SYSPASSFIND -- open findings (one row per finding key).** Optional; ruling P-d.

| Field | Type | Notes |
| --- | --- | --- |
| FIND_KEY | C(100) | stable across runs |
| PASS_ID | C(40) | |
| SEVERITY | C(8) | REVIEW or FAIL |
| FIRST_SEEN | T | never moves, like OI RAISED |
| LAST_SEEN | T | |
| SEEN_RUNS | N(6) | runs in a row that saw it; a gap closes the finding |
| STATE | C(10) | built in P1: `open`, `oi-due` (a REVIEW seen on 2 runs in a row, ruling P-e), `closed` (kept 30 days). Later: `oi`, `pr`, `accepted` (owner said leave it) |
| LINK | C(120) | OI id, PR link or BBS thread |
| TEXT | M | |

The runner drives the CLI binary directly with `--script`, as
`accomplishments.py seed` does, and reads back through SQLSEL. `SYSPASSRUN`
grows by IMPORT of a small CSV; `SYSPASSFIND` is rebuilt whole in a staging
folder and its files swapped in. One runner at a time (an `O_EXCL` lock file in
the folder, stale after two hours). No other process writes these tables, so
they need no cross-process lock beyond that.

## 7. Who runs a pass

| Runner | Runs | How it gets work | Deadlines |
| --- | --- | --- | --- |
| Local script (`x64base Pass Runner`) | every CHECK | the clock | yes: a missed check is a `MISSED` row |
| Claude (Cowork / Code) | SERVICE passes that need judgment: refactor survey, messaging fill, contract writing | the "due" list in the daily report, or a `HANDOFF` on `board.worklog` | soft: owner-set |
| Copilot | narrow SERVICE passes on GitHub: a scoped refactor issue, a translation batch for review | the nightly BBS inbox bridge turns a hand-off into an issue (AIF-191) | soft |
| Codex | SERVICE passes when it wakes; its own 06:00 tracker run stays as is | `board.worklog` hand-off, picked up whenever | **none** |
| The owner | rulings, approval of translations, anything at a registrar or host panel | the daily report's overdue list, OI rows | the owner decides |

A pass is claimed the way an AIF number is: a short claim file so two agents do
not run the same service pass at once (`coordination/passes/<PASS_ID>.claim`,
gitignored, stale after 24 hours). This reuses the `O_EXCL` pattern in
`session_coordinator.py` rather than adding a new mechanism.

## 8. How findings land -- the ladder

From lightest to heaviest. A pass picks the lightest rung that will be seen.

1. **Run row only** -- verdict OK. Nothing else happens.
2. **Daily report line** -- verdict REVIEW, first time seen.
3. **OI row** -- the same REVIEW finding seen on two runs in a row. The pass
   writes the row with NEXT LOOK set to its own next-due date. Raising an OI row
   is a commit, so a check that needs one stages it on a `passes/oi-<date>`
   branch and opens a PR; it never commits to `development`.
4. **BBS post** -- FAIL, or a service pass that needs an agent:
   `board.notice` for FAILs, `board.worklog` `HANDOFF` for work.
5. **Email to the owner** -- a FAIL only the owner can fix (backup, DNS,
   credentials). `tools/notify/alert_owner.py`, owner only.
6. **PR** -- every change a service pass makes. One PR per pass run, scoped to
   that pass's files, from its own branch.

Never: a direct push to `development`, a silent edit of a tracked file by a
check, or an email to anyone but the owner.

## 9. Candidate passes

All `proposed`. The draft catalog is `tools/passes/passes.csv`. "Exists" means a
tool already measures it and the pass only wraps it.

| Pass | Tier | Cadence | Reads | Lands | Runner | Exists |
| --- | --- | --- | --- | --- | --- | --- |
| `PASS.WATCH` -- did every scheduled job run and succeed | CHECK | daily | Task Scheduler last result, job logs, `SYSPASSRUN` | FAIL to BBS + owner email | script | new; would have caught the 2026-12-09 backup |
| `PASS.OPENITEMS` -- overdue NEXT LOOK rows | CHECK | daily | `coordination/OPEN_ITEMS.md` | daily report | script | yes, `check_open_items.py` (today only at commit time) |
| `PASS.PRQUEUE` -- PR queue upkeep: conflicts, red checks, stale and draft PRs, merges out of order | CHECK | daily | GitHub open PRs, the `SYSPRQ*` ledger | REVIEW; FAIL (owner email) after 3 days in conflict | script | built 2026-12-16 (section 18) |
| `PASS.DEVQUEUE` -- dev queue upkeep: lint, missing or circular dependencies, DOING with no PR, rulings waiting | CHECK | daily | `coordination/DEV_QUEUE.csv`, `OPEN_ITEMS.md`, PR links, the `SYSQ*` ledger | FAIL on lint or a broken dependency; REVIEW, FAIL at 14 days DOING with no PR | script | built 2026-12-17 (AIF-208 Q3, `COORDINATION_DEV_QUEUE_V1.md`) |
| `PASS.WORKTREE` -- uncommitted edits in `D:\code\ccode`: stale, safe to clear, hook files | CHECK | daily | `git status`, `worktree_owners.py`, `origin/development` | REVIEW; FAIL at 14 days or on a hook file | script | built 2026-12-16 (section 18) |
| `PASS.MSG.CHECK` -- messaging and locale currency | CHECK | weekly:mon | compiled registry vs message store, per locale | REVIEW + metric; triggers `PASS.MSG.SERVICE` when missing grows | script | yes, `message_inventory.py drift` |
| `PASS.MSG.SERVICE` -- add missing en-US texts (326), draft es/fr/it (1,005 each), fix 18 stale hashes, retire 14 unreferenced ids | SERVICE | quarterly, or on trigger | the drift JSON, sources | PR; translations marked draft until the owner accepts | Claude, Copilot for batches | new |
| `PASS.CONTRACT.CHECK` -- source change matched by its contract | CHECK | weekly:mon | committed sources and contracts | report, BBS, `SYSCONTRACTCHG` | script | yes, the weekly audit |
| `PASS.CONTRACT.SERVICE` -- write or correct the contracts the audit keeps flagging | SERVICE | quarterly | audit history JSONL | PR | Claude | new |
| `PASS.CODE.SURVEY` -- refactor and optimization candidates: largest functions, duplicated blocks, warning counts, hot paths from the benchmarks | SERVICE | quarterly, one subsystem per run in rotation | `src/`, build warnings, benchmark records | a written survey + OI rows; refactor PRs only when the owner picks | Claude, Codex | new |
| `PASS.BUILD.WARN` -- compiler warning count, MSVC and WSL | CHECK | weekly | a build log | metric + REVIEW on growth | script | partial (build logs exist) |
| `PASS.REGRESSION` -- curated suite on the current tree | CHECK | weekly | the regression suite | FAIL to BBS | script | yes, suite exists; not scheduled |
| `PASS.STORE.INTEGRITY` -- DBF headers, index vs table counts, stale `.lock` sidecars in the work data | CHECK | weekly | `dottalkpp/data` | REVIEW / FAIL | script | partial |
| `PASS.BACKUP.RESTORE` -- restore last night's bundle to a scratch dir and build from it | SERVICE | monthly | `D:\backups\grimwood` | run row; FAIL to owner | script + owner | new |
| `PASS.DOCS.LINKS` -- dead anchors and paths in the portal, search map, manuals | CHECK | weekly | `labtalk/`, `docs/manuals/`, `.claude/skills/`, root portal files | REVIEW, one per citing document | script | paths built 2026-12-17 (P4, `portal_audit.py links`, reuses `check_cited_paths.py`); `#anchor` fragments not yet |
| `PASS.CLAIMS` -- AIF claims with no queue row, branches with no PR, idle worktrees | CHECK | weekly | `coordination/aif/`, `git worktree list`, GitHub | REVIEW | script | built 2026-12-17 (P4, `claims_audit.py`; reuses `session_coordinator.py`, `pr_queue.py` gh helpers) |
| `PASS.BLOAT` -- storage efficiency: index space reserved but unused; rows and indexes against other engines | CHECK | weekly:mon | every `data.mdb` under `dottalkpp/data`, `bloat_reference.csv` | REVIEW + metric (MB reserved but unused) | script | built 2026-12-22 (section 20) |
| `PASS.TEMP` -- old temp files and kept trash runs: the CLEANUP agent's dry run, reported only and never applied | CHECK | weekly:mon | the TMP slot, `TMP/.trash`, via `AGENT CLEANUP TEMP` and `TRASH` | REVIEW + metric (old files) | script | built 2026-12-23 (AIF-204 A5; agent objects lane doc 9g) |
| `PASS.HANDOFFS` -- unacked `HANDOFF` threads on `board.worklog` | CHECK | daily | BBS store | REVIEW after 3 days, FAIL after 7, posted on the BBS, not e-mailed | script | built 2026-12-26 PT (R155, 213.5: `handoffs_audit.py`, reuses `tools/bbs/handoff_status.py`) |
| `PASS.TIER0` -- Tier 0 / Tier 1 seed freshness and size budget | CHECK | weekly | `labtalk/ai_portal/` | REVIEW; FAIL when a seed is over its own ceiling | script | built 2026-12-17 (P4, `portal_audit.py tier0`, reuses `generate_tier0_state.py` and `check_seed_budget.py`) |
| `PASS.DEPS` -- outdated or vulnerable dependencies (vcpkg, `.venv312`, site) | CHECK | monthly | manifests | REVIEW; upgrade is a service PR | script | new |
| `PASS.SITE` -- public site matches its source at the published revision | CHECK | monthly | x64base.com, dottalkpp.com, their trees | REVIEW | script | new |
| `PASS.SCHEMA.CHECK` -- every dogfood table (SYS*, SYSTEM_*) is registered, has its seed, and has a schema doc that names every field it has on disk | CHECK | weekly:mon | data roots, tracked `CREATE` statements, `labtalk/registries/dogfood_tables.csv` | REVIEW + metric (tables with gaps) | script | built 2026-12-10 (section 14) |
| `PASS.SCHEMA.SERVICE` -- register new tables and write the missing schema docs | SERVICE | quarterly, or when the check's metric rises | schema audit findings, `schema_audit.py --suggest`, table headers | PR | Claude | new |
| `PASS.MEMORY` -- AI memory, skills and portal pointers that name files or flags that no longer exist | SERVICE | quarterly | memory folders, `.claude/skills/`, search map | PR | Claude | new |

Adding a pass later is a row in the CSV and a PR. "Pass over x64base for ..."
becomes: name it, pick its tier and cadence, say what it reads and where it
lands.

## 10. What this is not

- Not a CI system. GitHub CI (AIF-191, issue 22) checks a PR; a pass checks the
  living tree and the machine on a calendar. They can share scripts.
- Not a replacement for the pre-push gate. The gate stops a bad commit; a pass
  notices slow drift no single commit causes.
- ~~Not an AI scheduler.~~ Changed by the owner 2026-12-17 (section 19): a weekly
  Claude service run now starts the one most overdue service pass. Checks stay
  AI-optional: nothing a CHECK does depends on an agent being awake.

## 11. Rollout

| Phase | What | Done when |
| --- | --- | --- |
| P0 | concept, draft catalog, `tools/passes/README.md` | rulings given -- DONE 2026-12-10, all as recommended |
| P1 | `SYSPASS`, `SYSPASSRUN` (+ `SYSPASSFIND` if P-d) seeded from CSV; `tools/passes/run_passes.py` with `due`, `run`, `record`; `PASS.WATCH` and `PASS.OPENITEMS` only; one Task Scheduler entry. BUILT 2026-12-10, section 13; the task waits for the owner | a week of daily rows, and a deliberately failed job shows as FAIL on the BBS |
| P2 | existing jobs write a run row when they end (daily reports, weekly audit, backup, bridge); "Passes" section in the daily report | the daily report answers "what ran, what failed, what is due" |
| P3 | first service pass end to end: `PASS.MSG.CHECK` weekly, `PASS.MSG.SERVICE` run once by Claude | a merged PR moving en-US missing below 326, the trend visible in `SYSPASSRUN.METRIC` |
| P4 | the rest of the catalog, one pass per PR | -- |

## 12. Rulings for Derald

**GIVEN 2026-12-10: "all as recommended".** Option 1 holds for every
ruling below. Kept as written so the alternatives stay on record.

- **P-a. Where the register lives.** (1, recommended) x64 tables `SYSPASS` /
  `SYSPASSRUN`, CSV source in `tools/passes/`, seeded like `SYSACCOMP`. (2) A
  YAML registry under `labtalk/registries/` only. (3) Both. Reason for 1: "make
  a x64base for" reads as dogfooding, and the run log is exactly the append-heavy
  table the engine should be good at.
- **P-b. "Add it to tools".** (1, recommended) Runner and catalog in
  `tools/passes/`; the concept stays in `docs/maintenance/`. (2) You meant
  something else; say what.
- **P-c. One clock or many.** (1, recommended) Existing tasks keep their own
  schedules and only add a run row; one new `x64base Pass Runner` task runs new
  checks. (2) Fold every job into the one runner. 1 changes nothing that works
  today.
- **P-d. A findings table.** (1, recommended) Yes, `SYSPASSFIND`, so a finding
  seen every week is one row with a first-seen date, not fifty-two posts. (2) No;
  findings live only in OI rows and reports.
- **P-e. When a REVIEW finding becomes an OI row.** (1, recommended) Seen on two
  runs in a row. (2) Immediately. (3) Never automatically; a person adds it.
- **P-f. Service cadence.** (1, recommended) Quarterly by default, earlier when
  its check triggers it, as in the oil light. (2) Monthly. (3) Only on trigger.
- **P-g. Who does the messaging service.** (1, recommended) Claude adds the 326
  missing en-US texts and drafts es/fr/it marked draft; you accept per locale.
  (2) Copilot drafts in batches via the bridge. (3) English only for now; locales
  wait.
- **P-h. Translation quality bar.** (1, recommended) A draft translation ships
  marked draft and is shown as English fallback until accepted. (2) Machine
  drafts ship as-is.
- **P-i. Refactor survey output.** (1, recommended) A written survey and OI
  rows; refactor PRs only for items you pick. (2) Let the pass open small
  refactor PRs directly.
- **P-j. The backup that failed last night.** (1, recommended) Separate from this
  lane: an OI row now, and `PASS.WATCH` is the first thing P1 builds so the next
  one is seen the same day. (2) Fix it inside this lane.

## 13. Phase P1 as built (2026-12-10)

Measured on Grimwood, Windows 11, `build/src/Release/dottalkpp.exe` (MSVC
Release) from the lane worktree.

**What exists.**

| File | What it is |
| --- | --- |
| `tools/passes/run_passes.py` | `seed`, `due`, `run [IDS] / run --due`, `record ID`, `status`. Exit 0 OK, 3 REVIEW, 4 FAIL, 2 runner error |
| `tools/passes/passes.csv` | the catalog; `PASS.WATCH` and `PASS.OPENITEMS` are `active`, the other 16 `proposed` |
| `tools/passes/watch.csv` | what `PASS.WATCH` watches on Grimwood: task name, kind (schedule or service), max age in hours, good exit codes, required, and for the backup a log glob plus the status its DONE line must show |
| `tools/passes/register_pass_runner.ps1` | registers `x64base Pass Runner`, daily 07:15, `run --due --notify-bbs --notify-email`. Not run by this lane |
| `tools/passes/tests/test_run_passes.py` | 24 tests: cadence, the watch rules, findings and P-e, widths, an engine round trip. 24/24 pass |
| `dottalkpp/data/passes/` | the runtime tables (gitignored, README tracked) |

**`PASS.WATCH` rules.** A required task that is not registered is FAIL. A
service task (the BBS daemon) that is not Running is FAIL. A schedule task that
has never run is REVIEW. Last run older than its max age is FAIL (missed). An
exit code outside its good list is FAIL; 267009 (running now) is not a bad exit.
Where a log is named, the newest log's status line must say OK, because the exit
code alone is not enough evidence: a job can log PARTIAL. An optional task
(`REQUIRED=no`) is only reported once registered.

The runner does not watch itself through Task Scheduler: while it runs, its own
task is Running, which is not a bad exit, so that row could never fail (Copilot
review of PR 27). Instead every `run` writes `passes/last_exit.txt` (exit code
and UTC time) when it finishes, and the next `PASS.WATCH` reads it: a previous
runner error (exit 2) is FAIL, a previous run more than 50 hours old is REVIEW.
An independent watcher (the daily reports reading `SYSPASSRUN`) is phase P2.

**First real run, 2026-12-10 17:37 PT:**

```
PASS.WATCH FAIL -- 3 of 6 watched jobs OK; 3 finding(s)
  [FAIL]   x64base Grimwood Backup: last run at 2026-12-10 05:00Z exited 1 (good: [0])
  [FAIL]   x64base Grimwood Backup: newest log run_20261209-210003.log says status=PARTIAL
           -- push refs to private off-site repo FAILED: ref reset failed
  [REVIEW] x64base Copilot BBS Bridge: registered but has not run yet
PASS.OPENITEMS OK -- 47 item(s) parked, 0 due as of 2026-12-10
```

The backup FAIL is real and is the one ruling P-j is about: the 12-08 and 12-09
21:00 runs both ended PARTIAL on the same off-site push. It is OI-082. The
bridge REVIEW is expected and clears after its first scheduled run at 21:30.

A second run moved the repeated findings to `SEEN_RUNS 2` in one row each, and
the bridge's REVIEW to `oi-due`, which is ruling P-e working as written.

**Engine facts measured while building it** (recorded in the runner's header):

- IMPORT of a T field accepts `YYYYMMDDhhmmss` only. `2026-12-11T01:40:00Z`,
  `2026-12-11 01:40:00` and `20261211 01:40:00` are each refused, and the
  refusal rejects the whole file (nothing imported). Same family as the
  SYSACCOMP finding that a D field takes `YYYYMMDD` only.
- IMPORT into a table that already has rows appends; a refused IMPORT leaves
  the table unchanged.
- SQLSEL prints a memo's embedded newline raw, which splits the row; the runner
  flattens memo text to one line on the way in.
- ZAP on a fresh x64 table printed `Warning: header does not end with 0x0D
  terminator` and closed the table. Not pursued here (the runner rebuilds rather
  than ZAPs); worth a look by whoever owns the x64 header.

**Known gaps, by design or deferred.**

- BBS posts go as `member.svc.passes`, which has no token yet. Until the owner
  mints one (`USER TOKEN member.svc.passes`, the same way `member.svc.contract_audit`
  and `member.svc.tracker_check` were made) the post is skipped and logged; the
  email alert still goes.
- `report_notify.post_bbs` imports `tools/bbs/bbs_match.py`, which is untracked
  on Grimwood's main clone (measured: present in `D:\code\ccode`, absent from
  a fresh worktree). The weekly audit has the same dependency. The scheduled
  runner runs from the main clone, so it works there; a clean clone would log
  `bbs: FAILED -- ModuleNotFoundError`. Pre-existing, not changed here.
  FIXED 2026-12-19 PT (AIF-183, DQ-0193): both tools now import the tracked
  `tools/bbs/bbs_wire.py`.
- An `oi-due` finding is listed by `run` and `status`; writing the OI row is a
  commit, so a person or an agent does it on a branch. Automating that PR is P2.
- Notification is for a FAIL that is NEW. A FAIL that stays open is not re-sent
  every day; it stays visible in `status` and (P2) the daily report.

**How the owner turns it on, after merge and sync:**

```powershell
cd D:\code\ccode
pwsh -NoProfile -File .\tools\passes\register_pass_runner.ps1
```

```powershell
Start-ScheduledTask -TaskName 'x64base Pass Runner'
```

## 14. The schema audit (owner, 2026-12-10)

> add audit schemas, to the passes program we need to collect and document new
> databases we create by dogfooding along the way

Every lane that dogfoods leaves a table behind, and nothing listed them all.
Two passes and one register answer it.

**Collect.** `tools/passes/schema_audit.py` finds every house table two ways
and takes the union: a `.dbf` named `SYS*` / `SYSTEM_*` under the data root
(this tree's, and the main checkout's when run from a worktree, because much
of the data is local and untracked; tmp, backups and verify copies skipped;
the shallowest copy wins), and a `CREATE [X64] SYS...` in a tracked script or
source file (so a clean clone still finds a table that only exists on the
machine that ran its seed). The register is
`labtalk/registries/dogfood_tables.csv`: TABLE, GROUP, LANE, SEED, SCHEMA_DOC,
NOTE, DATA_DIR. DATA_DIR (added DQ-0041, 2026-12-16) pins a table to one folder
under dottalkpp/data; a house table whose name does not start SYS (DD*,
WORKSPACES, GROUPS, GROUPMEM) is looked for on disk only there. `--write-catalog` writes the collected list with every table's field
layout, read from its own header, to `docs/datadict/DOGFOOD_TABLES_V1.md`
(generated; an index, never accepted as a table's schema doc).

Prior art it builds on rather than replaces: the schema headers
(`include/identity/identity_schema.hpp`, `include/bbs/bbs_schema.hpp`,
`include/portal/tracking_schema.hpp`, `ruling_schema.hpp`), the per-table CRUD
policy registry `tools/dbf/schema_registry.py` (AIF-086, identity / bbs /
portal only), `docs/maintenance/SYSTEM_SCHEMA_MAP_AND_NORMALIZATION_V1.md`,
the DDICT catalogs (`docs/datadict/README.md`; legacy 10-character `NAME`, no
SYS table registered there, measured), and the database ecology census
(`tools/database_ecology/`, file carriers, not table meaning).

**Check (`PASS.SCHEMA.CHECK`, weekly, active).** Each table needs: a register
row; a SEED path that exists; a SCHEMA_DOC that exists and names the table; and
every field the table has on disk named in that doc. A gap is REVIEW, never
FAIL. METRIC is the number of tables with a gap, so the trend is visible.

**Service (`PASS.SCHEMA.SERVICE`, quarterly, proposed).** Register new tables,
write the missing docs, open a PR. `--suggest` lists docs that already name a
table and all its fields, which is where most of the first register came from.

**First run, 2026-12-10 (Grimwood, both roots):** 52 tables, 52 registered,
20 with gaps:

- no schema doc: SYSACCOMP, SYSACCANCH, the seven legacy `SYSTEM_*` metadata
  tables, SYSCONTRACTCHG and
  SYSCONTRACTRUN (their seed and docs land with PR 35);
- doc misses fields: SYSLANE, SYSTASK, SYSRUN, SYSPROOF (portal), SYSMODEL,
  SYSTEM_LOCALES, SYSTEM_LOCALE_FALLBACK, SYSTEM_MESSAGES, SYSTEM_MESSAGE_TEXT.

Those 20 are the first SERVICE pass's work list.

**Found on the way.** `dottalkpp/data/data/metadata/identity/` on Grimwood's
main clone holds a 2026-12-04 copy of the ten identity tables, untracked and
not gitignored, so a broad `git add` would have committed credential hashes.
This PR adds an ignore rule for it as a guard; cause and cleanup are OI-083.
The folder was not deleted.

## 15. Review fixes (Copilot review of PR 27, 2026-12-11)

PR 27 closed on merge conflicts; the branch was brought up to date and these six
review findings fixed before it was reopened:

| Finding | Fix |
| --- | --- |
| A nonzero engine exit was ignored; an empty findings rebuild could then delete the table with no replacement | `Store.engine` raises on any nonzero exit before its output is used; the runner exits 2 and the existing files stay |
| A scheduled run (pythonw, no console) left no record of what it printed, so a failed alert was invisible | `run` and `record` append everything they print to `passes/logs/run_YYYYMMDD.log` (60 kept). A FAIL whose alert was not delivered by any channel is stamped `notify-pending` and sent again next run |
| Every unparseable NEXT LOOK date got the same key | the key is the OI id |
| A REVIEW that became FAIL was never alerted (same key, not new) | a transition into FAIL is alert-worthy |
| A check that raised closed all its earlier findings | an incomplete check closes nothing; only its `runner-error` finding changes |
| The runner's self-watch read its own live task, which is always Running | removed from `watch.csv`; replaced by `last_exit.txt` (section 13) |

## 16. The glossary pass (owner, 2026-12-13)

Owner: *"add a glossary pass to our pass list"*, then *"a glossary pass is now a
step in the fullstack document push, after the manual before the website"*.

**Surfaces, measured 2026-12-13 at `a10a31d0f`.** Three, and they are not copies of
each other:

| Surface | What it is |
| --- | --- |
| `labtalk/ai_portal/AI_GLOSSARY_V1.md` | the coined house vocabulary, a pointer index: one line per term and a home. 69 terms |
| `docs/glossary/glossary_master_v0.csv` | the product glossary (controlled terms, per-audience notes); policy `docs/governance/03_glossary_policy.md`, "one concept gets one canonical term". 11 terms. The alias and legacy CSVs `glossary_sync.py` reads are absent |
| `x64base-site/content/docs/dev/coined-vocabulary-index.mdx` | the public index, DERIVED from the two by `tools/fullstack_docs/glossary_sync.py emit`; `check` is its drift gate |

The developer manual chapter DEV-33 is a stub that points at the site, so it holds
no terms to check. The engine's `GLOSSARY` command is a short built-in list of xBase
words, not the house vocabulary, and is out of scope.

**Two passes.**

- `PASS.GLOSSARY.CHECK` (CHECK, weekly Monday, active): `tools/passes/glossary_audit.py`.
- `PASS.GLOSSARY.SERVICE` (SERVICE, monthly, proposed): an agent works the findings on a
  branch: adds the new terms, gives each term a home and a credit line, retires stale
  entries, re-emits the public index. It lands by PR like any service pass.

**What the check checks.**

| # | Check | Severity |
| --- | --- | --- |
| G1 | `glossary_sync.parse` reads every bullet (if not, the index cannot be emitted) | FAIL |
| G2 | every term reaches a home: its own `Home:`, its section's `Home:`, a cited file, or an AIF/R/OI number | REVIEW |
| G3 | every path a term cites still exists | REVIEW, one per path |
| G4 | every term carries a credit line: a date, a member, "owner" or "coined", in the entry or its section heading (the owner's "credit everything" rule) | REVIEW |
| G5 | the product CSV: unique ids, one canonical term per concept, no canonical term used as another's alias, required cells filled | REVIEW |
| G6 | the public index matches what `glossary_sync.py emit` would write now | REVIEW weekly, FAIL in the push |
| G7 | docs changed in the last 30 days that mark a term as coined or a house term which the glossary lacks | REVIEW, one per term |

G2 and G4 report one finding each, listing the terms, so 20 missing credits make one
row to work rather than 20 alerts. G7 is a cheap pattern, not discovery; the
SERVICE pass is where an agent reads what changed and decides what is a term.

**In the full-stack push.** Recipe book Phase 7b, after the manual run is reviewed
(Phase 7) and before publication (Phase 8), with a ninth entry row E9: run
`glossary_audit.py --push`, fix or carry the REVIEWs, re-emit the index, re-check.
Exit 4 stops the push. Placement reason: the website publishes the derived index,
so a term the manual run coined has to be in the glossary before the index is
emitted, and emitting the index is a website step.

**First run, 2026-12-13 on Grimwood: REVIEW.** 69 terms; 21 reach no home, 25 carry no
credit line; one dead path (`housekeeping` cites
`docs/agents/HANDOFF_CODEX_CASCADE_ERP_GATE0_HOUSEKEEPING_2026-08-10.md`, never in
git; the closeout that exists is
`docs/maintenance/SESSION_CLOSEOUT_CASCADE_ERP_GATE0_HOUSEKEEPING_2026-08-10.md`);
one new-term candidate (`xBridge Protocol`, in the AI-friendly dashboard); and the
**public index has drifted**, so the push step would stop today until it is re-emitted.
The product CSV is clean. This lane fixes none of them; that is the SERVICE pass's job.

## 17. Glossary coverage (owner, 2026-12-13)

Owner: *"the glossary should contain all of the terms we use in ai friendly, ai
portal, etc."*, *"OI open item, what is an r number, etc."*; plan approved (*"go"*).

The glossary pass gains an eighth check, G8, in `tools/passes/glossary_coverage.py`.
It harvests the vocabulary the house surfaces actually use and reports what the
glossary lacks. **Scope:** `docs/ai-friendly`, `labtalk/ai_portal`,
`labtalk/registries`, `coordination`, `docs/maintenance`, `docs/agents`,
`.claude/skills`, and `CLAUDE.md`, `AGENTS.md`, `AI_PORTAL.md`, `AI_README.md`.
Generated files (`manualgen/published`, `TIER0_STATE.md`, `tmp`) are out of scope.

**Four kinds, each with its own detector, because each has a different noise profile:**

| Kind | Detector | Noise control |
| --- | --- | --- |
| id | `PREFIX-NNN` / `PREFIX-x` (OI-082, AIF-193, P-a), `R131`, dotted names (`member.`, `board.`) in 3+ documents | families that share one convention (the ruling letters, the run ids, lane finding numbers) are decided once as `alias:<entry>` and reported as one gap; outside standards (SHA-1, UTF-8, ISO-8601) are `not-ours` |
| trigger | read exactly from `portal_recall_graph.yaml` | none needed; covered when the glossary names `trigger.<name>` anywhere |
| phrase | bold or quoted phrases in 3+ documents | each candidate is decided once (`term`, `alias:X`, `not-a-term`); only undecided ones are reported again |
| abbrev | not harvested: listed by hand | a blind all-caps scan found 682 recurring words, mostly emphasis and engine verbs |

The decisions live in `labtalk/registries/glossary_coverage.csv`
(`KIND,TERM,DECISION,NOTE,DECIDED_BY,DATE`). This lane seeded it with 272 decisions
from the first harvest; five phrases were left undecided on purpose, for the
service pass.

**Coverage is REVIEW, never FAIL.** A backlog must not stop the doc push.

**First run, 2026-12-13 on Grimwood, at `6f4a73776`:** identifier families 6 of 21
covered (missing include OI, R-numbers, AIPR, SCAR, DEV, MDO, `member.`, `board.`, the
ruling letters and the lane finding numbers); recall triggers 2 of 28; coined
phrases 13 of 38 (missing include review-needed, gold standard, intake row, clean
staging mirror, definition of done, credit everything, the three SDLC names); house
abbreviations 4 of 15 (missing include Tier 0, Tier 1, decoy, sidecar, steward,
widow); 5 phrases undecided. About 77 gaps in all. Writing those entries is the
next PR, from the first `PASS.GLOSSARY.SERVICE` run; this PR adds no glossary
content.

**Coverage filled, 2026-12-13 (the first service pass, by hand).** 49 entries added to
`AI_GLOSSARY_V1.md` in four new sections (house identifiers, recall triggers, process and
status words, short house words), so coverage is now complete for all four kinds (ids
21/21, triggers 28/28, phrases 36/36, abbreviations 15/15). The 25 older terms with no
credit line now carry the date each first entered the glossary, taken from git history
(`git log -S`), not guessed. 17 older terms got a home. 4 still have none (the recurring
defect pattern, evidence tiers, aside, project frontal memory): no in-tree home was found
for them, so they are left for the owner rather than given a weak one. The one dead path
(`housekeeping`) now points at the closeout that exists. Two G7 candidates were decided
`not-ours` / `not-a-term` in the register (`xBridge Protocol` was coined by an outside
model's deck and exists nowhere in the tree), and G7 now honours the register.
"Clean staging mirror" is entered as stale wording, because the tree declares it drift.
The public index is NOT regenerated here; that happens in the website tree, at push
Phase 7b.

## 18. Upkeep of the PR queue and the checkout (owner, 2026-12-16)

Owner: "we are instituting a pr queue, we need to also maintain it so this doesn't
happen" (four PRs sat in conflict for days, one superseded PR stayed open, and
Sync-Development stopped on forgotten local edits in `D:\code\ccode`, one of them to
`tools/staging/prepush_gate.py`, the file every commit hook runs; OI-057). Two daily
CHECKs, both in `tools/passes/upkeep_audit.py`, both report only:

* `PASS.PRQUEUE` runs the same code as `.\PR-Queue.ps1` (`tools/git/pr_queue.py`),
  records the run to `SYSQRUN` / `SYSQITEM` / `SYSQDONE`, QUEUE `pr` (was `SYSPRQ*` until
  AIF-208 Q4; so the ledger gets a daily
  snapshot), then raises: conflict or red checks for 1 day REVIEW, 3 days FAIL; open
  3 days REVIEW; draft 7 days REVIEW; merged out of order (`IN_ORDER = no`) in the last
  7 days REVIEW. How long a PR has been in conflict is the unbroken run of ledger
  snapshots that show it, so a fixed and re-made conflict starts again.
* `PASS.WORKTREE` lists tracked files with uncommitted edits in the checkout it runs in,
  names each owner with `tools/coordination/worktree_owners.py`, and raises: identical
  to `origin/development` (line endings aside) REVIEW "safe to clear"; an edit to a file
  the hooks run (`HOOK_FILES`) FAIL at once; untouched 7 days REVIEW, 14 days FAIL. It
  compares with `origin/development` as last fetched and never fetches, restores or
  stashes.

The thresholds are `name=N` words in each pass's `ENTRY` column of `passes.csv`, so a
change is a one-line catalog PR. Tests: `tools/passes/tests/test_upkeep_audit.py`.
First live run (Linux cloud clone, 2026-12-16): `PASS.WORKTREE` found 5 report files whose
only change was line endings, all "safe to clear"; `PASS.PRQUEUE` 2 open PRs, no findings.

## 19. The passes on a schedule (owner, 2026-12-17)

Asked: "we need to put our passes on a schedule". Measured first, on Grimwood
(dev 9bade30c1): the `x64base Pass Runner` task was registered 2026-12-16 (daily
07:15 PT) and had not fired yet; all 7 `SYSPASSRUN` rows were hand runs; 10 passes
were active, all CHECKs; no SERVICE pass had ever run, because nothing started one
(section 10), and phase P2 (existing jobs record a run row) was never built.

Owner ruling 2026-12-17 (decision card, option 1 of 3): **a weekly Claude run picks
one due service pass.** The alternatives were "the runner announces, the owner says
go" and "keep as today". The owner still merges every PR.

What this phase does:

| Piece | What |
| --- | --- |
| `service_calendar.csv` | one first-due Monday per SERVICE pass, two weeks apart, so six passes never come due together. After its first run a pass moves by its own cadence |
| the service ledger | **git is the ledger.** A service pass's commit carries a `Pass: PASS.<ID>` line; once its PR is merged into `development` the pass counts as done. It works from a cloud clone, where the gitignored `SYSPASSRUN` does not exist |
| `run_passes.py service-due [--pick] [--skip IDS] [--ref R]` | the calendar from the ledger; needs no engine. `--pick` prints the one most overdue pass not already in an open PR, or `none`. A shallow clone that does not reach 2026-12-17 is refused with the fetch that fixes it |
| weekly Claude service run | a Claude scheduled task, Mondays (not in the 06:00-09:00 PT busy window). It runs `--pick`, does that one pass as its catalog row says, and opens a PR to `development` whose commit carries the `Pass:` line. Nothing due = it stops and says so |
| `run --due` on Grimwood | records each landed service pass as a `SYSPASSRUN` row (`RUN_BY pr`, the commit), so the run log holds both tiers |
| phase P2, recorded not re-run | `watch.csv` gained a `PASS_ID` column. When `PASS.WATCH` queries Task Scheduler it also records each new run of a watched job as that pass's run row (`RUN_BY task:<name>`; exit 0 OK, another good code REVIEW, else FAIL; the backup's log line too). New catalog rows `PASS.REPORTS.DAILY`, `PASS.BACKUP.NIGHTLY`, `PASS.BBS.BRIDGE`; `PASS.CONTRACT.CHECK` is now active as the weekly audit task's record. A `task:` RUNNER is never run by the runner (ruling P-c, one clock per job) |
| `PASS.MSG.CHECK` | active, weekly Mondays: `message_inventory.py` drift as one finding per drift category (REVIEW, never FAIL: it is the backlog `PASS.MSG.SERVICE` works down) |

Active service passes: `PASS.MSG.SERVICE` (first slot 2026-12-21), `PASS.GLOSSARY.SERVICE`
(monthly), `PASS.CONTRACT.SERVICE`, `PASS.SCHEMA.SERVICE`, `PASS.MEMORY`, `PASS.CODE.SURVEY`
(quarterly). Not yet (then; `PASS.BACKUP.RESTORE` was built 2026-12-28, see DEV-54): `PASS.BACKUP.RESTORE` needs a script on Grimwood and the owner, and
`PASS.REGRESSION` runs the curated suite over the live work data, which needs its own
scratch-data design first. Both stay `proposed`, with the eight CHECKs that have no script,
for P4 (one pass per PR).

Tests: `tools/passes/tests/test_run_passes.py` class `Schedule` (calendar slots, the git
ledger, the pick, the task mirror) and the catalog test (every active SERVICE pass has a
slot; every `task:` pass is watched).

## 20. The bloat pass (owner, 2026-12-22)

> add a new pass item to our passes called bloat - how storage efficient is x64base?

> not the exe, but the database itself, do rows and indexes take more room on disk than
> mssql or ms access or lmdb sqlite etc

**The comparison.** `tools/passes/bloat_compare.py` puts the TPC-H-derived rows (SF 1: 8 tables,
8,661,245 rows, one 1.11 GB text feed) and the bundle's own 15 single-column integer indexes into each
engine. Grimwood, 2026-12-22, MB = 1,000,000 bytes; exact bytes, SF 0.01, versions and sources are in
`tools/passes/bloat_reference.csv`. These are not TPC-H results.

| Engine | Rows | Indexes | Rows + indexes | Bytes per index entry |
| --- | ---: | ---: | ---: | ---: |
| DuckDB 2.0.1 (compressed columns) | 294 | 504 | 798 | 21.8 |
| LMDB as the store (packed records) | 1,127 | 209 | 1,336 | 9.0 |
| SQLite 3.49.1 | 1,150 | 270 | 1,419 | 11.7 |
| SQL Server 2022 | 1,147 | 425 | 1,572 | 18.4 |
| Access (ACE 16) | 1,742 | 149 | 1,891 | 6.5 |
| x64base, space used | 1,617 | 1,411 | 3,029 | 61.0 |
| x64base, on disk, map sizes from `build.dts` | 1,617 | 1,512 | 3,129 | |
| x64base, on disk, `BUILDLMDB` default | 1,617 | 2,930 | 4,547 | |

SQL Server with PAGE compression: 733 + 313 = 1,046.

**What it says.**

1. **Rows: about 1.4 times SQL Server, SQLite or LMDB, and a little less than Access.** The DBF row is
   fixed width: N(17,2) is 17 characters where DECIMAL(15,2) is 9 bytes, a date is 8 characters where
   SQL Server uses 3 bytes, and text is padded to its full length.
2. **Indexes: 3.3 times SQL Server, 5.2 times SQLite, 9.4 times Access.** A numeric key is 34 bytes
   whatever the field (`lmdb_key.hpp`), the record number is stored twice (8 bytes in the key, 8 in the
   value), and LMDB adds 10: 60 bytes for a 4-byte integer.
3. **On Windows the index file takes its whole map size on disk.** `BUILDLMDB` without `MAPSIZE` never
   goes below 128 MiB per table, so at SF 0.01 the 16 MB of rows get 1,074 MB of index files that hold
   14 MB. Grimwood's data root, the same day: 511 index files, 63,622 MB on disk, 4,604 MB used,
   3,113 MB live.

**Evidence that already existed (2026-12-14):** the x64base `.dbf` files, the `.accdb` and the DuckDB
file. The x64base index files of that date came from the builder before PR 233, so they were rebuilt on
a scratch copy with the current one. New here: SQL Server, SQLite, LMDB, and the rows/index split for
Access and DuckDB.

**Limits of the comparison.** Freshly loaded tables, so no wear from updates. Integer index keys only; a
text key would compare differently. No memos. LMDB has no row format, so its record layout is this
tool's choice. SQLite keeps dates as text. SQL Server tables are heaps with VARCHAR text.

**A fix candidate for point 3, tried on a scratch copy only.** Marking the SF 0.01 index files sparse
(`fsutil sparse setflag`, then `setrange` over the unused tail) took them from 1,073.7 MB to 14.7 MB
allocated, with the file length unchanged. `SEEK`, an indexed `REPLACE` and a `BUILDLMDB` then worked,
and the files stayed sparse (22.1 MB after the rebuild). Not tested: crash recovery, backup and copy
tools (a plain copy can turn a sparse file back into a full one), long-running write loads. No engine
code changes in this lane.

**The check (`PASS.BLOAT`, weekly, active).** `bloat_audit.py` reads each index file's own header, tag
trees and free list. It never opens the file through LMDB and writes nothing. REVIEW when more than
1,024 MB is reserved but unused, when more than 512 MB sits in freed pages, when a header is unreadable,
or when the x64base reference is over 100 days old. Never FAIL. The live figure was checked against
LMDB's own compacting copy on two files: equal to within one 4 KB page on one, and within 57 pages
(0.1%) on the other. Tests: `tools/passes/tests/test_bloat_audit.py`.
