# DZ-B Active HELP Apply Plan - Report Only

created_at_utc: 2026-06-10T12:21:17+00:00
status: MESSAGE_CATALOG_PHASE22AE_6_5_10DZ_B_ACTIVE_HELP_APPLY_PLAN_REPORT_ONLY_GREEN_APPLY_NOT_EXECUTED
repo_root: D:\code\ccode

## Preconditions

- DY-B status green: 1
- DY-B blocking status seen: 0
- DY-B savepoint present: 1

## Planned HELP DATA delta

- HELP tables planned: 4
- DU-B delta files found: 4
- proposed rows total: 12
- expected rows total: 12
- delta row-count failures: 0

## Apply boundary

- active DBF/CDX/LMDB write authorized now: 0
- active DBF/CDX/LMDB write executed now: 0
- HELP DATA apply authorized now: 0
- HELP DATA apply executed: 0
- CMDHELPCHK apply authorized now: 0
- CMDHELPCHK apply executed: 0
- source mutation executed now: 0
- latest pointer changed by DZ-B: 0

## Reports

- `MESSAGE_LOCALE_PHASE22AE_6_5_10DZ_B_ACTIVE_HELP_APPLY_PLAN_REPORT_ONLY_DELTA_INVENTORY.csv`
- `MESSAGE_LOCALE_PHASE22AE_6_5_10DZ_B_ACTIVE_HELP_APPLY_PLAN_REPORT_ONLY_PROPOSED_ROWS_COPY.csv`
- `MESSAGE_LOCALE_PHASE22AE_6_5_10DZ_B_ACTIVE_HELP_APPLY_PLAN_REPORT_ONLY_ACTIVE_HELP_APPLY_PLAN.csv`
- `MESSAGE_LOCALE_PHASE22AE_6_5_10DZ_B_ACTIVE_HELP_APPLY_PLAN_REPORT_ONLY_BACKUP_PLAN.csv`
- `MESSAGE_LOCALE_PHASE22AE_6_5_10DZ_B_ACTIVE_HELP_APPLY_PLAN_REPORT_ONLY_READBACK_CONTRACT.csv`
- `MESSAGE_LOCALE_PHASE22AE_6_5_10DZ_B_ACTIVE_HELP_APPLY_PLAN_REPORT_ONLY_BOUNDARY_REPORT.csv`
- `MESSAGE_LOCALE_PHASE22AE_6_5_10DZ_B_ACTIVE_HELP_APPLY_PLAN_REPORT_ONLY_SUMMARY.json`

next_gate: HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10EA_B_GUARDED_ACTIVE_HELP_APPLY_STAGING
