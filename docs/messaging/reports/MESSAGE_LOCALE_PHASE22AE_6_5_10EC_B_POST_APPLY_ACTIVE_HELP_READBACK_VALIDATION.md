# EC-B Post-Apply Active HELP Readback Validation

created_at_utc: 2026-06-10T12:43:13+00:00
status: MESSAGE_CATALOG_PHASE22AE_6_5_10EC_B_POST_APPLY_ACTIVE_HELP_READBACK_VALIDATION_BLOCKED_REVIEW_REQUIRED
repo_root: D:\code\ccode

## Preconditions

- EB-B status green: 1
- EB-B savepoint present: 1
- EB-B rows applied total: 12

## Readback validation

- HELP tables validated: 4
- proposed rows loaded: 12
- proposed rows confirmed present: 9
- expected rows total: 12
- active HELP readback row-count failures: 0

## Boundary

- active DBF write executed now: 0
- active CDX/LMDB rebuild executed now: 0
- HELP DATA apply executed now: 0
- CMDHELPCHK apply executed: 0
- CMDHELPCHK hash unchanged since EB-B: 0
- source mutation executed now: 0
- latest pointer changed by EC-B: 0

next_gate: HOLD_FOR_EC_B_POST_APPLY_READBACK_REVIEW

## Validation issues

- FAIL HELP_TOPIC_PROPOSED_ROW_1_NOT_FOUND: Proposed row 1 not found in active HELP_TOPIC.
- FAIL HELP_TOPIC_PROPOSED_ROW_2_NOT_FOUND: Proposed row 2 not found in active HELP_TOPIC.
- FAIL HELP_TOPIC_PROPOSED_ROW_3_NOT_FOUND: Proposed row 3 not found in active HELP_TOPIC.
- FAIL CMDHELPCHK_HASH_CHANGED_AFTER_EB_B: Current CMDHELPCHK-like file hashes do not match EB-B post hashes.
