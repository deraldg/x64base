# DotTalk++ Message Locale Phase 9 -- Inactive Candidate Staging

Phase 9 stages inactive candidate artifacts for the approved future message catalog tables:

- `SYSTEM_MESSAGES`
- `SYSTEM_MESSAGE_TEXT`

It consumes Phase 6 CSV exports and Phase 8 schema/tag plans, then creates candidate import inputs, a candidate manifest, schema/tag-plan copies, a future `.dts` schema template, and report/boundary artifacts.

## Boundary

Phase 9 does **not** create DBF files, CDX files, LMDB environments, active catalog rows, HELP DATA, CMDHELPCHK rows, or source-mining output. It does not run DotTalk++ runtime commands.

## Required gate

The wrapper requires `-AllowCandidateStaging` to make the operator boundary explicit.

## Next gate

`HOLD_OR_AUTHORIZE_PHASE10_CANDIDATE_DBF_EXECUTION_PLAN`
