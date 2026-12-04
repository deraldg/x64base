# Message Locale Phase 11 -- Inactive Candidate DBF Execution

Phase 11 is authorized to create inactive candidate DBF/DBT files only.

## Scope

Allowed:

- Create candidate-only DBF/DBT files under `docs/messaging/candidates/phase11_inactive_candidate_dbf_execution`
- Import the 12 SYSTEM_MESSAGES rows and 60 SYSTEM_MESSAGE_TEXT rows from Phase 9 candidate CSVs
- Perform Python DBF header/count readback
- Write reports and append a Messaging savepoint

Forbidden:

- Active catalog replacement or promotion
- Active DBF catalog writes
- CDX/index creation
- LMDB creation
- HELP DATA rebuild or mutation
- CMDHELPCHK mutation
- Source-mining mutation
- Source-code mutation
- Runtime execution as a required step

## Next gate

`HOLD_OR_AUTHORIZE_PHASE12_CANDIDATE_CDX_TAG_PLAN_OR_READBACK_RUNTIME_SMOKE`
