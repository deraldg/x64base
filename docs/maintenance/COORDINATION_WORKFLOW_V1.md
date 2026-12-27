# The x64base Coordination workflow V1 -- front door

Status: review-needed. Owner `member.derald`; steward `member.ai.claude.cowork`.
Lane AIF-050 (coordination). Written 2026-12-16 PT. ASCII (`--`, `->`).

> **What this is.** One name and one entry page for the way several agents
> (Claude threads, Codex, Copilot, Grok) and the owner share one repository:
> claims, worktrees, the conch, lane branches, the PR queue, the dev queue,
> upkeep passes and promotion. Owner ask 2026-12-16 PT: "we have developed a
> workflow, pr queues and dev queues and conches and we are working on
> automating it, what do we call it and where do we park it".
>
> **The name is "Coordination".** It is not new. The tree has used it since
> 2026-07-22 (AIF-050): the `coordination/` folder, `tools/coordination/`, and
> the two `COORDINATION_*_MANUAL_V1.md` manuals. This page only gathers the
> pieces that grew up beside it under other lanes.
>
> **This page indexes; it does not restate.** Each piece keeps its own doc and
> its own rulings. If this page and a linked doc disagree, the linked doc wins
> and this page is the one to fix.

**Who does what.** Derald is the architect, designer, owner and maintainer. The
**Orchestrator** (Claude now, ChatGPT before) assists the owner, keeps this workflow
organized and hands out the work. Definitions:
`docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md`.

## 1. Where it is parked

