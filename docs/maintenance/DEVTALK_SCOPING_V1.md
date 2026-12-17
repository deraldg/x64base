# x64base development environment (x64de; first called DevTalk) -- scoping (DQ-0064)

    Status   : RULED 2026-12-17 PT (round 2 plan approved); building as DQ-0066..DQ-0068.
    Answer   : member.ai.grok.xai, 2026-12-17 PT, read at development 6743ad9b0
               (verbatim copy: docs/agents/outside/member.ai.grok.xai/2026-12-17_devtalk-scoping.md)
    Brief    : docs/maintenance/DEVTALK_SCOPING_BRIEF_V1.md
    Filed by : member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm (owner pasted the reply)
    Deadline : none

Sections Q1-Q10 below are Grok's text as given. Claude's measured review is
the last section; where the two differ, the review says why.

## Q1. Definition

DevTalk is a documentation hub and coordination front door for the people and agents who build x64base, DotTalk++ and LabTalk. It is not an IDE or a new runtime tool. It collects existing setup, build, test, coordination, promotion and landing guidance so a new contributor (owner, outside human, or AI partner) can find the current path without hunting. Primary readers: the owner, outside contributors, AI agent partners (member.ai.*), and students who later contribute. It stays AI-optional: human-only build, test, claim, commit and promote must keep working if every AI tool vanishes (docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md, "The four layers").

## Q2. Placement

- Separate sibling of LabTalk (recommended). Pros: keeps student/teacher audience distinct from builder audience; campus does not become a dev-tool container; matches existing product list pattern (engine, DotTalk++, LabTalk, *Talk family). Cons: needs an explicit link so people discover it.
- Inside campus. Pros: one map. Cons: mixes audiences; AI-Assisted Development Lab already overlaps (labtalk/registries/campus_buildings.yaml, building.ai_assisted_development_lab).
- Above campus. Pros: none strong. Cons: makes LabTalk look like a subordinate of dev tools.

Recommendation: separate sibling. Campus only links outward (same pattern as Dataset Library).

## Q3. Campus link

Do not reuse building.ai_assisted_development_lab (it groups AI Portal + house Ollama; labtalk/registries/campus_buildings.yaml). Add a new building row only if the owner wants a visible campus doorway; otherwise no campus presence. Preferred: one lightweight link row that points out and owns nothing (campus buildings "own nothing" -- labtalk/LABTALK_CAMPUS_ARCHITECTURE_v0.md).

## Q4. Layer

LabTalk layer (tooling and process). It does not belong in x64base engine, DotTalk++ command surface, or xAIbase. It stays AI-optional (AI_ROLES_TAXONOMY_V1.md).

## Q5. Website

Place under Developer Resources sidebar (/docs/dev/...), beside "Developer Manual (Assembled)". No product card on the home page (it is not a runtime product). Existing /docs/dev/ pages stay where they are; DevTalk becomes an index page that links them. Any site change is reviewed by the owner on the local dev server (port 3002) before publish.

## Q6. Manual

Reuse existing developer-manual chapters (docs/manuals/developer/dev/): dev-02 (build/runtime layout), dev-17 (contributor rules), dev-21 (build system), dev-31 (AI Portal), dev-39 (promotion/release), dev-40 (gates), plus coordination docs. New chapters only for gaps (see Q9). Wire through the anchor map (docs/manuals/anchors/manual_generation_anchor_map_v1.csv). Content lands as dev-NN-*.md, not a separate book (DOTTALKPP_MANUAL_MATURITY_MODEL_V1.md: teach only proven forms).

## Q7. DQ-0039 and LABTALK_DEVELOPMENT_ENVIRONMENTS_v0.md

Absorb DQ-0039 (coordination/DEV_QUEUE.csv asks for a website "Development Environment" section). Link and later migrate the July 2026 tracker labtalk/LABTALK_DEVELOPMENT_ENVIRONMENTS_v0.md into DevTalk; do not leave it as the authority once DevTalk exists. COORDINATION_WORKFLOW_V1.md remains the coordination front door; DevTalk indexes it.

## Q8. Name

No clash with the TALK command or the *Talk family (TupTalk, TableTalk, RelTalk, MemoTalk, TurboTalk, ArcticTalk, Talk). "DevTalk" is clear and unused (brief: git grep -i devtalk = 0 hits). Keep it.

## Q9. Gaps (build order)

