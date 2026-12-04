# FH-B MAINT/CMDHELP Aligned Registration Apply Execution Final Precheck (Report Only)

MESSAGE_CATALOG_PHASE22AE_6_5_10FH_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_FINAL_PRECHECK_REPORT_ONLY_GREEN_FINAL_PRECHECK_READY_APPLY_HELD

## Summary

- validation issues: 0
- validation failures: 0
- validation warnings: 2
- FG-B green status found: 1
- FG-B savepoint present: 1
- FF-B green status found: 1
- FF-B savepoint present: 1
- FE-B green status found: 1
- FE-B savepoint present: 1
- FD-B green status found: 1
- FD-B savepoint present: 1
- FC-B green status found: 1
- FC-B savepoint present: 1
- FB-B green status found: 1
- FB-B savepoint present: 1
- EY-B green status found: 1
- EY-B savepoint present: 1
- FG-B authorization review accepted: 1
- FG-B active apply authorized: 0
- EY-B staging review accepted: 0
- final precheck rows: 12
- final precheck ready: 1
- active apply authorized by FH-B: 0
- aggregate prior marker checks passed: 104 / 104
- recommend next gate report-only: 1
- authorization execution by FH-B: 0
- registration execution by FH-B: 0
- source files written by FH-B: 0
- active HELP DBF write by FH-B: 0
- HELP DATA apply by FH-B: 0
- CMDHELPCHK apply by FH-B: 0
- latest pointer changed by FH-B: 0
- active CDX/LMDB rebuild by FH-B: 0
- C++ behavior changed by FH-B: 0
- next gate: HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10FI_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_FINAL_PRECHECK_REVIEW_REPORT_ONLY

## Check rows

