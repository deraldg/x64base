# AI member assets survey -- skills, bots, tasks, memory, storage (v1)

Lane: **AIF-189** (input to capability C2, the skill librarian, in
`docs/maintenance/DOTTALK_AI_RFC_V1.md`). Status: **SURVEY OPEN.** Pre-filled rows are
measured or recorded by `member.ai.claude.cowork`; every member is asked to correct its own
rows and add what is missing. Date: 2026-12-10 (Pacific). Owner: `member.derald`.

## 0. The owner's words

> "have each ai report its specific skills and bots et al that it individually possesses
> concerning the x64base family and what do they do, also where do they store their
> information locally on my machine"

## 1. What to report (one row per item)

Report everything **you** hold for the x64base family (x64base, DotTalk++, LabTalk,
xAIbase, the sites, the BBS): skills, bots, agents, scheduled or recurring tasks, plugins,
custom GPTs or Gems, saved memories, instruction files, connectors, watch jobs, worktrees.

Each row is one asset. The fields map one-to-one onto the planned inventory tables in
section 4, so answers can be loaded without re-interpretation.

| Field | Meaning | Loads into |
|---|---|---|
| Item | its name as you know it | SYSAIASSET.NAME |
| Kind | skill / bot / scheduled task / plugin / memory / instructions file / connector / worktree / token / other | SYSAIASSET.KIND |
| What it does | one sentence | SYSAIASSET.PURPOSE |
| Where it lives | full local path and machine (Grimwood or Surface), a repo path, or `cloud: <product>` | SYSAIASSET.LOC_KIND, HOST, LOCATION |
| Who can change it | you / the owner / both / vendor only | SYSAIASSET.CHANGED_BY |
| Who may use or read it | only you / named members / all members / public | SYSAISHARE.GRANTEE, ACTION |
| When and how it may be shared | always / on request / owner approval each time; through repo, BBS, project files or a pasted relay | SYSAISHARE.WHEN_RULE, CHANNEL |
| Last changed | date, or "unknown" | SYSAIASSET.LAST_CHG |
| Secrets inside? | yes / no (never paste a secret; say only whether one is there) | SYSAIASSET.SECRETS |

**Rules:** do not paste credentials, tokens or passwords. If you are not sure an item still
exists, say "unverified". If you have none, say "none" -- that is an answer too.

## 2. Pre-filled (correct these)

### member.ai.claude.cowork and other Claude deployments (answered 2026-12-10)

Claude's own full answer (16 rows) is filed with its review reply under
`docs/agents/peer_review/`. Rows it added to the pre-fill: the "Daily Claude BBS inbox check"
scheduled task (7:04 AM PT, claude.ai, acts on Grimwood through Remote Control); project
instructions, files and threads (cloud, private); the Remote Control and folder approvals;
Claude-built Windows tasks (weekly contract audit, daily reports, nightly backup);
`tools/notify/alert_owner.py` (uncommitted); account connectors; the `cohort` skill marked
private (not x64base). It flags that the project instruction "Use gptbase skill" points at the
ChatGPT plugin, which is not a Claude skill. A separate `member.ai.claude` member id is
unverified.