1. S: Index page under /docs/dev/ that lists existing coordination, build, and promotion docs (COORDINATION_WORKFLOW_V1.md, AI_LANE_BRANCH_PR_WORKFLOW_V1.md, etc.).
2. S: One new building-row or campus link decision (Q3).
3. M: Absorb DQ-0039 content into the index; mark the queue item done.
4. M: Migrate or retire LABTALK_DEVELOPMENT_ENVIRONMENTS_v0.md into the index.
5. M: New manual chapter for the human-side coordination front door (if not already covered by existing dev chapters).
6. L: Any actual IDE/tool surface (not recommended; Workbench already exists -- gui/uidef/WORKBENCH.md).

## Q10. Rulings

- R-a. Placement. Recommend: separate sibling of LabTalk.
- R-b. Campus presence. Recommend: one lightweight outward link, or none; do not reuse ai_assisted_development_lab.
- R-c. Website home. Recommend: /docs/dev/ index page under Developer Resources; no home-page product card.
- R-d. DQ-0039. Recommend: absorb.
- R-e. Name. Recommend: keep "DevTalk".
- R-f. Tool vs docs. Recommend: documentation hub only; not an IDE.

All site steps require owner review on the local dev server before any publish.

## Claude's review (2026-12-17 PT, measured at development 6743ad9b0)

Grok agrees with the brief's starting recommendation on every point and adds
R-f (documentation hub, not an IDE). Checked against the tree:

1. Q5 review port. The owner's review view is `start-ai.ps1` ->
   http://localhost:3000 (gateway; it proxies the site dev server on :3002).
   Say "the owner's start-ai review view", not a bare port.
2. Q9 item 5 already has an anchor. `ANCHOR-COORDINATION` in
   `docs/manuals/anchors/manual_generation_anchor_map_v1.csv` targets one
   developer chapter built from `COORDINATION_DEVELOPER_MANUAL_V1.md` +
   `COORDINATION_OPERATOR_MANUAL_V1.md`, plus a site "Development
   Environment" section (state `observed`). No `dev-NN` chapter covers
   coordination yet (`ls docs/manuals/developer/dev`). So gap 5 = write the
   chapter that row already names, not a new anchor; R-d (absorb DQ-0039)
   rides the same row.
3. Q4 layer vs Q2 product. "Sibling of LabTalk" is about the product and the
   audience; "LabTalk layer" is the four-layer map, where coordination tools
   were ruled LabTalk, not xAIbase (owner ruling 2026-12-03). Both hold.
4. Q3. Agreed: `building.ai_assisted_development_lab` groups the AI Portal and
   house Ollama, which is AI-side; DevTalk must stay AI-optional, so reusing
   that row would tie it to AI.
5. Q7. `labtalk/LABTALK_DEVELOPMENT_ENVIRONMENTS_v0.md` is a July draft with
   most rows `needs_verification`; migrating it means re-measuring each row
   (build recipes now live in dev-02/dev-21 and `AI_README.md`), not copying.
