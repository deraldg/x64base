# Message Locale Phase 15 -- Candidate LMDB Plan

Phase 15 plans a future inactive-candidate LMDB build after the Phase 14
candidate CDX proof.

## Scope

Allowed:

- Read Phase 14 candidate CDX reports and artifact inventory
- Produce a future Phase 16 LMDB build/readback plan
- Stage a Phase 16 `.dts` template under the inactive candidate workspace
- Append MSG-015 if green

Forbidden:

- LMDB environment creation
- New DBF/DBT writes
- New CDX/index creation
- Active DBF/catalog mutation or promotion
- HELP DATA mutation
- CMDHELPCHK mutation
- Source-mining mutation
- Source-code mutation
- Active catalog promotion

## Next gate

`HOLD_OR_AUTHORIZE_PHASE16_INACTIVE_CANDIDATE_LMDB_BUILD`
