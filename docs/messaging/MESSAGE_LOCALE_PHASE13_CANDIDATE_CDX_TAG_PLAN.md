# Message Locale Phase 13 -- Candidate CDX Tag Plan

Phase 13 plans candidate-only CDX/index tag execution for the inactive messaging
catalog DBF files.

## Scope

Allowed:

- Read Phase 8 tag plan
- Read Phase 11/12 candidate DBF/parity reports
- Produce Phase 14 candidate CDX execution plan
- Append MSG-013 savepoint if green

Forbidden:

- CDX/index creation
- LMDB creation
- New DBF/DBT writes
- Active DBF catalog mutation or promotion
- HELP DATA mutation
- CMDHELPCHK mutation
- Source-mining mutation
- Source-code mutation
- Required DotTalk++ runtime execution

## Next gate

`HOLD_OR_AUTHORIZE_PHASE14_INACTIVE_CANDIDATE_CDX_TAG_EXECUTION`
