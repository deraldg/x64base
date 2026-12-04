# ED-B Post-Apply Readback Review

created_at_utc: 2026-06-10T13:07:11+00:00
status: MESSAGE_CATALOG_PHASE22AE_6_5_10ED_B_POST_APPLY_READBACK_REVIEW_REPAIR_REQUIRED_APPLY_HELD
repo_root: D:\code\ccode

## EC-B evidence
- EC-B blocked status found: 1
- EC-B green status found: 0
- EC-B savepoint present: 1
- EC-B proposed rows confirmed: 9 / 12

## Review classification
- missing row review rows: 3
- missing row closure blockers: 3
- CMDHELPCHK classification: CMDHELPCHK_HASH_STABLE_NORMALIZED
- CMDHELPCHK active-relevant delta rows: 0
- CMDHELPCHK generated-artifact delta rows: 6

## Boundary
- ED-B mutation: 0 for HELP, CMDHELPCHK, source, latest pointer, CDX/LMDB.

next_gate: HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10EE_B_HELP_LINE_REPAIR_PLAN_REPORT_ONLY

## Missing row classifications
- HELP_TOPIC row 1: PARTIAL_ACTIVE_ROW_PRESENT_FIELD_MISMATCH_REVIEW_REQUIRED best_active_row=482 mismatches=TOPICTYPE;STATUS;IMPLEMENT;SUPPORTED
- HELP_TOPIC row 2: PARTIAL_ACTIVE_ROW_PRESENT_FIELD_MISMATCH_REVIEW_REQUIRED best_active_row=483 mismatches=TOPICTYPE;STATUS;IMPLEMENT;SUPPORTED
- HELP_TOPIC row 3: PARTIAL_ACTIVE_ROW_PRESENT_FIELD_MISMATCH_REVIEW_REQUIRED best_active_row=484 mismatches=TOPICTYPE;STATUS;IMPLEMENT;SUPPORTED
