MESSAGE_CATALOG_PHASE22AE_6_5_10FS_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_PLAN_REPORT_ONLY_GREEN_AUTHORIZATION_PLAN_READY_APPLY_HELD
  validation issues: 0
  validation failures: 0
  validation warnings: 2
  FR-B green status found: 1
  FR-B savepoint present: 1
  FR-B controlled apply execution staging review accepted: 1
  FR-B active apply authorized: 0
  FQ-B controlled apply execution staging ready: 1
  FQ-B active apply authorized: 0
  FP-B controlled apply execution plan review accepted: 1
  FP-B active apply authorized: 0
  FO-B controlled apply execution plan ready: 1
  FN-B controlled apply staging review accepted: 1
  FM-B controlled apply staging ready: 1
  FL-B controlled apply plan ready: 1
  FK-B final authorization review accepted: 1
  FK-B active apply authorized: 0
  FR-B review rows: 15
  FR-B review rows reviewed: 15
  FQ-B controlled apply execution staging rows: 13
  FQ-B staging rows observed: 13
  staged artifact marker checks passed: 13 / 13
  aggregate prior marker checks passed: 104 / 104
  controlled apply execution authorization plan rows: 14
  controlled apply execution authorization plan accept/hold/warn rows: 13 / 0 / 1
  controlled apply execution authorization plan ready: 1
  active apply authorized by FS-B: 0
  recommend next gate report-only: 1
  authorization execution by FS-B: 0
  registration execution by FS-B: 0
  source files written by FS-B: 0
  active HELP DBF write by FS-B: 0
  HELP DATA apply by FS-B: 0
  CMDHELPCHK apply by FS-B: 0
  latest pointer changed by FS-B: 0
  active CDX/LMDB rebuild by FS-B: 0
  C++ behavior changed by FS-B: 0
  report: D:\code\ccode\docs\messaging\reports\MESSAGE_LOCALE_PHASE22AE_6_5_10FS_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_PLAN_REPORT_ONLY.md
  apply report copy: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10fs_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_authorization_plan_report_only_v1\MESSAGE_LOCALE_PHASE22AE_6_5_10FS_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_PLAN_REPORT_ONLY.md
  manifest: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10fs_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_authorization_plan_report_only_v1\manifests\MESSAGE_LOCALE_PHASE22AE_6_5_10FS_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_PLAN_REPORT_ONLY.json
  authorization plan csv: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10fs_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_authorization_plan_report_only_v1\manifests\MESSAGE_LOCALE_PHASE22AE_6_5_10FS_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_PLAN_ROWS.csv
  next gate: HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10FT_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_REVIEW_REPORT_ONLY
  reports: D:\code\ccode\docs\messaging\reports

## Authorization plan rows

| row_id | authorization_item | execution_authorized | mutation_scope | disposition | marker | note |
|---|---|---:|---|---|---|---|
| FS-B-001 | Confirm FR-B staging review gate | 0 | none | ACCEPT | FR_B_STAGING_REVIEW_ACCEPTED | FR-B controlled apply execution staging review is green and accepted; apply remains held. |
| FS-B-002 | Confirm prior controlled apply staging | 0 | none | ACCEPT | FQ_B_STAGING_READY | FQ-B staging artifacts are ready and reviewed by FR-B. |
| FS-B-003 | Confirm execution plan review | 0 | none | ACCEPT | FP_B_PLAN_REVIEW_ACCEPTED | FP-B accepted the controlled apply execution plan while active apply stayed unauthorized. |
| FS-B-004 | Confirm final authorization review inheritance | 0 | none | ACCEPT | FK_B_FINAL_AUTHORIZATION_REVIEW_ACCEPTED | Final authorization review evidence is present as upstream guardrail context. |
| FS-B-005 | Confirm active apply remains held | 0 | none | ACCEPT | ACTIVE_APPLY_HELD | All observed upstream active-apply authorization metrics remain zero. |
| FS-B-006 | Confirm mutation counters remain zero | 0 | none | ACCEPT | MUTATION_COUNTERS_ZERO | No source, HELP DATA, CMDHELPCHK, latest-pointer, CDX/LMDB, or C++ behavior mutation is authorized by this package. |
| FS-B-007 | Count FR-B reviewed staging rows | 0 | none | ACCEPT | FR_B_REVIEW_ROWS_OBSERVED | FR-B review rows available for authorization planning: 15. |
| FS-B-008 | Count FQ-B staged execution rows | 0 | none | ACCEPT | FQ_B_STAGING_ROWS_OBSERVED | FQ-B staging rows available for authorization planning: 13. |
| FS-B-009 | Carry aggregate marker evidence | 0 | none | ACCEPT | AGGREGATE_MARKER_CHECKS_OBSERVED | aggregate prior marker checks observed 104 / 104. |
| FS-B-010 | Define controlled authorization review handoff | 0 | none | ACCEPT | NEXT_GATE_REPORT_ONLY | Next gate remains report-only and must review this authorization plan before any active apply package is considered. |
| FS-B-011 | Hold execution command materialization | 0 | none | ACCEPT | EXECUTION_MATERIALIZATION_HELD | No runnable apply execution command is emitted here; this is authorization planning only. |
| FS-B-012 | Require explicit future apply authorization | 0 | none | ACCEPT | EXPLICIT_AUTHORIZATION_REQUIRED | A later package must be explicitly authorized before any write/apply behavior can occur. |
| FS-B-013 | Preserve rollback and audit boundary | 0 | none | ACCEPT | ROLLBACK_AUDIT_BOUNDARY_PRESERVED | Any future controlled apply must preserve report, manifest, transcript, and savepoint evidence. |
| FS-B-014 | Carry warning visibility | 0 | none | WARN | WARNING_VISIBILITY_CARRIED | Two warning notes remain visible in this lane; they are not converted into authorization. |
