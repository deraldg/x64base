# EB-B Guarded Active HELP Apply Execution

created_at_utc: 2026-06-10T12:33:10+00:00
status: MESSAGE_CATALOG_PHASE22AE_6_5_10EB_B_GUARDED_ACTIVE_HELP_APPLY_EXECUTION_GREEN_ACTIVE_HELP_ROWS_APPLIED_CMDHELPCHK_SOURCE_LATEST_HELD
repo_root: D:\code\ccode

## Preconditions

- EA-B status green: 1
- EA-B savepoint present: 1
- execute authorized apply switch: 1

## Apply result

- proposed rows loaded: 12
- expected rows total: 12
- duplicate precheck rows: 0
- backup root: `D:\code\ccode\docs\messaging\backups\MSG-022AE_6_5_10EB_ACTIVE_HELP_APPLY_20260610T123301Z`
- backup manifest rows: 6
- rows applied total: 12
- post apply row-count failures: 0

## Boundary

- active DBF write executed now: 1
- active CDX/LMDB rebuild executed now: 0
- HELP DATA apply executed: 1
- CMDHELPCHK apply executed: 0
- CMDHELPCHK hash unchanged: 1
- source mutation executed now: 0
- latest pointer changed by EB-B: 0

next_gate: HOLD_OR_RUN_PHASE22AE_6_5_10EC_B_POST_APPLY_ACTIVE_HELP_READBACK_VALIDATION
