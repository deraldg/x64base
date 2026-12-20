# Planning tools and x64base: refine, integrate, or offer integration (scoping v1)

Status: APPROVED. Derald chose option D (mix: one-way views) on 2026-12-19 PT, which approves
rulings PT-a..PT-h as written. Each build step still needs its own go.
Lane: AIF-210 planning_tools (Derald 2026-12-19 PT: planning takes 210; the unmerged
Snowflake branch renumbers when filed).
Date: 2026-12-19 PT
Asked by: Derald, project chat 2026-12-19 PT ("this title 'Planning Software' links to these
points elaborated, added to the website matrix and given an aif number for a decision, do we
continue and refine what we have so far, or integrate, offer integration, etc." ... "mull this over")
Measured against: D:\code\ccode development 55258bccd; site D:\dev\x64base-site branch
claude/project-thread-s6mew5 (dev preview shown in Derald's screenshot).

## 1. The question in plain words

The Laboratory Campus SDLC page (site `docs/labtalk/sdlc`, section "Planning Software")
says campus planning "will later map to Planner, Microsoft Project, OpenProject, or another
planning tool." In practice the project has never used any of those. It has planned
in-house the whole time: Derald's top-down goals and rulings meet the bottom-up findings
from the code, the tests and the docs, and they join at the dev queue and the PR order.

Derald also noticed that the ODBC driver, the ODBC client, and the M365/Entra connection
might make those outside tools close to plug and play. This paper checks how close each
one really is, and asks him to pick a direction.

## 2. Prior art

### 2.1 In our tree (measured)

| What | Where | What it already does |
|---|---|---|
| Planning adoption model (Jul 2026) | `docs/planning/SDLC_PDLC_PLANNING_ADOPTION_v0.md` | Already names Planner, MS Project and OpenProject; maps portfolio/program/lab/work package/proof gate to plan/bucket/epic/task/milestone; lists 13 required task fields; sets the **Adoption Rule**: a Planner bucket or Project task never becomes the authority. Its first import list PLAN-001..007 is stale (Jul 2026). |
| Planning folder index | `docs/planning/README.md` | "future export to planning software". |
| Dev queue (AIF-208, Q0-Q4 done 12-16) | `coordination/DEV_QUEUE.csv` (158 items), `tools/git/dev_queue.py`, `Dev-Queue.ps1`, `tools/git/queue_core.py` | The real planning surface today: items, priority, size, status, owner, DEPENDS, NEEDS_RULING, topo order (READY/WAIT/BLOCKED). |
| Queue ledger as x64 tables | `dottalkpp/data/metadata/reports/SYSQRUN/SYSQITEM/SYSQDONE.dbf` (seed `SYSQ_SEED_v1.dts`) | The plan already exists as tables an ODBC client could read. |
| PR queue + pass | `tools/git/pr_queue.py`, `PASS.DEVQUEUE` / `PASS.PRQUEUE` in tools/passes | Staleness and cycle checks on the plan. |
| Tracking tables (AIF-086) | `include/portal/tracking_schema.hpp`: SYSLANE, SYSRUN, SYSRUNLANE, SYSPROOF, SYSTASK | Lanes, runs, proofs, tasks. SYSTASK folded into the dev queue (DQ-d). |
| AIF intake + claims | `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md`, `coordination/aif/*.claim`, `AIFgen.ps1` | Top-level decisions and lanes (claims end at AIF-209 on Grimwood). |
| Coordination front door | `docs/maintenance/COORDINATION_WORKFLOW_V1.md`, `project.coordination` in projects.yaml | Where "how we plan" already lives. |
| Open items | `coordination/OPEN_ITEMS.md` | Short-lived asks with NEXT LOOK dates. |
| Portal concept | `labtalk/LABTALK_PORTAL_CONCEPT_v0.md` line 124 | "External tool: ... MS Project/Planner export -- Launch if configured." |
| Our connections | ODBC driver (AIF-177, 0.3.4, proven with Access, DBeaver, SQL Server linked server); ODBC client (AIF-205: ODBC IMPORT/SCHEMA, CONNECT SAVE); M365 command (AIF-199 S1-S5: AUTH, ME, LIST CAL/MAIL/FILES, SEND, INTO); WEB / `cli::net::http_request` (AIF-197) | The pieces Derald means by "plug and play". |
| Diagrams | Mermaid CLI 11.16.0 pinned, `render_manual_mermaid.py` | Mermaid has a `gantt` diagram type; we don't use it yet. |
| Website matrix | `tools/fullstack_docs/website_section_matrix_v1.csv` rows 953-958 | `docs/labtalk/sdlc#planning-software` already has a row (dynamic, manual, source = the adoption doc + LabTalk SDLC framework + diagrams). |

So the "plan" Derald describes is already written down: the July adoption doc is the
top-down half, and the dev queue plus the SYSQ tables are the bottom-up half. The site
section is the only part that still reads as if a tool will be picked later.

### 2.2 Outside (checked 2026-12-19)

- **Microsoft Planner** (Graph `/planner/...`). Graph's own permission table for creating
  a task says delegated **personal Microsoft account: Not supported**. Planner needs a work
  or school account and a Microsoft 365 group (`Tasks.ReadWrite`, or `Group.ReadWrite.All`).
  Source: https://learn.microsoft.com/en-us/graph/api/planner-post-tasks
- **Microsoft To Do** (Graph `/me/todo/...`). Works with personal accounts
  (`Tasks.ReadWrite`). Source:
  https://learn.microsoft.com/zh-tw/graph/api/todotasklist-post-tasks?view=graph-rest-1.0
- **Microsoft Project.** Project Online retired 2026-09-30; Project desktop carries on
  standalone; Microsoft points scheduling to Planner or Project desktop. Source:
  https://learn.microsoft.com/planner/prepare-for-project-online-retirement .
  Project desktop **can't open or save ODBC or Access (.mdb) projects** anymore. It
  imports/exports whole projects only as XML (MSPDI); Excel/CSV/text carry field data only.
  Source: https://support.microsoft.com/en-US/project/file-formats-supported-by-project-desktop .
  It is paid (students usually get it through a school licence).
- **OpenProject.** Open source, GPLv3, free Community edition, self-hosted (Docker, DEB/RPM);
  REST API v3 in HAL+JSON with API-token (Bearer or Basic) or OAuth 2.0. Sources:
  https://www.openproject.org/docs/api/introduction/ ,
  https://www.openproject.org/community-edition , https://en.wikipedia.org/wiki/OpenProject .
  Third-party OpenProject MCP servers exist (not evaluated).
- Others worth naming for students (not checked in depth): GanttProject (open source,
  reads MSPDI XML), MPXJ (library that reads/writes Project files), Mermaid gantt (already
  in our toolchain).

## 3. What each tool would really take over our connections

"Plug and play" is true for some of these and not for others.

| Tool | Route Derald had in mind | What is really there | What it would take | Fit with house rules |
|---|---|---|---|---|
| Any ODBC client (Access, Excel, LibreOffice Base, Power BI, DBeaver) | Our ODBC driver | Driver proven with Access, DBeaver, SQL Server. SYSQITEM/SYSQRUN/SYSQDONE are x64 tables. Not yet tried against the SYSQ tables. | **Nearly zero code.** A check script that opens SYSQITEM over the driver in Access/Excel and compares counts with `Dev-Queue.ps1`. Read-only. | Dogfoods the driver. LibreOffice and DBeaver CE are free. **This is the real plug and play.** |
| Microsoft Project desktop | ODBC / Access | **Dead end.** Project dropped ODBC and MDB storage. | A new MSPDI XML writer (we have no XML writer; pugixml is only "later" in the data-formats lane), or a CSV/Excel route through Project's import wizard (field data only; we write no XLSX). One-way out only. | Paid tool. Weakest fit for "free for students". |
| Microsoft Planner | Graph via our M365 command + Entra app | M365 command has the token helper, per-scope AUTH and Graph calls. But the Entra app lives in Derald's personal directory with his personal account, and **Planner refuses personal accounts**. The school account is on hold until the school agrees. | A work/school tenant first, then `AUTH FOR PLANNER` + list/push slices (same pattern as LIST CAL). Group and plan setup on the tenant side. | Blocked today, not by code. Students with school accounts could use it if their school allows the consent. |
| Microsoft To Do | Graph | Works with personal accounts today. | One small M365 slice (`AUTH FOR TASKS`, `LIST TASKS`, maybe `INTO`), same shape as S2. | Free with a Microsoft account, but it is a to-do list, not a planner (no dependencies, no Gantt). |
| OpenProject | REST | `cli::net::http_request` (WEB, AIF-197) and nlohmann-json are in the tree; the ODBC client gives the import side a pattern. No OpenProject server exists here. | Stand up Community edition (Docker on WSL, local-only), then a one-way push of DEV_QUEUE items as work packages (with DEPENDS as relations), then a read-back for a round-trip check. A new command or a Python tool through pydottalk. | Open source, free, self-hostable: **best fit** for the "tools we teach with" rule. |
| Mermaid gantt | Our own render pipeline | Mermaid CLI pinned, render script exists. | Generate a gantt `.mmd` from DEV_QUEUE (dates come from RAISED/DONE in SYSQ tables). | Free, already ours, no server. |

Entra itself is just the sign-in. It only helps for Planner and To Do, and for Planner
it doesn't help until there is a work or school tenant.

## 4. Options

**A. Refine in-house only.** Keep the dev queue and the AIF/OI system as the only planning
surface; rewrite the site section to say so; drop the tool names.
- Pro: no new surface; matches how the project really works; nothing to maintain.
- Con: throws away a teaching point (students will meet Planner/Project/OpenProject at
  work); leaves the ODBC "plug and play" claim unproven.

**B. Integrate (two-way sync with one outside tool as a working surface).**
- Pro: a richer board (Gantt, drag and drop) for Derald.
- Con: breaks the July Adoption Rule (the tool starts to compete with the repo as the
  authority); two-way sync is the hardest and most fragile kind of integration; Planner is
  blocked by account type; Project is paid. Platinum cost for a one-person project.

**C. Offer integration as a student-facing feature only** (LabTalk lab: "plan your lab in
OpenProject / Planner from x64base"), without using it ourselves.
- Pro: good teaching value.
- Con: not dogfooded, so it rots; we would teach a path we don't walk.

**D. Mix (recommended): in-house stays the authority; outside tools are one-way views,
proven in order of cost.**
1. Refine: the dev queue + AIF intake + rulings are the plan of record (already true);
   fold the stale PLAN-001..007 rows into DEV_QUEUE or mark them done.
2. Prove the zero-code view first: read SYSQ tables over our own ODBC driver from Access
   and LibreOffice/Excel (check script, read-only).
3. Add a Mermaid gantt view of the queue on our own toolchain.
4. Student-facing integration target = OpenProject Community (free, open source): one-way
   push from DEV_QUEUE, with a read-back check. Local-only server first.
5. Microsoft Project: MSPDI XML export only, later, if a class needs it. No ODBC route
   exists.
6. Planner: parked until a work/school tenant exists with the school's permission.
   To Do: optional small M365 slice, no deadline.
- Pro: keeps the Adoption Rule; dogfoods ODBC and Mermaid first; gives students a free tool
  path; each step can stop on its own.
- Con: still several steps; OpenProject needs a local server to keep alive.

## 5. Proposed rulings (PT-a .. PT-h)

| # | Ruling | Recommendation |
|---|---|---|
| PT-a | Direction | Option D: in-house is the authority, outside tools are one-way views. |
| PT-b | Authority order | Keep the July Adoption Rule unchanged (source/runtime proof > charter > maintained doc > planning tool > website). |
| PT-c | Plan of record | DEV_QUEUE.csv + SYSQ tables for work items; AIF intake for decisions/lanes; OPEN_ITEMS for short asks. Retire PLAN-001..007 into the queue. |
| PT-d | First proof | Read-only ODBC view of SYSQITEM/SYSQRUN/SYSQDONE from Access and one free client (LibreOffice Base or DBeaver CE). |
| PT-e | Own view | Mermaid gantt generated from the queue (build-time, like the manual diagrams). |
| PT-f | Student-facing tool | OpenProject Community, local-only, one-way push + read-back. Two-way sync never without a separate ruling. |
| PT-g | Microsoft tools | Project: MSPDI XML export later, no ODBC route. Planner: parked until a work/school tenant with permission. To Do: optional slice, no deadline. |
| PT-h | Site + matrix | Elaborate the section into its own page `docs/labtalk/planning-software`; the SDLC section shrinks to two lines plus a link; matrix rows added; review in dev before publish. |

Each build step after the rulings is a separate DEV_QUEUE item that needs its own "go".

## 6. Proposed site wording

### 6.1 Replacement for the section on `docs/labtalk/sdlc`

> ## Planning Software
>
> The campus is planned in-house. Top-down goals and owner rulings meet bottom-up findings
> from the code, tests and documentation in one maintained dev queue. Outside planning
> tools are views over that plan, never the authority.
> [How planning works, and which tools connect](/docs/labtalk/planning-software)

### 6.2 New page `docs/labtalk/planning-software` (draft)

> ---
> title: "Planning Software"
> description: "How x64base, DotTalk++ and LabTalk are planned, and how outside planning tools connect."
> ---
>
> ## How we plan
>
> x64base has always been planned in-house, with a top-down / bottom-up bridge. From the
> top, the owner sets goals and makes rulings, and each lane gets a scoping document with
> its prior art, options and decisions. From the bottom, the code, the tests and the
> documentation keep finding things: bugs, gaps, and better ideas. The two meet in one
> place, the dev queue, where every item is one pull-request-sized step with its
> priority, size, owner and dependencies.
>
> ## Where the plan lives
>
> | Layer | Source of record |
> |---|---|
> | Decisions and lanes | AIF intake queue and its claim files |
> | Work items | `coordination/DEV_QUEUE.csv`, mirrored into the x64 tables SYSQRUN, SYSQITEM and SYSQDONE |
> | Short open asks | `coordination/OPEN_ITEMS.md` |
> | Lifecycle model | `docs/planning/SDLC_PDLC_PLANNING_ADOPTION_v0.md` |
>
> The plan is stored as x64base tables, so the project plans with its own database.
>
> ## The authority rule
>
> A planning tool is a working surface, not the authority. When they disagree, this order
> wins: runtime proof, then the SDLC charter, then the maintained documents, then any
> planning tool, then this website.
>
> ## Connecting outside tools
>
> | Tool | How it connects | Status |
> |---|---|---|
> | Access, Excel, LibreOffice Base, DBeaver | Read the queue tables over the x64base ODBC driver | planned |
> | Mermaid gantt | Generated from the queue with the same Mermaid pipeline as the manual | planned |
> | OpenProject (open source) | One-way push of queue items over its REST API | planned |
> | Microsoft Project desktop | XML (MSPDI) export; Project no longer opens ODBC or Access projects | planned, later |
> | Microsoft Planner | Microsoft Graph; needs a work or school account | parked |
> | Microsoft To Do | Microsoft Graph through the M365 command | parked, optional |
>
> Each row moves to "real" only with a linked proof, like every other campus item.
>
> ## Credits
>
> Mermaid (MIT), OpenProject (GPLv3, OpenProject GmbH and contributors), Microsoft Planner,
> Project, To Do and Graph (Microsoft).

The status words reuse the page's own Campus State Model (real / dev / plugged/stubbed /
planned). "parked" would be a new word on that page; we can use "planned" instead if you
prefer to keep the model's four states.

## 7. Proposed website matrix rows

Existing row 958 (`docs/labtalk/sdlc#planning-software`) stays; its heading/text change
only. New rows for the new page (same columns as `website_section_matrix_v1.csv`):

```
route,section_anchor,url,level,heading,content_kind,update_by,legacy_class,source_of_record,stale_trigger
docs/labtalk/planning-software,,https://x64base.com/docs/labtalk/planning-software/,0,(page),dynamic,manual,maintained,docs/planning/SDLC_PDLC_PLANNING_ADOPTION_v0.md; docs/maintenance/PLANNING_TOOLS_DECISION_SCOPING_V1.md; coordination/DEV_QUEUE.csv,a change to the tracked subject named in source_of_record
docs/labtalk/planning-software,how-we-plan,...#how-we-plan,2,How we plan,static,manual,maintained,(same),(same)
docs/labtalk/planning-software,where-the-plan-lives,...#where-the-plan-lives,2,Where the plan lives,dynamic,manual,maintained,(same),(same)
docs/labtalk/planning-software,the-authority-rule,...#the-authority-rule,2,The authority rule,static,manual,maintained,docs/planning/SDLC_PDLC_PLANNING_ADOPTION_v0.md,(same)
docs/labtalk/planning-software,connecting-outside-tools,...#connecting-outside-tools,2,Connecting outside tools,dynamic,manual,maintained,docs/maintenance/PLANNING_TOOLS_DECISION_SCOPING_V1.md,a status change of any tool row
docs/labtalk/planning-software,credits,...#credits,2,Credits,static,manual,maintained,docs/manuals third-party credits,a new tool row
```

The matrix is built by `build_website_section_matrix.py --write`, with a source override in
`website_section_overrides_v1.yaml`, and the site JSON must be re-derived before and after
the ccode matrix commit (order rule from the Dec 7 audit).

## 8. AIF intake (filed as AIF-210 after the 2026-12-19 PT ruling)

- Number: from `.\AIFgen.ps1 -Lane planning_tools` on Grimwood, after the ruling.
- **AIF-210 watch:** Claude's unmerged branch `claude/aif-210-snowflake-plan` holds an
  AIF-210 claim that is not on Grimwood. AIFgen would hand out 210 next. Recommended: when
  this lane is filed, if AIFgen returns 210, stop and settle Snowflake's number first (Derald
  ruled 12-19 to keep that branch and renumber it to whatever AIFgen gives Grok's bot).
- Lane: `planning_tools` under `project.coordination` (planning is part of the Coordination
  workflow; dev queue is its sibling lane).
- Title: "Planning tools: in-house plan of record, outside tools as one-way views".
- Kind: decision + backlog. Owner: member.derald (rulings); builder: Claude; no deadline.
- Source: project chat 2026-12-19 PT; this scoping doc (lands as
  `docs/maintenance/PLANNING_TOOLS_DECISION_SCOPING_V1.md`).
- Dev-queue items it would seed (each needs its own go): (1) retire PLAN-001..007;
  (2) ODBC read-only view check of SYSQ tables; (3) Mermaid gantt from the queue;
  (4) site page + matrix rows (dev review first); (5) OpenProject local server + one-way
  push (no deadline); (6) MSPDI export (parked); (7) Planner (parked, needs tenant);
  (8) To Do slice (parked, optional).
