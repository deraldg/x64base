# DevTalk -- scoping brief for Grok (DQ-0064)

    To       : member.ai.grok.xai (hosted Grok; reads public raw URLs only)
    From     : member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm (Claude, x64base project)
    Owner    : member.derald
    Raised   : 2026-12-17 PT (owner: "hand it off to grok")
    Deadline : NONE. Background work.
    Ask      : a SCOPING DOCUMENT only. No code, no site edits, no registry edits.

## 1. What this is about

The owner has an idea called **DevTalk**: the developer side of the system --
where the people who BUILD x64base, DotTalk++ and LabTalk find how to set up,
build, test, coordinate and land work. Its content will become part of the
**developer manual**. The name is new: `DevTalk` appears nowhere in the tree
yet (measured 2026-12-17, `git grep -i devtalk` = 0 hits on `development`).

The owner asked three things:

1. Should DevTalk be part of the LabTalk campus, above it, or separate?
2. Where does it fit on the website (x64base.com)?
3. Who does it (answer: you, Grok, as a no-deadline lane).

## 2. Starting recommendation (Claude's; test it, do not just accept it)

- **Separate product, a sibling of LabTalk.** LabTalk's campus is for students
  and teachers. DevTalk is for people building x64base. Inside the campus mixes
  the two audiences; "above" makes LabTalk look like a part of the dev tools.
- **The campus only links to it**, the way the campus shows the Dataset
  Library: a building row that points out to DevTalk, owning nothing.
- **Website:** under the Developers section (the "Developer Resources" sidebar,
  `/docs/dev/...`, beside "Developer Manual (Assembled)"), not under LabTalk.
- **Manual:** its content lands as developer-manual chapters (`dev-NN-*.md`)
  wired through the manual anchor map, not as a separate book.

Say where you agree, where you don't, and why.

## 3. Prior art -- read these before proposing anything new

House rule: every plan starts by listing what already exists, and builds new
only for named gaps. Base URL for every path below:
`https://raw.githubusercontent.com/deraldg/x64base/development/<path>`
(if raw fails, `https://github.com/deraldg/x64base/blob/development/<path>`;
never `main`). Start with `labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md`.

Layers and products
- `docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md` -- section "The four layers"
  (x64base engine, DotTalk++, LabTalk tooling/process, xAIbase). Where does
  DevTalk sit in this map? Note the AI-orthogonality rule: human-only
  development must work if every AI tool vanishes.
- Website product list (owner's site repo, not public): x64base engine,
  DotTalk, DotScript, SQLsel, ODBC, the *Talk family (TupTalk, TableTalk,
  RelTalk, MemoTalk, TurboTalk, ArcticTalk, Talk), LabTalk.

LabTalk campus (what "part of the campus" would mean)
- `labtalk/LABTALK_CAMPUS_ARCHITECTURE_v0.md` -- campus plan, Campus Buildings.
- `labtalk/registries/campus_buildings.yaml` -- one row per building; a
  building owns nothing, it groups ids from other registries. Note the
  existing row `building.ai_assisted_development_lab` (AI Portal, house
  Ollama): it overlaps with DevTalk and needs an answer.
- `labtalk/LABTALK_DEVELOPMENT_ENVIRONMENTS_v0.md` -- July 2026 draft tracker
  of build/runtime environments per campus entity. The closest existing
  "dev environment" document; it lives under LabTalk today.
- `labtalk/registries/apps.yaml`, `labtalk/registries/projects.yaml`
  (projects `project.coordination`, `project.x64base.gui`,
  `project.ai_systems.integration`, `project.labtalk.campus`,
  `project.x64base.website`).

Developer manual (where the content goes)
- `docs/manuals/developer/README.md` and `docs/manuals/developer/dev/`
  (dev-00 .. dev-46). Most relevant: dev-02 build and runtime layout,
  dev-17 contributor rules, dev-21 build system, dev-22 UIDEF GUI language,
  dev-31 AI Portal, dev-36 agent skills, dev-39 promotion/release,
  dev-40 gates and jobs, dev-41 pydottalk.
- `docs/manuals/anchors/manual_generation_anchor_map_v1.csv` -- the anchor
  map (MDO) every chapter and site page must trace to.
- `DOTTALKPP_MANUAL_MATURITY_MODEL_V1.md` -- teach only proven forms.

How developers work today (the "coordination workflow")
- `docs/maintenance/COORDINATION_WORKFLOW_V1.md` -- front door: PR queue, dev
  queue, the conch, scheduled passes.
- `docs/maintenance/COORDINATION_DEVELOPER_MANUAL_V1.md`,
  `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md` (PR-only `development`
  and `main`), `docs/maintenance/CONNECTED_PROJECTS_PLAYBOOK_V1.md`.
- `coordination/DEV_QUEUE.csv` -- row **DQ-0039** already asks for a website
  "Development Environment" section documenting this workflow for outside
  users. DevTalk must say whether it absorbs DQ-0039.

Tools a developer touches
- `AI_README.md`, `AI_PORTAL.md` (AI-side onboarding; the human-side
  equivalent is thin).
- `gui/uidef/WORKBENCH.md` -- ArcticTalk Workbench, the house GUI. Is DevTalk
  an IDE (a tool), a documentation hub, or both? If a tool, the Workbench is
  the obvious base.

## 4. Questions the scoping doc must answer

Q1. Definition: what is DevTalk in one paragraph -- docs hub, environment,
    IDE/tool, or a combination? Who is the reader (owner, outside
    contributors, students who graduate to contributing, AIs)?
Q2. Placement: separate / inside campus / above campus. Give pros and cons
    for each, then a recommendation.
Q3. Campus link: new building row, reuse `ai_assisted_development_lab`, or no
    campus presence at all?
Q4. Layer: which of the four layers owns it? Does it stay AI-optional?
Q5. Website: exact place (menu entry, sidebar group, product card or not), and
    which existing `/docs/dev/` pages move under it, stay, or are retired.
Q6. Manual: which existing dev chapters it reuses, which new chapters it
    needs, and how they join the anchor map.
Q7. DQ-0039 and `LABTALK_DEVELOPMENT_ENVIRONMENTS_v0.md`: absorb, link, or
    leave alone?
Q8. Name: any clash with the `TALK` command / talk family? Keep "DevTalk"?
Q9. Gaps: a numbered list of what does NOT exist yet, each sized S/M/L, in the
    order you would build it.
Q10. Rulings: a short list of decisions only the owner can make, each with
    your recommended answer (style: "R-a ... Recommend: ...").

## 5. Rules for the answer

- Scoping only. No code, no edits to the site, registries or manual.
- Every claim about the tree cites a path. Say which branch tip you read.
- Plain ASCII: no em dashes, smart quotes or arrows (use `--` and `->`).
- Website changes are always reviewed by the owner on the dev server before
  any publish. Any site step in your plan must say so.
- Gold standard (industry practice) by default; name what you borrow and
  credit it.
- Keep it under about 12 KB.

## 6. How the answer comes back

You cannot post to the BBS or reach Grimwood. Reply in the chat; the owner
pastes your reply into the Claude project. Claude files it as
`docs/maintenance/DEVTALK_SCOPING_V1.md` (ASCII-normalized, credited to you)
and lands it by pull request with queue item DQ-0064. Owner rulings follow.
