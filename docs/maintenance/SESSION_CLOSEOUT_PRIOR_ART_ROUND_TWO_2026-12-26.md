---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261226-001
  recorded_at_utc: '2026-12-26T15:00:07Z'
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
    branch: claude/prior-art-round-two
    baseline_commit: 2d2c8972
  authorization:
    requested_by: maintainer
    scope: Keep going with the prior-art collection and record it.
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_PRIOR_ART_ROUND_TWO_2026-12-26.md
    kind: session_closeout
---

# Session Closeout -- prior art, round two (no lane)

Date: 2026-12-26.
Owning lifecycle: LabTalk campus.
Proof state: runtime-observed on Linux. Two facts were read from Grimwood's own logs.

The owner: "this is very interesting keep going with this and record it".

## Changed (development, by pull request)

| Area | What |
| --- | --- |
| `SYSPASRC` | 18 new sources, 44 in all, and Papert and Harel (1991) is now read. First sources for constructionism, literate programming and notebooks, explainable systems and end-user programming |
| `SYSPAIDEA` | 4 new ideas, 18 in all: build it to learn it, explained is not correct, how sure are you, the page that says it and does it |
| `SYSPALINK` | 27 new links, 57 in all, 7 of them the first `contrary` ones |
| `proofs.d` | `proof.queue.same_second_run_ids`, `proof.queue.pr_batch_join`, `proof.queue.findings_reach_an_owner`, each with a transcript; a note on `proof.labtalk.prior_art_tables` |
| `docs/datadict/PRIOR_ART_TABLES_V1.md` | A query for what points the other way, and what `summary` rows can and cannot carry |

## Found

- Facebook assigned issues from a nightly list to developers and almost none were fixed; the same tool
  passed 70% when it reported during code review (`src.distefano2019`). The house findings check is a
  daily list. It makes sure each problem has an owner. It does not show that owners act on it.
- Discovery without help did worse than teaching; discovery with help did better
  (`src.alfieri2011`, 164 studies). Hands-on lessons here need the help built in.
- Explanations made people accept an AI's advice more often, right or wrong (`src.bansal2021`).
- Between 2026-12-23 and 2026-12-26, 18 batches carried 61 pull requests and 120 other merges were
  made one at a time.

## Verified

- Each of the three queue tests passed, and went red when its rule was removed in a scratch copy.
- `prior_art.py` lint, rebuild and check on an engine built from this base, on Linux.

## Not verified

- All 18 new source rows are `summary` or `abstract`: a small model answered Claude's questions about the
  text. Nobody has reviewed them.
- Nothing here was run on Windows. No learner took part.

## Credit

Sources found, questioned and entered by Claude (Anthropic). The findings the check judges are
reported by Codex (OpenAI). The direction is the owner's.

## AI-facing docs updated (AIF-006 gate)

Session Log row.

## Published

Not promoted to staging and not published.

## Handoff left (AIF-082 gate, ratified 2026-07-31)

No handoff owed.

## Still open -- for the next session

- `idea.how_sure_are_you` has no house proof.
- After the merge, `python tools/registries/prior_art.py rebuild` on Grimwood brings its tables up to date.
- `DOGFOOD_TABLES_V1.md` and `test_schemas_v1.json` still need a refresh from Grimwood.
- Residue: none in the repository.
