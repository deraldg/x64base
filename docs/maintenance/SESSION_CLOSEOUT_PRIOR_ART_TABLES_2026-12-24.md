---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261224-003
  recorded_at_utc: '2026-12-24T18:15:25Z'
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
    branch: claude/prior-art-tables
    baseline_commit: 57c1863a
  authorization:
    requested_by: maintainer
    scope: Draft x64base tables for the prior-art collection, for owner review.
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_PRIOR_ART_TABLES_2026-12-24.md
    kind: session_closeout
---

# Session Closeout -- prior art kept in x64base tables (no lane)

Date: 2026-12-24.
Owning lifecycle: LabTalk campus.
Proof state: runtime-observed on Linux; nothing run on Windows.

No lane number was claimed: this is registry upkeep.

## Changed (development, by pull request)

| Area | What |
| --- | --- |
| `SYSPA*_IMPORT_v1.csv`, `SYSPA_SEED_v1.dts` | Three tables: 26 outside sources, 14 lesson ideas, 30 links |
| `tools/registries/prior_art.py` | `lint`, `rebuild`, `check`. Reuses the house queue's ledger code |
| `labtalk/registries/tests/test_prior_art.py` | 13 tests, no engine needed |
| `docs/datadict/PRIOR_ART_TABLES_V1.md` | Every field and code, two sample joins, and what the tables do not say |
| Registers | Three rows in `dogfood_tables.csv`, `catalog.prior_art` in `test_schemas.yaml`, `proof.labtalk.prior_art_tables`, one search-map row, this file and its Session Log row |

## Verified

- The engine built the three tables and they read back equal through SQLSEL. A changed CSV made the
  check fail. Transcript: `labtalk/proofs/runs/20261224_prior_art_tables_cloud.txt`.
- The schema audit finds no gap for the three tables.
- Titles, authors and years were confirmed on 2026-12-24 from the source pages or a library record.

## Found, not changed

- `docs/datadict/DOGFOOD_TABLES_V1.md` was not regenerated. It lists the tables on the machine that
  runs it, so a cloud run would drop the layouts of the BBS and bench tables. On Grimwood:
  `prior_art.py rebuild`, then `schema_audit.py --write-catalog`. `test_schemas_v1.json` is measured
  there too, by `measure_test_schemas.py --write`.

## AI-facing docs updated (AIF-006 gate)

Session Log row and one row in `labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md`.

## Published

Not promoted to staging and not published.

## Handoff left (AIF-082 gate, ratified 2026-07-31)

No handoff owed.

## Still open -- for the next session

- Owner review of the sources and the table shape.
- Three ideas have no house proof yet: merge many at once, one id two runs, a report is not an
  assignment.
- No contrary finding has been collected yet.
- Residue: none in the repository. The worktree and the engine build were in a cloud container.
