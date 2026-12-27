# The dev queue V1 -- one queue method for every queue (AIF-208, was OI-095)

Status: review-needed. Owner `member.derald`; steward `member.ai.claude.cowork`.
Lane AIF-208 (`dev_queue`, project `project.coordination`). Written 2026-12-17
(2026-12-16 PT). ASCII (`--`, `->`). Front door:
`docs/maintenance/COORDINATION_WORKFLOW_V1.md`.

> **Owner ask (2026-12-16 PT, while the PR merge-order queue landed):** "we
> should also use the methodolgy for other queues too like a features queue,
> dev queue etc" and "all in x64base". Parked as OI-095; picked as the next
> build on 2026-12-16 PT ("dev queue"). Promoted to AIF-208 on approval of
> the rulings below, per the OPEN_ITEMS promote rule.

## 1. Decisions already made

Rulings DQ-a..DQ-h, approved 2026-12-16 ~4:56 PM PT, all as recommended
(card "Approve all, start Q0").

| Ruling | Decision |
| --- | --- |
| DQ-a | The truth is a git file, `coordination/DEV_QUEUE.csv`, edited only by PR (reviewed, history in git, works offline). GitHub Issues dependencies (GA 2025-08) were the alternative; refused because they live outside x64base. |
| DQ-b | An item is one deliverable step that ends in a PR (for example "AIF-204 A1 registry"), id `DQ-0001`. Lanes stay in the intake queue; each item names its lane. |
| DQ-c | `coordination/OPEN_ITEMS.md` is read in place as a second source, not moved. A NEXT LOOK date that has not arrived means WAIT. |
| DQ-d | `labtalk/registries/ai_portal_tasks.yaml` and the AIF-086 `SYSTASK` table (18 tasks, as of 2026-08-05) are folded into the seed and marked superseded. SYSLANE / SYSRUN / SYSPROOF are untouched. |
| DQ-e | New generic tables `SYSQRUN` / `SYSQITEM` / `SYSQDONE` with a QUEUE column; the dev queue uses them first. The PR queue keeps `SYSPRQ*` until a later step (Q4), which needs its own go. Q4 go given 2026-12-16 ~5:17 PM PT. |
| DQ-f | States READY, DOING, WAIT, BLOCKED (including "needs an owner ruling"), PARKED. Order: dependencies, then owner priority P1-P3, then oldest. A no-deadline flag decides what Codex may take (owner rule 2026-12-07: never time-sensitive work to Codex). |
| DQ-g | A PR body line `Item: DQ-n` links a PR to its item (`New-LanePR.ps1 -Item`): an open PR makes the item DOING, a merge writes its SYSQDONE row. `Depends-on:` may name `DQ-n`, `#PR`, `AIF-n` or `OI-n`. |
| DQ-h | `PASS.DEVQUEUE` in `tools/passes/upkeep_audit.py`: DOING with no PR or commit REVIEW at 7 days, FAIL at 14; an owner ruling waiting REVIEW at 3 days; a missing or circular dependency FAIL. Thresholds are `name=N` in `passes.csv`. |

## 2. Prior art (measured 2026-12-16 PT on development 7a7f9de6c)

| What | Where | Used how |
| --- | --- | --- |
| PR merge-order queue (AIF-082) | `tools/git/pr_queue.py`, `.\PR-Queue.ps1`, `SYSPRQRUN` / `SYSPRQ` / `SYSPRQDONE`, seed `dottalkpp/data/scripts/metadata/SYSPRQ_SEED_v1.dts` (both retired in Q4) | The method itself. Q0 splits its shared parts into `tools/git/queue_core.py` |
| Ledger pattern | `tools/reports/contract_change_log.py` (SYSCONTRACTCHG) | Same append-only CSV -> x64 tables -> SQLSEL check shape |
| Upkeep passes (AIF-193) | `tools/passes/upkeep_audit.py` (`PASS.PRQUEUE`), `tools/passes/passes.csv` | `PASS.DEVQUEUE` joins it (Q3, built) |
| Open items | `coordination/OPEN_ITEMS.md`, `tools/coordination/check_open_items.py` | Read in place (DQ-c) |
| AIF intake queue | `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md` | Lanes stay there; their "next step" is free text, so it cannot be ordered -- the gap this lane fills |
| AIF-086 tracking tables | `include/portal/tracking_schema.hpp` (SYSLANE, SYSRUN, SYSRUNLANE, SYSPROOF, SYSTASK), `tools/tracking/`, `labtalk/registries/ai_portal_tasks.yaml` | SYSTASK and its YAML folded in and superseded (DQ-d) |
| Conch lease queue (AIF-195) | `src/bbs/conch_lease.cpp` | A different thing: who may write now, not what to work on next |
| Outside | GitHub issue dependencies (blocked by / blocking, GA 2025-08-21); merge queues (GitHub merge queue, Bors, Zuul) | Credited; not used (DQ-a) |