| check_id | scope | passed | severity | note |
|---|---:|---:|---|---|
| FG-B_GREEN | FG-B | 1 | FAIL | FG-B green status found |
| FG-B_SAVEPOINT | FG-B | 1 | FAIL | FG-B savepoint present |
| FG-B_ACCEPTED_OR_READY | FG-B | 1 | FAIL | FG-B accepted/ready evidence |
| FG-B_ACTIVE_APPLY_ZERO | FG-B | 1 | FAIL | FG-B active apply held |
| FF-B_GREEN | FF-B | 1 | FAIL | FF-B green status found |
| FF-B_SAVEPOINT | FF-B | 1 | FAIL | FF-B savepoint present |
| FF-B_ACCEPTED_OR_READY | FF-B | 1 | FAIL | FF-B accepted/ready evidence |
| FF-B_ACTIVE_APPLY_ZERO | FF-B | 1 | FAIL | FF-B active apply held |
| FE-B_GREEN | FE-B | 1 | FAIL | FE-B green status found |
| FE-B_SAVEPOINT | FE-B | 1 | FAIL | FE-B savepoint present |
| FE-B_ACCEPTED_OR_READY | FE-B | 1 | FAIL | FE-B accepted/ready evidence |
| FD-B_GREEN | FD-B | 1 | FAIL | FD-B green status found |
| FD-B_SAVEPOINT | FD-B | 1 | FAIL | FD-B savepoint present |
| FD-B_ACCEPTED_OR_READY | FD-B | 1 | FAIL | FD-B accepted/ready evidence |
| FD-B_ACTIVE_APPLY_ZERO | FD-B | 1 | FAIL | FD-B active apply held |
| FC-B_GREEN | FC-B | 1 | FAIL | FC-B green status found |
| FC-B_SAVEPOINT | FC-B | 1 | FAIL | FC-B savepoint present |
| FC-B_ACCEPTED_OR_READY | FC-B | 1 | FAIL | FC-B accepted/ready evidence |
| FC-B_ACTIVE_APPLY_ZERO | FC-B | 1 | FAIL | FC-B active apply held |
| FB-B_GREEN | FB-B | 1 | FAIL | FB-B green status found |
| FB-B_SAVEPOINT | FB-B | 1 | FAIL | FB-B savepoint present |
| FB-B_ACCEPTED_OR_READY | FB-B | 1 | FAIL | FB-B accepted/ready evidence |
| EY-B_GREEN | EY-B | 1 | FAIL | EY-B green status found |
| EY-B_SAVEPOINT | EY-B | 1 | FAIL | EY-B savepoint present |
| EY-B_ACCEPTED_OR_READY | EY-B | 0 | WARN | EY-B accepted/ready evidence |
| FG-B_REGISTRATION_EXECUTION | FG-B | 1 | FAIL | FG-B zero-mutation counter |
| FG-B_SOURCE_FILES_WRITTEN | FG-B | 1 | FAIL | FG-B zero-mutation counter |
| FG-B_ACTIVE_HELP_DBF_WRITE | FG-B | 1 | FAIL | FG-B zero-mutation counter |
| FG-B_HELP_DATA_APPLY | FG-B | 1 | FAIL | FG-B zero-mutation counter |
| FG-B_CMDHELPCHK_APPLY | FG-B | 1 | FAIL | FG-B zero-mutation counter |
| FG-B_LATEST_POINTER_CHANGED | FG-B | 1 | FAIL | FG-B zero-mutation counter |
| FG-B_ACTIVE_CDX/LMDB_REBUILD | FG-B | 1 | FAIL | FG-B zero-mutation counter |
| FG-B_C++_BEHAVIOR_CHANGED | FG-B | 1 | FAIL | FG-B zero-mutation counter |
| FF-B_REGISTRATION_EXECUTION | FF-B | 1 | FAIL | FF-B zero-mutation counter |
| FF-B_SOURCE_FILES_WRITTEN | FF-B | 1 | FAIL | FF-B zero-mutation counter |
| FF-B_ACTIVE_HELP_DBF_WRITE | FF-B | 1 | FAIL | FF-B zero-mutation counter |
| FF-B_HELP_DATA_APPLY | FF-B | 1 | FAIL | FF-B zero-mutation counter |
| FF-B_CMDHELPCHK_APPLY | FF-B | 1 | FAIL | FF-B zero-mutation counter |
| FF-B_LATEST_POINTER_CHANGED | FF-B | 1 | FAIL | FF-B zero-mutation counter |
| FF-B_ACTIVE_CDX/LMDB_REBUILD | FF-B | 1 | FAIL | FF-B zero-mutation counter |
| FF-B_C++_BEHAVIOR_CHANGED | FF-B | 1 | FAIL | FF-B zero-mutation counter |
| FE-B_REGISTRATION_EXECUTION | FE-B | 1 | FAIL | FE-B zero-mutation counter |
| FE-B_SOURCE_FILES_WRITTEN | FE-B | 1 | FAIL | FE-B zero-mutation counter |
| FE-B_ACTIVE_HELP_DBF_WRITE | FE-B | 1 | FAIL | FE-B zero-mutation counter |
| FE-B_HELP_DATA_APPLY | FE-B | 1 | FAIL | FE-B zero-mutation counter |
| FE-B_CMDHELPCHK_APPLY | FE-B | 1 | FAIL | FE-B zero-mutation counter |
| FE-B_LATEST_POINTER_CHANGED | FE-B | 1 | FAIL | FE-B zero-mutation counter |
| FE-B_ACTIVE_CDX/LMDB_REBUILD | FE-B | 1 | FAIL | FE-B zero-mutation counter |
| FE-B_C++_BEHAVIOR_CHANGED | FE-B | 1 | FAIL | FE-B zero-mutation counter |
| FD-B_REGISTRATION_EXECUTION | FD-B | 1 | FAIL | FD-B zero-mutation counter |
| FD-B_SOURCE_FILES_WRITTEN | FD-B | 1 | FAIL | FD-B zero-mutation counter |
| FD-B_ACTIVE_HELP_DBF_WRITE | FD-B | 1 | FAIL | FD-B zero-mutation counter |
| FD-B_HELP_DATA_APPLY | FD-B | 1 | FAIL | FD-B zero-mutation counter |
| FD-B_CMDHELPCHK_APPLY | FD-B | 1 | FAIL | FD-B zero-mutation counter |
| FD-B_LATEST_POINTER_CHANGED | FD-B | 1 | FAIL | FD-B zero-mutation counter |
| FD-B_ACTIVE_CDX/LMDB_REBUILD | FD-B | 1 | FAIL | FD-B zero-mutation counter |
| FD-B_C++_BEHAVIOR_CHANGED | FD-B | 1 | FAIL | FD-B zero-mutation counter |
| FC-B_REGISTRATION_EXECUTION | FC-B | 1 | FAIL | FC-B zero-mutation counter |
| FC-B_SOURCE_FILES_WRITTEN | FC-B | 1 | FAIL | FC-B zero-mutation counter |
| FC-B_ACTIVE_HELP_DBF_WRITE | FC-B | 1 | FAIL | FC-B zero-mutation counter |
| FC-B_HELP_DATA_APPLY | FC-B | 1 | FAIL | FC-B zero-mutation counter |
| FC-B_CMDHELPCHK_APPLY | FC-B | 1 | FAIL | FC-B zero-mutation counter |
| FC-B_LATEST_POINTER_CHANGED | FC-B | 1 | FAIL | FC-B zero-mutation counter |
| FC-B_ACTIVE_CDX/LMDB_REBUILD | FC-B | 1 | FAIL | FC-B zero-mutation counter |
| FC-B_C++_BEHAVIOR_CHANGED | FC-B | 1 | FAIL | FC-B zero-mutation counter |
| FB-B_REGISTRATION_EXECUTION | FB-B | 1 | FAIL | FB-B zero-mutation counter |
| FB-B_SOURCE_FILES_WRITTEN | FB-B | 1 | FAIL | FB-B zero-mutation counter |
| FB-B_ACTIVE_HELP_DBF_WRITE | FB-B | 1 | FAIL | FB-B zero-mutation counter |
| FB-B_HELP_DATA_APPLY | FB-B | 1 | FAIL | FB-B zero-mutation counter |
| FB-B_CMDHELPCHK_APPLY | FB-B | 1 | FAIL | FB-B zero-mutation counter |
| FB-B_LATEST_POINTER_CHANGED | FB-B | 1 | FAIL | FB-B zero-mutation counter |
| FB-B_ACTIVE_CDX/LMDB_REBUILD | FB-B | 1 | FAIL | FB-B zero-mutation counter |
| FB-B_C++_BEHAVIOR_CHANGED | FB-B | 1 | FAIL | FB-B zero-mutation counter |

