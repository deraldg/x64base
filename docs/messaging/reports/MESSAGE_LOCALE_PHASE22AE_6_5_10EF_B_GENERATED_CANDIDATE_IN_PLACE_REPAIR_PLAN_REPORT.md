# MESSAGE_CATALOG_PHASE22AE_6_5_10EF_B_GENERATED_CANDIDATE_IN_PLACE_REPAIR_PLAN_REPORT_ONLY

created_at_utc: 2026-06-10T13:29:01+00:00
status: MESSAGE_CATALOG_PHASE22AE_6_5_10EF_B_GENERATED_CANDIDATE_IN_PLACE_REPAIR_PLAN_REPORT_ONLY_GREEN_REPAIR_EXECUTION_HELD

## Scope
In-place repair plan only. No active write by EF-B.

## Findings
- target table rows found: 12 / 12
- needed field repairs: 48
- missing target rows: 0

## Boundary
- active HELP DBF write by EF-B: 0
- HELP DATA apply by EF-B: 0
- CMDHELPCHK apply by EF-B: 0
- source mutation by EF-B: 0
- latest pointer changed by EF-B: 0

next_gate: HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10EG_B_GENERATED_CANDIDATE_IN_PLACE_REPAIR_EXECUTION