## 3. Steps (one PR each, each with a Windows check script)

| Step | What | State |
| --- | --- | --- |
| Q0 | Split the shared queue core out of `pr_queue.py` into `tools/git/queue_core.py`: `topo_order`, `Ledger` (clean, CSVs, lock, rebuild, SQLSEL check), `render_text` / `render_markdown`. No change in PR-queue behaviour; its tests and the upkeep tests stay green | DONE: PR 323 merged 2026-12-16 PT; Windows check 9/9 PASS on Grimwood |
| Q1 | `coordination/DEV_QUEUE.csv`, `tools/git/dev_queue.py`, seed `SYSQ_SEED_v1.dts` (SYSQRUN / SYSQITEM / SYSQDONE), root `.\Dev-Queue.ps1 [-Next] [-Agent codex]`, the seed draft for owner review, `SYSPRQ*` + `SYSQ*` + `SYSCON*` rows in `labtalk/registries/dogfood_tables.csv` | DONE: PR 324 merged 2026-12-16 PT |
| Q2 | `Item: DQ-n` PR link, `New-LanePR.ps1 -Item`: dev_queue.py reads the open PRs and the 100 most recently updated closed ones; an open PR makes the item DOING (owner from the branch prefix when blank), a merged one takes it out as done and prints a NOTE to set STATUS done in the CSV | DONE: PR 325 merged 2026-12-16 PT; Grimwood check 13/13. First live proof: PR 324 carried `Item: DQ-0001`, and the next run reported it merged |
| Q3 | `PASS.DEVQUEUE` (`upkeep_audit.py devqueue`, catalog row `doing_review=7 doing_fail=14 ruling_review=3`): lint FAIL; cycle or missing dependency FAIL; dropped dependency or PR closed unmerged REVIEW; DOING with no open PR REVIEW 7 / FAIL 14 days; a DQ item waiting on an owner ruling REVIEW at 3 days. Ages are ledger streaks over `SYSQITEM`. Deviation from DQ-h: "no PR or commit" is read as "no open PR", because nothing ties a commit to an item; open items waiting on a ruling stay with `PASS.OPENITEMS` | DONE: PR 326 merged 2026-12-16 PT; Grimwood check PASS |
| Q4 | Move the PR queue onto `SYSQ*` (owner go 2026-12-16 ~5:17 PM PT). One ledger in `queue_core.SYSQ` with one lock for both queues; a PR is item `#N` (KIND pr/draft, OWNER = author, LANE = the AIF its branch or title names, RAISED = created). New columns, blank where a queue has no use for them: SYSQRUN REPO; SYSQITEM REF (PR head branch, or the open PR linked to a dev item), BASE, CHECKS, SHARED; SYSQDONE OWNER, REF, DONE_TS, SHA. Log CSVs written before the new columns are upgraded in place (`queue_core.upgrade_csv`). The first PR-queue run copies the `SYSPRQ*` logs in and renames them `*.migrated_<stamp>`; `SYSPRQ_SEED_v1.dts` and its dogfood rows are retired. `PASS.PRQUEUE` reads `SYSQITEM`/`SYSQDONE` (QUEUE `pr`); finding keys unchanged. Same-second RUN_ID clash fixed for both queues (`queue_core.run_stamp`, DQ-0034) | DONE: PR 327 merged 2026-12-16 PT; Grimwood check 14/14 |

