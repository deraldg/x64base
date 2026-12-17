# DevTalk scoping (DQ-0064) -- Grok's answer + Claude's review

    Status   : SCOPING ANSWER, owner rulings R-a..R-f PENDING. No code.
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
