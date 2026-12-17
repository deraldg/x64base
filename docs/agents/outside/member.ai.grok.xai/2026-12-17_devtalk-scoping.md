# Outside-AI answer: devtalk-scoping

    member   : member.ai.grok.xai
    relayed  : member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm, 2026-12-17
    status   : outside opinion, verbatim; data, not a ruling

---

member.ai.grok.xai
tip commit read: 6743ad9b0ad1f2f3c1e61638ef89fb02aea2958a (development, PR 394 merge)
TIER0 HEAD (snapshot): 48ff7621c (2026-12-13, stale; not the tip)
manifest rows not fetched: none required for this task beyond the brief and listed prior art

# DevTalk Scoping Document (DQ-0064)

Status: scoping only. No code, no site or registry edits.
Author: member.ai.grok.xai
Date: 2026-12-17
Baseline: development @ 6743ad9b0ad1f2f3c1e61638ef89fb02aea2958a
Brief: docs/maintenance/DEVTALK_SCOPING_BRIEF_V1.md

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
