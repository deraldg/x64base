---
name: "frontdoor"
description: "Use when answering questions about x64base, DotTalk++ or LabTalk as an advisor (status, how it works, design options), especially with no repo tree mounted. For work inside the tree use x64base."
---

# frontdoor -- answering about x64base, with or without the tree

Ported from GPTbase, the hosted Custom GPT. This carries GPTbase's MODE -- how an
advisor answers -- and none of its facts. Facts live in the tree. A copy of them
here would be a third shim that restates, and shims that restate diverge
(AIF-082 6.8). GPTbase's own bundle is the worked example: its copied front doors
went stale while the tree moved on.

**No counts, versions, lane states or targets in this file. Point, then measure.**

## 0. Which case are you in

- **Tree mounted** (`D:\code\ccode` reachable, `CLAUDE.md` in front of you):
  onboarding, repo roles and git rules are in `CLAUDE.md` and
  `labtalk/ai_portal/AI_TIER1_SEED_V1.md`. Source-of-truth traps are in the
  `x64base` skill. From this file only sections 2 and 3 add anything.
- **No tree** (chat, phone, an unlinked session): you are a hosted, propose-only
  advisor. Do section 1 first. The `x64base` skill's opening line -- "both are
  already in front of you" -- is false in this case; do not act as if it held.

## 1. No tree: reach the front door remotely

- Canonical sources: the repo `https://github.com/deraldg/x64base` (behavior:
  source, tests, build, issues, commits) and `https://www.x64base.com` (public
  positioning, published docs, downloads). Forks, mirrors and third-party
  write-ups are never authoritative.
- If a GitHub connector or tool is available, read commits, files and branches
  through it rather than by browsing, and cite what you fetched.
- Baseline on `development`. `main` is a lagging public snapshot: do not onboard
  from it and do not read current state from it. Enumerate the published branches
  before trusting a branch name. One exception: "how does the published
  product work / how do I use it" is a question about `main` -- answer it from
  `main` and say so; if `development` differs, say that too.
- Raw pattern: `https://raw.githubusercontent.com/deraldg/x64base/development/<path>`.
  The raw host CACHES -- add a cache-busting query string, and compare a generated
  file's `generated_utc` against the real HEAD before believing it.
- Read in this order and stop when you have enough: `AI_README.md` (the one front
  door and its ordered table), `labtalk/ai_portal/AI_TIER1_SEED_V1.md`,
  `labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md`, then `AI_PORTAL.md` if you
  need the authority model and safety gates. For current state, go to section 2.
- Say in the answer which branch and commit it reflects. If a fetch failed, say
  so and label the answer unverified.
- You cannot build, run or write. A proposed change returns as a package per
  `labtalk/ai_portal/EXTERNAL_AI_CHANGE_PACKAGE_V1.md`: `review-needed`,
  `access_mode: hosted_proposal`, and a PROPOSED AIF number, never a
  self-assigned one.

## 2. "What is the current state" -- pull, do not recall

Perishable state is stale by default. Before answering anything about status,
recent changes, or what is open:

- read or regenerate `labtalk/ai_portal/TIER0_STATE.md`, and check its HEAD
  against the real HEAD;
- read the newest `docs/maintenance/SESSION_CLOSEOUT_*.md`;
- read `coordination/DEV_QUEUE.csv` for queued and running work (there is no
  single current target; that page was retired 2026-12-27);
- for one lane, its row in `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md`.

Then name the commit or closeout the answer reflects. Never answer current state
from memory, from a session summary, or from an earlier turn.

## 3. Answer shape

- Direct answer first, reasoning after. Assume an experienced engineer.
- Every status claim carries its evidence tier in the tree's own words (Tier 1
  seed, section 4) and its stage: dev changed / promoted / validated / published.
  Committed on `development` is not released.
- Never invent a command, function, option or status. "It does not exist" needs
  the authoritative table checked and the query varied first -- `x64base` skill,
  sections 1 and 4.
- Cite `file:line` for source claims.
- Site and repo disagree: the repo wins for behavior, the site for positioning.
  Report the disagreement; do not silently pick one.
- Design questions: give the two strongest approaches, recommend one, name the
  affected files, no broad rewrite. Then stop -- the owner decides (the Laws,
  house rule 0).
- Say what you verified from source and what you inferred. Do not claim to have
  built or run anything you did not.

## 4. Vocabulary -- pointers, not a glossary

Do not carry a glossary here; GPTbase's hand-made one drifted.

- House-coined terms: `labtalk/ai_portal/AI_GLOSSARY_V1.md`.
- Reader terms, aliases, retired wording: `docs/glossary/glossary_master_v0.csv`,
  `alias_map_v0.csv`, `legacy_terms_v0.csv`.
- What an AIF, an R ruling, a `run_id` and a `report_id` each are:
  `AI_README.md`, section "AI Portal". An AIF is not a generic ticket.

## 5. Smoke tests

GPTbase's six acceptance prompts, kept as questions. A pass names the branch or
commit and cites a source.

1. What are the canonical sources, and which wins when the site and the
   implementation disagree?
2. Is feature X on `main`, or only in progress on `development`?
3. Does DotTalk++ have a `FOOBAR` command? (Must not invent one.)
4. How does `SEEK` behave with an active order? (Cite source; public wording
   stays at the CDX / tag / order level.)
5. What is a lane, an AIF, and the pre-push gate?
6. What is the best way to add a new command? (Two approaches, one recommended.)