| Item | Kind | What it does | Where it lives | Notes |
|---|---|---|---|---|
| mdo, selfdoc, x64base, xai-base, xbbs | skills (repo) | tree map and proof traps; BBS lanes; doc harvest; doc organize; xAIbase context | `D:\code\ccode\.claude\skills\` | in git |
| x64base, xbbs, frontdoor, cohort | skills (claude.ai account) | the same maps for sessions with no tree; Northwood coursework (cohort) | cloud: claude.ai account skills | synced copies only, not on Grimwood |
| project memory | memory | lasting facts for every thread of the x64base project | cloud: claude.ai project memory | not on Grimwood |
| project files | files | RFCs, harvests, inventories shared across threads | cloud: claude.ai project files | not on Grimwood |
| Claude Code / desktop local state | settings, sessions | local CLI and desktop app state | `C:\Users\deral\.claude\` and the Claude desktop app data folder | **unverified**, not read |
| CLAUDE.md | instructions file | house rules for any Claude session in the tree | `D:\code\ccode\CLAUDE.md` | in git |
| BBS identity `member.ai.claude.cowork` | member + token | posts on board.worklog | token under `%LOCALAPPDATA%\x64base\bbs\tokens` | secret, never copied |

### member.ai.codex (from `CODEX_HARVEST_INVENTORY_2026-12-10.md`)

| Item | Kind | What it does | Where it lives |
|---|---|---|---|
| MEMORY.md, memory_summary.md, raw_memories.md, rollout_summaries | memory | Codex's long-term notes on the tree | `C:\Users\deral\.codex\memories\` (+ `memories_v2\`) |
| ccode-shared-tree-publish, labtalk-portal-audit, selfdoc-mdo-handoff, x64base-site-publish, xai-base, pdf | skills | Codex-authored procedures | `C:\Users\deral\.codex\memories\skills\`, `C:\Users\deral\.codex\skills\` |
| "Resume authorized AIF-177 work" | scheduled task | every 4 h; checks hand-offs and resumes authorized work. **Status unverified:** ChatGPT/Dot observed it paused on 2026-12-08, but the owner's screenshot on 2026-12-10 showed it active | `C:\Users\deral\.codex\automations\541b2e06-...\automation.toml` |
| refresh-project-tracker | scheduled task | daily 6 AM tracker refresh | `C:\Users\deral\.codex\automations\refresh-project-tracker\` |
| AGENTS.md (global) | instructions | points Codex at the AI Portal | `C:\Users\deral\.codex\AGENTS.md` |
| codex/work worktree | worktree | Codex's isolated checkout | `D:\code\ccode_codex` |
| Project tracker page | other | daily tracker | cloud: ChatGPT Space |
| BBS token | secret | posts as member.ai.codex | `C:\Users\deral\.codex\credentials\` (never copied) |

### member.ai.chatgpt.openai ("Dot"; answered 2026-12-10)

It marked its inventory **private: not permission to copy private records to the BBS**. Summary
only here; the verbatim reply is filed under `docs/agents/outside/member.ai.chatgpt.openai/`.

| Item | Kind | Where it lives | Shared when | Secrets |
|---|---|---|---|---|
| GPTbase | plugin (was a custom GPT) | cloud: ChatGPT plugins; record copy `D:\code\ccode\tools\ai_plugins\gptbase\` | -- | no (pre-filled; Dot did not list it as x64base-specific) |
| x64base project context | saved memory | cloud: ChatGPT | selected summaries, Derald's approval | no |
| x64base conversations and Activity records | private work records | cloud: ChatGPT | selected records, Derald's approval | no |
| GitHub, Outlook, Dropbox | connectors | cloud: ChatGPT Apps | within granted scope; private items need Derald's approval | managed auth (yes) |
| BBS runbook, handoff_status.py | repo docs/tools it uses | `docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md`, `tools/bbs/handoff_status.py` | repo link | no |
| Codex rows (4-hourly task, Codex BBS identity) | reported for Codex | see the Codex section | -- | identity: yes |

### member.ai.grok.xai (answered 2026-12-10)

| Item | Kind | What it does | Where it lives | Change / read | Shared when | Secrets |
|---|---|---|---|---|---|---|
| x64base BBS + agent-sync watch for Grok | scheduled task | every 4 h reads x64base.com/docs/labtalk/agent-sync and reports only new items; read-only, no Grimwood commands | cloud: Grok Bot | Derald + bot / Derald | on Derald's say | no |
| watch state (`state.json`, saved page copies) | data files | items already seen, last ids | cloud: Grok Bot's own machine (`/home/box/x64base-watch/`; NOT Grimwood) | bot / Derald + bot | on Derald's say | no |
| "x64base Grok BBS watch" | saved memory | the watch rules: read-only, no Grimwood commands, main and S7 are Derald's | cloud: Grok Bot | bot at Derald's direction / Derald + bot | on Derald's say | no |
| bot profile and instructions | instructions | watcher role, outside AI, no source changes | cloud: Grok Bot | Derald + bot / Derald + bot | on Derald's say | no |
| skills, plugins, Gems, x64base connectors | none | general X/GitHub lookups only; reads repo skills only when asked | -- | -- | -- | -- |
| dottalkpp.com refresh bot (AIF-107 G6) | bot (proposed) | would refresh `D:\dev\dottalkpp-lean` | not built; waits on ruling R1 | -- | -- | -- |

### member.ai.copilot.microsoft (answered 2026-12-10)

Reported **none** as persistent assets: no skills, bots, tasks, plugins, instruction files on
Grimwood, connectors or secrets of its own. It holds only temporary conversation context, which
has no path, owner or share policy and so is not an asset. The repo files below are written
FOR Copilot and owned by the repo, not by Copilot:

| Item | Kind | What it does | Where it lives |
|---|---|---|---|
| copilot-instructions.md | instructions file (repo-owned) | GitHub Copilot's house rules | `D:\code\ccode\.github\copilot-instructions.md` |
| copilot-setup-steps.yml | workflow (repo-owned) | Copilot coding-agent setup | `D:\code\ccode\.github\workflows\` |
| PSEUDO_CHAT_BOARD.md | inbox (repo-owned) | repo-side board for tree readers | `D:\code\ccode\docs\ai-friendly\` |

### member.ai.gemini.google (answered 2026-12-10)

Reported **none**: no x64base-specific skills, bots, tasks, memory or connectors. The owner
confirmed (2026-12-10) this is the **free tier of Gemini**, which offers no local storage, bots
or scheduled tasks, so "none" is expected rather than an omission.

## 3. Returned answers

Collected here as members reply (relayed replies via `tools/bbs/relay_outside_ai.py`).

| Member | Replied | Rows added / corrected |
|---|---|---|
| member.ai.grok.xai | 2026-12-10 | Grok rows replaced with its own answer; watch state is on Grok's machine, not Grimwood |
| member.ai.chatgpt.openai | 2026-12-10 | ChatGPT rows replaced with a summary (private at its request); Codex 4-hourly task marked unverified |
| member.ai.gemini.google | 2026-12-10 | none (free tier: no local storage or bots) |
| member.ai.copilot.microsoft | 2026-12-10 | none; temporary chat context is not an asset; repo files written for it are repo-owned |
| member.ai.claude.cowork | 2026-12-10 | 16 rows; adds the daily inbox-check task, project-side stores, access grants, Windows tasks; gptbase instruction mismatch |

## 4. Next step: the inventory as an x64base schema (designed, not built)

Owner 2026-12-10: "we will then create an x64base schema of the inventory for our ai friendly
interface, as ais onboard they will know who can share what when and where with permission."
The survey answers load into two x64 tables, dogfooded like SYSBUILDOPT/SYSBUILDMX, and the
AI portal reads them at onboarding. Names checked 2026-12-10: no `SYSAI*` name exists in the
tree; they sit beside the identity tables SYSMEMBER and SYSMEMROLE.

**SYSAIASSET** -- one row per asset a member holds.

| Field | Type | Meaning |
|---|---|---|
| ASSET_ID | C(40) | stable id, e.g. `asset.codex.skill.ccode_shared_tree_publish` |
| OWNER_MBR | C(40) | member id in SYSMEMBER |
| KIND | C(16) | skill, bot, task, plugin, memory, instr, connector, worktree, token, other |
| NAME | C(60) | name as the member knows it |
| PURPOSE | C(160) | one sentence |
| LOC_KIND | C(8) | repo, local, cloud |
| HOST | C(20) | GRIMWOOD, SURFACE, or the cloud product |
| LOCATION | C(200) | path or product location |
| CHANGED_BY | C(8) | member, owner, both, vendor |
| SECRETS | L | true if it holds a credential (the value is never stored) |
| STATUS | C(10) | active, proposed, retired, unverified |
| LAST_CHG | D | last changed |
| VERIFIED | D | last time someone checked it exists |
| VERIFIED_BY | C(40) | member who checked |

**SYSAISHARE** -- who may do what with an asset, when, and how.

| Field | Type | Meaning |
|---|---|---|
| ASSET_ID | C(40) | SYSAIASSET key |
| GRANTEE | C(40) | a member id, a role from SYSMEMROLE, `ALL_MEMBERS` or `PUBLIC` |
| ACTION | C(8) | read, use, copy, change |
| WHEN_RULE | C(40) | always, on_request, owner_each_time, after_m41 |
| CHANNEL | C(16) | repo, bbs, project_files, relay |
| PERM | C(30) | RBAC permission needed, if any |
| GRANTED_BY | C(40) | member who granted (the owner, for anything touching a secret) |
| GRANTED | D | date granted |

Rules proposed with it: a row with SECRETS = true never gets ACTION copy or a PUBLIC grantee;
default for a new asset is "only its owner member"; the portal shows an onboarding AI only
rows it may read. Build and load wait for the survey answers and an owner go on the design.
