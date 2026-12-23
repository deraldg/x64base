---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261223-001
  recorded_at_utc: '2026-12-23T22:11:36Z'
  agent:
    provider: Anthropic
    product: Claude Code
    model: not_exposed
    access_mode: local_write
  session:
    id: not_exposed
    chat_reference: product-task:not_exposed
  project:
    id: project.x64base.runtime
    root: D:/code/ccode
  git:
    branch: claude/index-credits
    baseline_commit: 78df62a48cefe0d5bc29a96d973964f8824cbf92
  authorization:
    requested_by: maintainer
    scope: Correct the index credits (the c.1992 library and the 1993 C index); then a lane worktree, the full pre-push gate and this closeout.
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_INDEX_CREDITS_2026-12-23.md
    kind: session_closeout
---

# Session Closeout -- index credits correction (no lane)

Date: 2026-12-23.
Owning lifecycle: DotTalk++ SDLC.
SDLC lane: review.
Truth state: source-defined.
Proof state: git-verified.

No lane number was claimed. The files belong to the B+tree and index work, which
other lanes own (AIF-202 `index_object` is the nearest); this is a credits
correction beside them.

## One-line summary

The 1993 C index is now credited to "The C Toolbox" by William Hunt, and the
claim that the B+tree came from an open-source library of about 1992 is removed.

## Changed (development, by pull request 838)

| Area | Files | Note |
| --- | --- | --- |
| Credits | `CREDITS.md` | Credits the book for the 1993 index, with no edition stated |
| Engine header | `include/xindex/bptree.hpp` | Provenance comment only; no code changed |
| Developer manual | `docs/manuals/developer/dev/dev-45-bptree-index-engines.md` | Same history |
| Glossary | `docs/glossary/glossary_master_v0.csv` | One row |
| Closeout | this file and its Session Log row | |

## Evidence

- The 1993 `XBINDEX.C`, line 116, carries the comment
  `/* book code - "The C Toolbox" by William Hunt */` in all three copies found.
- `bptree.hpp` was first committed 2025-08-16 (06ba79e93) with no source named,
  and mostly rewritten from 2026-12-13 (55a1e4889).
- The owner agreed on 2026-12-23 that the 1992 memory could have been of the
  book, and is not sure which edition was used.
- Not claimed: that `bptree.hpp` came from the book.

## Verified (proof performed this session)

- The gate results are in the pull request body, measured in a linked lane
  worktree on Windows.
- Contracts: no entry in `CONTRACT_REGISTRY_V1.md` covers these credits, and
  `bptree.hpp` carries no `@dottalk.contract` block. No contract changed.
- No build or regression was run locally. The header change is comments only.

## Process gaps

- The AI portal was read after the first commit, not before it, so the
  pre-change report was not made first.
- The first push came from a separate clone with no linked worktree, so the full
  gate did not run until the follow-up commit that adds this file.
- The commit that adds this file, and its push, used `--no-verify`, with the
  owner's OK for this one commit (2026-12-23). `repository_role_guard.py` passes in
  this worktree when run directly and refuses it when Git exports `GIT_DIR` to the
  hook. `prepush_gate.py` was run by hand on the same staged files and passed. The
  guard fix is a separate pull request.
- The conch was not held: this project has no BBS member yet, and the pushes come
  from a separate clone that does not write to `D:\code\ccode`.
- No run row was added to `labtalk/registries/runs.d`: it needs a lane and a
  member, and this work has neither.

## AI-facing docs updated (AIF-006 gate)

Session Log row in `docs/ai-friendly/AI_FRIENDLY_DASHBOARD_V1.md`. No lane state
changed.

## Published

Not promoted to staging and not published. The website manual picks up the DEV-45
change at its next publication.

## Handoff left (AIF-082 gate, ratified 2026-07-31)

No handoff owed: nothing new was learned about working in this tree.

## Still open -- for the next session

- Places not searched for the 1992 library: 135 older zip files held only in cloud
  storage, parts of the older folders on D:, and older hard drives. If it turns up,
  the credit changes again.
- The IDX lab description in `cmd_regression.cpp` still says "the owner's 2025
  adaptation". It is a program string, so it was left alone.