Q0 measurement (cloud Linux, Python 3.13): `tools/git/test_pr_queue.py` 15/15,
`tools/passes/tests/test_upkeep_audit.py` 13/13, new
`tools/git/test_queue_core.py` 14/14. Old and new `pr_queue.py` compared on
3,000 random queues (order, states, reasons, shared files, text and Markdown
output): 0 differences. The rebuild messages are the same except that a short
IMPORT count now reads "expected 3 IMPORT lines" where it read "three".

## 4. The item file and the tables (Q1)

`coordination/DEV_QUEUE.csv` (ASCII, one row per item, edited only by pull
request, normally by a batch that writes the rows its PRs ask for in their bodies:
`AI_LANE_BRANCH_PR_WORKFLOW_V1.md`, "Batches"; `python tools/git/dev_queue.py lint` checks it):

| Column | Meaning |
| --- | --- |
| ITEM | `DQ-0001`, never reused |
| TITLE | one line, no pipe character |
| KIND | feature / fix / chore / doc / test / check |
| LANE | `AIF-nnn`, `OI-nnn` or blank |
| PRIORITY | P1 / P2 / P3 (the owner sets it) |
| SIZE | S / M / L |
| DEADLINE | blank (no deadline) or YYYY-MM-DD. `--agent codex` takes only SIZE S with no DEADLINE |
| STATUS | open / doing / parked / done / dropped. done and dropped leave the queue; doing needs an OWNER |
| OWNER | who has it (claude, codex, copilot, grok, member) or blank |
| DEPENDS | space-separated `DQ-nnnn`, `#N` (a PR), `AIF-nnn` (every live item of that lane), `OI-nnn` (that open item closed) |
| NEEDS_RULING | blank, or the ruling it waits for (makes it BLOCKED) |
| RAISED | YYYY-MM-DD |
| SOURCE | where the item came from (a doc and section, an intake row, a YAML task id) |
| NOTE | free text |

The ledger (seed `dottalkpp/data/scripts/metadata/SYSQ_SEED_v1.dts`, log CSVs
in `dottalkpp/data/metadata/reports/`, gitignored):

| Table | Fields |
| --- | --- |
| SYSQRUN | RUN_ID C(24), QUEUE C(8), RUN_DATE D, RUN_TS C(25), OPEN_N N(4), READY_N N(4), NEXT_ITEM C(10), DONE_N N(4) |
| SYSQITEM | RUN_ID C(24), QUEUE C(8), POS N(4), ITEM C(10), KIND C(10), LANE C(10), PRIORITY C(2), SIZE C(1), STATE C(8), OWNER C(16), DEPENDS C(60), RAISED D, WHY C(200), TITLE C(120) |
| SYSQDONE | QUEUE C(8), ITEM C(10), OUTCOME C(8) (done / dropped / closed / removed), DONE_DATE D, LAST_POS N(4), LAST_STATE C(8), IN_ORDER C(3), RUN_ID C(24), TITLE C(120); PR queue only, since 2026-12-24: AT_MERGE C(3), AT_WHY C(120) |

Read it: `USE metadata/reports/SYSQDONE` then
`SQLSEL SELECT ITEM, OUTCOME, IN_ORDER, TITLE FROM SYSQDONE WHERE QUEUE = 'dev'`.

Q1 measurement (cloud Linux, Ubuntu 24.04, g++ 13, preset `core`, Python
3.13): `tools/git/test_dev_queue.py` 16/16; the engine rebuilt SYSQRUN /
SYSQITEM / SYSQDONE from three recorded runs and `dev_queue.py check` read
them back equal through SQLSEL; an item set to done showed up once in
SYSQDONE with IN_ORDER yes. Finding while building it: two runs in the same
second shared a RUN_ID and the second run's departures were counted twice;
`dev_queue.py` moves the stamp on, and the PR queue's copy of that latent
issue is item DQ-0034.

## 5. Credit

Merge queues: GitHub merge queue, Bors (Rust project), Zuul (OpenStack).
Issue dependencies: GitHub (2025). Topological ordering: Kahn (1962).
