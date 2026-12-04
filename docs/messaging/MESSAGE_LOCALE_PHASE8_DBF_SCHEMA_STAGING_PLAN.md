# DotTalk++ Message Locale Phase 8 -- DBF Schema Staging Plan

Phase 8 is a guarded planning phase for future inactive candidate DBF staging of the approved message catalog schema:

- `SYSTEM_MESSAGES`
- `SYSTEM_MESSAGE_TEXT`

It consumes Phase 6/7 reports and emits reviewable CSV/Markdown reports under `docs/messaging/reports`.

## Boundary

Phase 8 does **not**:

- create DBF files or tables
- create CDX indexes
- build LMDB environments
- import message rows
- promote active catalogs
- rebuild HELP DATA
- mutate CMDHELPCHK
- run source mining
- edit source files
- execute DotTalk++ runtime

## Main reports

- `message_catalog_phase8_status_summary_v1.csv`
- `message_catalog_phase8_dbf_schema_plan_v1.csv`
- `message_catalog_phase8_index_tag_plan_v1.csv`
- `message_catalog_phase8_candidate_path_plan_v1.csv`
- `message_catalog_phase8_staging_steps_v1.csv`
- `message_catalog_phase8_gate_check_v1.csv`
- `message_catalog_phase8_boundary_ledger_v1.csv`
- `MESSAGE_CATALOG_PHASE8_DBF_SCHEMA_STAGING_PLAN_REPORT.md`

## Next gate

`HOLD_OR_AUTHORIZE_PHASE9_INACTIVE_CANDIDATE_DBF_STAGING_PACKAGE`