| What | Home |
| --- | --- |
| Registry entry | `labtalk/registries/projects.yaml`, project `project.coordination` (parent `project.ai_systems.integration`) |
| Front door | this file |
| File state shared by sessions | `coordination/` (claims tracked; locks, quips, active sessions gitignored) |
| Tools | `tools/coordination/`, `tools/git/`, `tools/passes/` -- not moved. Root wrappers `.\PR-Queue.ps1`, `.\Dev-Queue.ps1`, `.\Sync-Development.ps1`, `.\Sync-SetAside.ps1` stay at the clone root |
| Ledgers (dogfood x64 tables) | `SYSQRUN` / `SYSQITEM` / `SYSQDONE` (the house queue ledger, keyed by QUEUE: `dev` and `pr`; the PR queue's own `SYSPRQ*` retired in AIF-208 Q4), `SYSCONKEY` / `SYSCONCH` / `SYSCONQ` / `SYSCONLOG` (conch, in the BBS store), `SYSWTOWN` / `SYSWTRULE` / `SYSWTSESS` (worktree owners), `SYSPASS` / `SYSPASSRUN` (passes). Register: `labtalk/registries/dogfood_tables.csv` (the `SYSQ*` and `SYSCON*` rows added 2026-12-17, AIF-208 Q1) |
| Automation | `tools/passes/` -- the Pass Runner (scheduled task "x64base Pass Runner") runs the CHECK passes; new coordination automation is added there as a pass, not as a new scheduled task |

## 2. The flow, end to end

```
claim -> worktree -> work -> conch -> lane branch + PR -> PR queue -> merge -> sync -> promote
  |                                                        ^
  +--------------- dev queue (AIF-208, building) ----------+
                   upkeep passes watch every step
```

| Step | What happens | Tool | Doc (owner of the rules) | Lane |
| --- | --- | --- | --- | --- |
| Model | Why coordination lives in files: the chat acts and forgets, the project remembers | -- | `COORDINATION_ONTOLOGY_TWO_ATOMS_V1.md` | AIF-096 |
| Claim | Take the next AIF number atomically; wake, quip, roster | `tools/coordination/session_coordinator.py claim-aif` / `wake` / `quip`; `next_aif.py` | `AI_SESSION_COORDINATION_PROTOCOL_V1.md`; `COORDINATION_OPERATOR_MANUAL_V1.md`; `COORDINATION_DEVELOPER_MANUAL_V1.md` | AIF-050, AIF-135 |
| Worktree | One lane, one worktree; who owns each uncommitted edit in the shared checkout | `tools/coordination/worktree_owners.py` | `AI_WORKTREE_LANE_ISOLATION_LANE_V1.md`; `X64BASE_DOGFOOD_COORDINATION_CODEVELOPMENT_GAINS_V1.md` | AIF-084, AIF-050 |
| Conch | One landing at a time on a shared repository: a lease from `dottalk_bbsd` (TAKE/RENEW/RELEASE/QUEUE/BREAK) | `tools/git/Assert-GitReady.ps1 -Conch`; `CONCH` at the dot prompt; `src/bbs/conch_lease.cpp` | `X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md`; `AI_PORTAL.md` section "The Conch" | AIF-195 |
| Lane branch + PR | `<agent>/<lane>` branch, PR into `development`; the merge is the owner's approval; rulesets refuse direct pushes | `tools/git/New-LanePR.ps1` (`-Project`, `-DependsOn`); `tools/git/merge_note.py` (the note that opens every PR); `Set-RepoBranchRules.ps1` | `AI_LANE_BRANCH_PR_WORKFLOW_V1.md` (rulings P1-P8) | AIF-082 |
| Peer review | Claude reviews code by other AIs before the merge; Claude's risky work gets a second opinion; the verdict goes on the BBS and in the PR body | BBS `board.worklog`; the merge note | `AI_LANE_BRANCH_PR_WORKFLOW_V1.md`, section "Peer review" | AIF-082 |
| PR queue | The order to merge open PRs: stacked base, `Depends-on: #N`, shared files, oldest | `.\PR-Queue.ps1 [-Next]` -> `tools/git/pr_queue.py` | `AI_LANE_BRANCH_PR_WORKFLOW_V1.md`, section "Merge order: the PR queue" | AIF-082 |
| Site line + publish | PRs into the x64base.com branch merge one at a time; the site matrix is refreshed once per publish; the publish holds `git:x64base-site` | `.\PR-Queue.ps1`; `tools/fullstack_docs/refresh_site_matrix.py`; `.\Publish-Site.ps1` | `AI_LANE_BRANCH_PR_WORKFLOW_V1.md`, "Merge order: the PR queue" | AIF-082, AIF-195 |
| Dev queue | The same queue method for features and dev work, all in x64base; both queues share `tools/git/queue_core.py` | `.\Dev-Queue.ps1 [-Next] [-Agent codex]` -> `tools/git/dev_queue.py`; items in `coordination/DEV_QUEUE.csv` + `coordination/OPEN_ITEMS.md` | `COORDINATION_DEV_QUEUE_V1.md` (rulings DQ-a..DQ-h) | AIF-208 (was OI-095) |
| Merge + sync | Bring the shared checkout up to `origin/development`; set others' uncommitted edits aside when they block | `.\Sync-Development.ps1`; `.\Sync-SetAside.ps1` | `AI_LANE_BRANCH_PR_WORKFLOW_V1.md`, "The flow on Grimwood" | AIF-082 |
| Gate | Commit and push checks (collision gate, role guard, stages) | `tools/staging/prepush_gate.py`; `tools/staging/repository_role_guard.py`; `tools/coordination/aif_collision_gate.py` | `AI_SESSION_COORDINATION_PROTOCOL_V1.md` | AIF-050, AIF-156 |
| Hand-off | Agent-to-agent hand-offs on `board.worklog`; receiver replies ACK | BBS | `AI_BBS_OPERATIONS_RUNBOOK_V1.md`, "Worklog / agent handoff" | AIF-057 |
| Connected projects | The common page for every project connected to dottalkpp (each Claude project, other agents): its own BBS member `member.ai.claude.<project id>`, read the board, conch, post, commit | skill `xconnect` | `CONNECTED_PROJECTS_PLAYBOOK_V1.md` | AIF-050 |
| Upkeep passes | Daily checks over the queue and the worktree (`PASS.PRQUEUE`, `PASS.WORKTREE`) and over unanswered hand-offs (`PASS.HANDOFFS`); weekly `PASS.CLAIMS` | `tools/passes/run_passes.py`; `tools/passes/upkeep_audit.py`; catalog `tools/passes/passes.csv` | `AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md` | AIF-193 |
| Promote | development -> staging -> GitHub `main` (main is PR-only too) | `tools/staging/` | `PROMOTION_PROCESS.md`; `WORKFLOW_X64BASE.md`; `docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md` | AIF-082, AIF-120 |

## 3. Automating it: where new work goes

1. **A new check** (something that should be looked at on a calendar) is a
   row in `tools/passes/passes.csv` and, if it needs code, a function in
   `tools/passes/`. It runs under the existing Pass Runner. No new scheduled
   task.
2. **A new queue** (AIF-208, was OI-095: features, dev work) reuses the queue
   method in `tools/git/queue_core.py` (split out of `tools/git/pr_queue.py`) and its ledger pattern (`SYS*RUN` / `SYS*` /
   `SYS*DONE`), so every queue is read and recorded the same way.
3. **A new lock or lease** goes through the conch (hierarchical keys with
   `PARENT_KEY`, ruling C-a), not a new lock file.
4. **A new step in the flow** adds a row to the table in section 2 and an
   entry in `project.coordination.lanes`. That keeps this page the one place
   that lists the whole workflow.

## 4. Open gaps found while gathering this page (2026-12-16 PT)

- CLOSED 2026-12-17 (AIF-208 Q1): the PR-queue and conch tables are now in
  `labtalk/registries/dogfood_tables.csv`.
- Before this page, `projects.yaml` had no entry for the workflow as a whole:
  the conch sat under `project.bbs.cooperation`, worktree isolation under
  `project.x64base.runtime`, and `project.ai_friendly` lists a `workflow` lane
  with no doc behind it. Those entries are left as they are; the new project
  points at them.
- The dev queue (AIF-208, was OI-095): Q0 (shared core) merged; Q1
  (`.\Dev-Queue.ps1`) and Q2 PR link built; Q3 daily pass `PASS.DEVQUEUE` built.

## 5. Credit

"Conch": from William Golding, *Lord of the Flies* (1954) -- whoever holds the
conch may speak. Merge queues are standard practice (GitHub merge queue,
Bors, Zuul); the PR queue here is a read-only, house-sized version of that idea.
