MESSAGE_CATALOG_PHASE22AE_6_5_10FT_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_REVIEW_REPORT_ONLY_GREEN_AUTHORIZATION_REVIEW_ACCEPTED_APPLY_HELD
  validation issues: 0
  validation failures: 0
  validation warnings: 2
  FS-B green status found: 1
  FS-B savepoint present: 1
  FS-B controlled apply execution authorization plan ready: 1
  FS-B active apply authorized: 0
  FR-B controlled apply execution staging review accepted: 1
  FR-B active apply authorized: 0
  FQ-B controlled apply execution staging ready: 1
  FQ-B active apply authorized: 0
  FP-B controlled apply execution plan review accepted: 1
  FP-B active apply authorized: 0
  FO-B controlled apply execution plan ready: 1
  FK-B final authorization review accepted: 1
  FK-B active apply authorized: 0
  FS-B authorization plan rows: 14
  FS-B authorization plan rows reviewed: 14
  staged artifact marker checks passed: 13 / 13
  aggregate prior marker checks passed: 104 / 104
  review rows: 16
  review accept/hold/warn rows: 14 / 0 / 2
  MAINT/CMDHELP controlled apply execution authorization review accepted: 1
  active apply authorized by FT-B: 0
  recommend next gate report-only: 1
  authorization execution by FT-B: 0
  registration execution by FT-B: 0
  source files written by FT-B: 0
  active HELP DBF write by FT-B: 0
  HELP DATA apply by FT-B: 0
  CMDHELPCHK apply by FT-B: 0
  latest pointer changed by FT-B: 0
  active CDX/LMDB rebuild by FT-B: 0
  C++ behavior changed by FT-B: 0
  report: D:\code\ccode\docs\messaging\reports\MESSAGE_LOCALE_PHASE22AE_6_5_10FT_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_REVIEW_REPORT_ONLY.md
  apply report copy: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10ft_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_authorization_review_report_only_v1\MESSAGE_LOCALE_PHASE22AE_6_5_10FT_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_REVIEW_REPORT_ONLY.md
  manifest: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10ft_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_authorization_review_report_only_v1\manifests\MESSAGE_LOCALE_PHASE22AE_6_5_10FT_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_REVIEW_REPORT_ONLY.json
  review csv: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10ft_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_authorization_review_report_only_v1\manifests\MESSAGE_LOCALE_PHASE22AE_6_5_10FT_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_REVIEW_ROWS.csv
  next gate: HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10FU_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_FINAL_PRECHECK_REPORT_ONLY
  reports: D:\code\ccode\docs\messaging\reports

## Controlled Apply Execution Authorization Review Rows

| row_id | reviewed_item | authorization_plan_row_id | review_disposition | active_apply_authorized | marker | note |
|---|---|---|---|---|---|---|
| FT_REVIEW_001 | Confirm FR-B staging review gate | FS-B-001 | accept | 0 | FT_REVIEW_FR_B_STAGING_REVIEW_ACCEPTED | FR-B controlled apply execution staging review is green and accepted; apply remains held. Review-only: no active apply authorization granted. |
| FT_REVIEW_002 | Confirm prior controlled apply staging | FS-B-002 | accept | 0 | FT_REVIEW_FQ_B_STAGING_READY | FQ-B staging artifacts are ready and reviewed by FR-B. Review-only: no active apply authorization granted. |
| FT_REVIEW_003 | Confirm execution plan review | FS-B-003 | accept | 0 | FT_REVIEW_FP_B_PLAN_REVIEW_ACCEPTED | FP-B accepted the controlled apply execution plan while active apply stayed unauthorized. Review-only: no active apply authorization granted. |
| FT_REVIEW_004 | Confirm final authorization review inheritance | FS-B-004 | accept | 0 | FT_REVIEW_FK_B_FINAL_AUTHORIZATION_REVIEW_ACCEPTED | Final authorization review evidence is present as upstream guardrail context. Review-only: no active apply authorization granted. |
| FT_REVIEW_005 | Confirm active apply remains held | FS-B-005 | accept | 0 | FT_REVIEW_ACTIVE_APPLY_HELD | All observed upstream active-apply authorization metrics remain zero. Review-only: no active apply authorization granted. |
| FT_REVIEW_006 | Confirm mutation counters remain zero | FS-B-006 | accept | 0 | FT_REVIEW_MUTATION_COUNTERS_ZERO | No source, HELP DATA, CMDHELPCHK, latest-pointer, CDX/LMDB, or C++ behavior mutation is authorized by this package. Review-only: no active apply authorization granted. |
| FT_REVIEW_007 | Count FR-B reviewed staging rows | FS-B-007 | accept | 0 | FT_REVIEW_FR_B_REVIEW_ROWS_OBSERVED | FR-B review rows available for authorization planning: 15. Review-only: no active apply authorization granted. |
| FT_REVIEW_008 | Count FQ-B staged execution rows | FS-B-008 | accept | 0 | FT_REVIEW_FQ_B_STAGING_ROWS_OBSERVED | FQ-B staging rows available for authorization planning: 13. Review-only: no active apply authorization granted. |
| FT_REVIEW_009 | Carry aggregate marker evidence | FS-B-009 | accept | 0 | FT_REVIEW_AGGREGATE_MARKER_CHECKS_OBSERVED | aggregate prior marker checks observed 104 / 104. Review-only: no active apply authorization granted. |
| FT_REVIEW_010 | Define controlled authorization review handoff | FS-B-010 | accept | 0 | FT_REVIEW_NEXT_GATE_REPORT_ONLY | Next gate remains report-only and must review this authorization plan before any active apply package is considered. Review-only: no active apply authorization granted. |
| FT_REVIEW_011 | Hold execution command materialization | FS-B-011 | accept | 0 | FT_REVIEW_EXECUTION_MATERIALIZATION_HELD | No runnable apply execution command is emitted here; this is authorization planning only. Review-only: no active apply authorization granted. |
| FT_REVIEW_012 | Require explicit future apply authorization | FS-B-012 | accept | 0 | FT_REVIEW_EXPLICIT_AUTHORIZATION_REQUIRED | A later package must be explicitly authorized before any write/apply behavior can occur. Review-only: no active apply authorization granted. |
| FT_REVIEW_013 | Preserve rollback and audit boundary | FS-B-013 | accept | 0 | FT_REVIEW_ROLLBACK_AUDIT_BOUNDARY_PRESERVED | Any future controlled apply must preserve report, manifest, transcript, and savepoint evidence. Review-only: no active apply authorization granted. |
| FT_REVIEW_014 | Carry warning visibility | FS-B-014 | warn | 0 | FT_REVIEW_WARNING_VISIBILITY_CARRIED | Two warning notes remain visible in this lane; they are not converted into authorization. Review-only: no active apply authorization granted. |
| FT_REVIEW_015 | FS-B green/savepoint precondition | FS_PRECONDITION_GREEN_SAVEPOINT | accept | 0 | FT_REVIEW_FS_GREEN_SAVEPOINT | FS-B must be green and savepointed before final precheck planning. |
| FT_REVIEW_016 | warning visibility carried forward | FS_WARNING_VISIBILITY | warn | 0 | FT_REVIEW_WARNING_VISIBILITY | Warnings remain visible; they are not converted into active apply authorization. |
