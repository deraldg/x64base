# Repository Role Instructions

**Start at `labtalk/ai_portal/AI_TIER1_SEED_V1.md`** -- the canonical Tier 1
body, roughly 8 KB: repository roles, mutation guard, git rules, house
conventions, a pointer table for perishable state, a trigger index for
everything deeper, and a five-question readiness self-check. If you cannot
answer those five, keep reading.

This file is a shim over that seed and must not restate it. Two shims that
restate will diverge, and have (AIF-082, 6.8a).

## Non-Negotiable Repository Roles

Reproduced verbatim, and only this, because it is the one fact whose corruption
damages every decision downstream.

| Location | Branch | Role |
| --- | --- | --- |
| `D:\code\ccode` | `development` | Sole development and authoring workspace |
| `C:\x64base` | `main` | Sterilized publication staging for GitHub `main` |

Never author original work in `C:\x64base`. **Never push or merge `development`
to `main`.** A push from `D:\code\ccode` may target only `development`, and only
when the maintainer explicitly authorizes it. Work flows one way: develop,
promote, publish. Never backward.

**AI lanes land by pull request (owner ruling 2026-12-10).** Each lane works on
its own branch `<agent>/<lane>` in its own worktree, pushes that branch and
opens a PR into `development`; the owner merges. Do not push `development`.
How: `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`
(`tools/git/New-LanePR.ps1`, `tools/git/Sync-Development.ps1`).
Every PR body opens with the merge note: safe to merge or not, which project it
is from, whether it adds a regression spec, and `Depends-on: #N` for each open PR
that must merge first (`New-LanePR.ps1 -Project <name> -DependsOn N`, or
`python tools/git/merge_note.py`; same doc, "The merge note"); the owner merges in the order
`.\PR-Queue.ps1` prints, or several at once as a batch (`.\PR-Batch.ps1`). Routine PRs reach the owner
only in batches: send no single merge link unless it is urgent. Leave
`coordination/DEV_QUEUE.csv` alone in a PR that rides a batch and ask for the row
in the PR body instead (same doc, "Merge order: the PR queue" and "Batches").
Who reviews your code, who publishes the websites, what counts as an assignment,
and what the Lounge is for: the seed, section 2a. It binds every AI and bot.

The durable contract is
`docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md`. If an older
document calls `C:\x64base` a backup, mirror, disposable tree, or development
workspace, that description is superseded.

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

## Build only the targets you need (owner ruling 2026-12-25)

**Name your build targets (owner ruling 2026-12-25):** use `--target` whenever possible:
`.\build.ps1 -Target dottalkpp,<your tests>`. Full builds are for releases, shared core code
and full regression runs. Rule: `BUILDING.md`, "Build only what you need".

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

## Maintenance rule for this file (AIF-082, 6.11)

Always-read surfaces amplify whatever they contain, correct or stale, with no
retrieval friction to slow a bad fact down. Delivery is not accuracy. So this
file carries only **invariants** and **pointers to maintained artifacts**. No
perishable literals -- no versions, counts, lane states, or current targets. If
an agent can cheaply measure it, say "measure it" rather than asserting it.
Perishable state lives behind the pointer table in the seed.
