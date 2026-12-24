---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261224-001
  recorded_at_utc: '2026-12-24T17:15:29Z'
  agent:
    provider: Anthropic
    product: Claude Code
    model: claude-opus-5-6
    access_mode: local_write
  session:
    id: not_exposed
    chat_reference: product-task:not_exposed
  project:
    id: project.labtalk.campus
    root: D:/code/ccode/labtalk
  git:
    branch: claude/labtalk-lesson-proof-links
    baseline_commit: 1ea3150
  authorization:
    requested_by: maintainer
    scope: Refresh the stale lesson, link lessons to proofs through one field, register queue proofs and draft queue lessons.
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_LESSON_PROOF_LINKS_2026-12-24.md
    kind: session_closeout
---

# Session Closeout -- lessons linked to proofs, queue lessons (no lane)

Date: 2026-12-24.
Owning lifecycle: LabTalk campus.
Truth state: runtime-observed on Linux for the queue proofs.
Proof state: transcripts in `labtalk/proofs/runs/20261224_queue_*.txt`.

No lane number was claimed: this is registry and lesson upkeep.

## Changed (development, by pull request)

| Area | What |
| --- | --- |
| Lesson "A Documented Option Is Not an Honoured Option" | Asked for an experiment that ran on 2026-07-27. It now reports the result and the fix, cites three proofs, and moves from `source_defined` to `runtime_observed` |
| Lesson registry | `proofs` holds proof ids, `related` holds files. `proof_links` and `evidence` are retired on lessons. Four lessons gained the proofs that already supported them |
| Test | `labtalk/registries/tests/test_lesson_links.py` checks both fields |
| Proofs | Four new `proof.queue.*` rows |
| Lessons, all `draft` | "What Goes Next?", "Whose Turn Is It?", "Did It Arrive?" (student), "The Log Only Knows What It Saw" (career) |
| Other | Three `concept.coordination.*` rows, complete lists in both shelf READMEs, one search-map row, this file and its Session Log row |

## Verified

- Linux cloud container, Python 3.13: queue tests 56 of 56, outbox tests 12 of 12, and every
  Python block of the three student lessons run in order.
- Conch smoke 53 of 53, after linking by hand (see "Found").
- Ledger count read from the Grimwood CSVs, read only.
- Gate results are in the pull request body. Nothing was run on Windows.

## Found, not changed

- On Linux, `conch_lease_smoke`, `bbs_exchange_guard_smoke` and `dottalk_bbsd` do not link with
  GNU ld: `libxbase.a` needs `xindex::manager_if_attached` and these targets do not list `xindex`.
  A dev-queue row is asked for in the pull request.
- The PR queue history judged 29 of 570 merges. Recording at every merge is an owner decision.
- `lesson.career.a_gitignored_path_is_invisible_to_your_sweep` uses the proof state `observed`,
  which the vocabulary does not define. Left for the owner.
- These lessons still have no proof: discovery_by_documentation, entities_and_the_bridge,
  a_gitignored_path, properties_of_valid_data, three_things_called_a_set, lmdb_map_growth_80_20,
  northwind_five_engines, schema_change_real_world_field_types, sorted_array_vs_btree,
  long_messages_like_tcp. No link was invented for them.
- `LabTalk_DotTalkpp_Systems_Storyboard_Deck.pptx`, cited by two lessons, is not in Git, so its
  path stays absolute.

## AI-facing docs updated (AIF-006 gate)

Session Log row and one row in `labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md`.

## Published

Not promoted to staging and not published.

## Handoff left (AIF-082 gate, ratified 2026-07-31)

No handoff owed.

## Still open -- for the next session

- A student run of each new lesson on Windows, and owner review.
- Residue: none in the repository. The worktree and builds were in a cloud container.
