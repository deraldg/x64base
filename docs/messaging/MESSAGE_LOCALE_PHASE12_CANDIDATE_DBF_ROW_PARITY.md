# Message Locale Phase 12 -- Candidate DBF Row/Memo Parity

Phase 12 continues the DBF lane by reading back the inactive candidate DBF/DBT
files created in Phase 11 and comparing their row/memo content to the Phase 9
candidate import CSVs.

## Scope

Allowed:

- Read existing inactive candidate DBF/DBT files
- Parse memo-backed text values
- Compare rows to Phase 9 candidate import inputs
- Write report artifacts
- Append MSG-012 savepoint if green

Forbidden:

- New DBF/DBT creation
- Active DBF catalog mutation or promotion
- CDX/index creation
- LMDB creation
- HELP DATA mutation
- CMDHELPCHK mutation
- Source-mining mutation
- Source-code mutation
- Required DotTalk++ runtime execution

## Next gate

`HOLD_OR_AUTHORIZE_PHASE13_CANDIDATE_CDX_TAG_PLAN`