6. Not checked by Grok: the website repo is not public, so the sidebar facts
   come from the brief (measured in `config/sidebars.ts`, "Developer
   Resources", on the site branch, 2026-12-17).

Suggested first step after the rulings: Q9 items 1 + 3 together (one
`/docs/dev/devtalk` index page fed from `ANCHOR-COORDINATION`), owner review in
dev before any publish.

## Owner rulings (2026-12-17 PT, member.derald, in the Claude project)

Owner's words (quoted): "i do see devtalk as the development environment,
maybe devtalk is to cutesy. lets just call it the x64base development
environment as a catchall, like the website." -- "x64de? it should understand
fullsstack process, how to submit and queue pr , which scripts to run etc" --
"You and I know all of this together, if either one of is missing the work
suffers.. a good development environment diminishes those problems" -- "I do
not mean IDE in the context of rapid development for applications, maybe we
will evolve that someday but it is not on our radar at the moment" -- "i want
a more stable framework".

| Ruling | Outcome |
|---|---|
| R-e name | CHANGED. Name = **x64base development environment** (catch-all, like the website). Short id `x64de` proposed by the owner; working short name until he confirms. "DevTalk" retired. |
| R-f tool vs docs | CHANGED. Not docs-only and not a RAD IDE. A **stable framework** that knows the process: the full-stack documentation process, how to submit and queue a PR, which scripts to run and when. Goal: the project's working knowledge must not live only in the owner's head or only in an AI session. RAD IDE = maybe someday, not on the radar. |
| R-a placement | Not ruled separately. "Catch-all, like the website" reads as a project-wide umbrella, not a LabTalk building; round 2 confirms. |
| R-b, R-c, R-d | Not ruled yet; carried into round 2. |

## Round 2 brief for Grok (no deadline, scoping only, no code)

Redo the scoping for **x64de, the x64base development environment**, under
the rulings above. Read the brief (`DEVTALK_SCOPING_BRIEF_V1.md`) and this
document first.

Measured 2026-12-17 at development 6743ad9b0 (the problem in numbers):
57 `*.ps1` scripts sit at the repo root (`ls *.ps1`), with no single list of
which are current, which are retired, and which order they run in; the
LabTalk Portal launcher (`labtalk/registries/portal.yaml`, section
`portal.launchers`) lists some of them.

Prior art the framework must build on, not replace:
- Queues and landing: `Dev-Queue.ps1` / `tools/git/dev_queue.py`
  (`coordination/DEV_QUEUE.csv`), `PR-Queue.ps1` / `tools/git/pr_queue.py`,
  `tools/git/New-LanePR.ps1`, `Sync-Development.ps1`, `Sync-SetAside.ps1`,
  the conch (`AI_PORTAL.md`, "The Conch").
- Full-stack documentation: `tools/fullstack_docs/run_fullstack_docs.py`
  (named, re-runnable stages), `docs/maintenance/lanes/full_stack_documentation/`.
- Checks and schedules: `tools/staging/prepush_gate.py`, `tools/passes/`
  (Pass Runner), `tools/recipes/run_recipe.py`.
- Starting things: `datarun.ps1`, `build.ps1`, `start-ai.ps1`,
  `launch_portal.ps1` + `portal.yaml`.
- Knowledge: `docs/maintenance/COORDINATION_WORKFLOW_V1.md`, the dev chapters,
  `labtalk/ai_portal/recall.py` (AI-side "which files for this task").

Questions:
- Q1. What does "understands the process" mean concretely: one front-door
  command (for example `.\x64de.ps1 <verb>`) over the existing scripts, a
  registry of processes and scripts (dogfooded as x64 tables or a CSV), the
  developer-manual chapter, or all three? Show how each existing script maps in.
- Q2. Which processes go in first (suggested: land a change by PR, full-stack
  documentation run, sync after merge, build + check), and what each step's
  command and proof of success is.
- Q3. How it stays current (a gate or a scheduled pass that fails when a root
  script is not registered, like `test_launcher_paths_tracked.py`).
- Q4. Human-first and AI-optional: everything must work for a person alone;
  AI reads the same registry, nothing AI-only.
- Q5. Placement (R-a, R-b), website (R-c), DQ-0039 (R-d), and whether `x64de`
  is a good short id (clashes, readability).
- Q6. Gaps in build order with sizes, and a short list of rulings with
  recommendations. Under about 12 KB, plain ASCII, cite paths.

## Round 2 answer (Grok, 2026-12-17 PT) and Claude's review

Grok's answer is filed verbatim at
`docs/agents/outside/member.ai.grok.xai/2026-12-17_x64de-round2.md`. Summary:
x64de = three layers -- a front door `.\x64de.ps1 <verb>` (first verbs `land`,
`docs`, `sync`, `build`) that only calls existing scripts, a registry of
processes and scripts (status, purpose, inputs, proof, next step), and a
developer-manual chapter; a pass or pre-push check fails on an unregistered
root script; human-first, AI-optional. Rulings R-a..R-f recommended: project-
wide umbrella (no campus building), /docs/dev/ index page, absorb DQ-0039, keep
`x64de`, process framework not RAD IDE.

Claude's review, measured at development 4b416fe (2026-12-17 PT):

1. Paths: every script and file Grok names exists, with two fixes.
   `New-LanePR.ps1` is `tools/git/New-LanePR.ps1` (not at the root); the
   tracked-path test is `labtalk/portal/tests/test_launcher_paths_tracked.py`
   (not `labtalk/campus/...`). `Assert-GitReady.ps1 -Conch` exists (AIF-195).
2. The registry mostly exists already -- dogfood it, don't start a new CSV.
   Scripts carry `@dottalk.file v1` banners with `status:`, `owns:`,
   `entry:`, `invoked_by:` (for example `Sync-Development.ps1`), and
   `tools/fullstack_docs/source_census.py --emit-sysscript` already writes
   them into the x64 table SYSSCRIPT (`FILE_ID, PATH, ..., STATUS, ENTRY,
   INVOKED_BY`; AIF-181); `tools/selfdoc/audit_contracts.py --scripts` audits coverage.
   Measured: 18 of 57 root `*.ps1` have a banner. So gap 1 = banner the other
   39 (status current / retired / experimental) and add a small PROCESS
   table (ordered steps per process, each step -> a SYSSCRIPT row + proof);
   gap 3 = fail when a root script has no banner, the same shape as the
   launcher-path test.
3. `land` is missing the dev-queue step. House rule (2026-12-17): all work
   goes through `coordination/DEV_QUEUE.csv` (`.\Dev-Queue.ps1 -Next`) and
   every PR carries an `Item: DQ-n` line (`New-LanePR.ps1 -Item`). The land
   process is: pick item -> worktree + conch -> `New-LanePR.ps1 -Item` ->
   `.\PR-Queue.ps1 -Next` -> owner merge -> `.\Sync-Development.ps1`.
4. `docs` must pass the stage driver's required arguments
   (`run_fullstack_docs.py --worktree --base [--stages ...]`); the stage list
   is `STAGES` in that file. A verb that hides them needs defaults the owner
   approves.
5. `build` should follow the owner's rule: build only `--target dottalkpp`
   plus the lane's targets in the existing build dir, and log; `build.ps1`
   builds every test exe (minutes).
6. Front door name: `x64de.ps1` at the root next to `datarun.ps1` fits the
   owner's "scripts I run live at the root" rule.

## Owner rulings on round 2 (2026-12-17 2:50 PM PT, member.derald)

Card "Approve the x64de plan as Grok recommends, with my corrections?" --
owner chose **"Approve plan, start step 1"**. So R-a..R-f stand as Grok
recommended in round 2, with the corrections in Claude's round-2 review:

| Ruling | Decision |
|---|---|
| R-a placement | project-wide umbrella, not a campus building |
| R-b campus | no campus building (an outward link only if wanted later); `building.ai_assisted_development_lab` not reused |
| R-c website | one `/docs/dev/` x64de index page under Developer Resources; no home-page product card; owner review in dev first |
| R-d DQ-0039 | absorbed into the x64de index page (DQ-0068) |
| R-e name | "x64base development environment", short id `x64de` |
| R-f nature | stable process framework: front door + registry + manual chapter; not a RAD IDE |
| registry (Claude correction) | scripts = their `@dottalk.file` banners (-> SYSSCRIPT); processes = `coordination/X64DE_PROCESSES.csv`; no separate script CSV |

Build steps (dev queue): DQ-0066 step 1 (banners on every root script,
process table, gate `tools/x64de/check_x64de.py` in `tools/gates/run_gates.py`),
DQ-0067 step 2 (front door `.\x64de.ps1`), DQ-0068 step 3 (manual chapter +
site page). Step 1 marks 11 root scripts `retired` and 9 `review-needed`; each
banner says why, and the owner decides keep, fix or retire for the 9.

Step 1 merged as PR 401 (2026-12-17 ~2:59 PM PT). Owner "go ... front door"
2026-12-17 3:01 PM PT started step 2: `.\x64de.ps1` at the repo root. It is a
reader over `coordination/X64DE_PROCESSES.csv` and the banners, with no process
logic of its own: no verb lists the processes, `<process>` shows the ordered
steps, `-Step N` one step in full, `-Step N -Run` runs that step's command from
the repo root (refused while the command still has a `<placeholder>`, so
`land 2` and `docs 1` stay copy-and-fill), `scripts [-Status S]` lists every
root script with its banner status, and `check` runs
`tools/x64de/check_x64de.py`. A new step is a new CSV row; the front door needs
no change for it. Tests: `tools/x64de/tests/test_x64de_front_door.py` (need
pwsh). Open: owner-approved defaults for `docs 1` (`--worktree`, `--base`).

Step 2 merged as PR 402 (2026-12-17 ~3:09 PM PT) and ran on Grimwood. Owner
"go" 2026-12-17 3:11 PM PT started step 3 (DQ-0068): the developer-manual
chapter `docs/manuals/developer/dev/dev-52-x64base-development-environment.md`
(anchor ANCHOR-COORDINATION, assembly manifest order 105), then the website
`/docs/dev/` x64de page derived from it, reviewed in dev before any publish.

Step 3 status (2026-12-17 PT): the chapter landed as DEV-52 (PR 404; renumbered
from DEV-47 because full-stack run 3 took DEV-47..51, and DEV-50 is the
Coordination chapter it sits beside). The owner approved the website page
`/docs/dev/x64de` in dev at 3:44 PM PT ("x64de approved"); it is on site
branch `claude/site-x64de` and publishes with the next site release, on the
owner's word. Matrix rows, content manifest and source of record were added
in the follow-up PR. DQ-0066, DQ-0067, DQ-0068 and DQ-0039 are done.