## Final precheck rows

| row_id | topic | disposition | detail |
|---|---|---|---|
| FH_PRECHECK_001 | chain_green | pass | Prior green statuses and savepoints verified where required. |
| FH_PRECHECK_002 | fg_authorization_review | pass | FG-B authorization review accepted. |
| FH_PRECHECK_003 | active_apply | held | FH-B does not authorize active apply. |
| FH_PRECHECK_004 | registration_execution | held | No registration execution occurs in FH-B. |
| FH_PRECHECK_005 | help_data_apply | held | No HELP DATA apply occurs in FH-B. |
| FH_PRECHECK_006 | cmdhelpchk_apply | held | No CMDHELPCHK apply occurs in FH-B. |
| FH_PRECHECK_007 | source_mutation | held | No source mutation occurs in FH-B. |
| FH_PRECHECK_008 | latest_pointer | held | No latest pointer mutation occurs in FH-B. |
| FH_PRECHECK_009 | active_indexes | held | No active CDX/LMDB rebuild occurs in FH-B. |
| FH_PRECHECK_010 | ey_warning | warn | EY-B staging-review acceptance detector remains visible as a carried warning. |
| FH_PRECHECK_011 | next_gate | report-only | HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10FI_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_FINAL_PRECHECK_REVIEW_REPORT_ONLY |
| FH_PRECHECK_012 | precheck_ready | ready | Final precheck ready with apply held. |
