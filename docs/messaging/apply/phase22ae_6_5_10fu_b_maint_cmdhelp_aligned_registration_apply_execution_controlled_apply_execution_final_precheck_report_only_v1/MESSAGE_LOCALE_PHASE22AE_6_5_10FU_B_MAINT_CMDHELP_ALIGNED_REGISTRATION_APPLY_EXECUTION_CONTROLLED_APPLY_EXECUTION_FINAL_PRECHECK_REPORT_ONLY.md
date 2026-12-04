MESSAGE_CATALOG_PHASE22AE_6_5_10FU_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_FINAL_PRECHECK_REPORT_ONLY_GREEN_FINAL_PRECHECK_READY_APPLY_HELD
  validation issues: 0
  validation failures: 0
  validation warnings: 2
  FT-B green status found: 1
  FT-B savepoint present: 1
  FT-B controlled apply execution authorization review accepted: 1
  FT-B active apply authorized: 0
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
  staged artifact marker checks passed: 13 / 13
  aggregate prior marker checks passed: 104 / 104
  controlled apply execution final precheck rows: 19
  controlled apply execution final precheck accept/hold/warn rows: 18 / 0 / 1
  controlled apply execution final precheck ready: 1
  active apply authorized by FU-B: 0
  recommend next gate report-only: 1
  authorization execution by FU-B: 0
  registration execution by FU-B: 0
  source files written by FU-B: 0
  active HELP DBF write by FU-B: 0
  HELP DATA apply by FU-B: 0
  CMDHELPCHK apply by FU-B: 0
  latest pointer changed by FU-B: 0
  active CDX/LMDB rebuild by FU-B: 0
  C++ behavior changed by FU-B: 0
  report: D:\code\ccode\docs\messaging\reports\MESSAGE_LOCALE_PHASE22AE_6_5_10FU_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_FINAL_PRECHECK_REPORT_ONLY.md
  apply report copy: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10fu_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_final_precheck_report_only_v1\MESSAGE_LOCALE_PHASE22AE_6_5_10FU_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_FINAL_PRECHECK_REPORT_ONLY.md
  manifest: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10fu_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_final_precheck_report_only_v1\manifests\MESSAGE_LOCALE_PHASE22AE_6_5_10FU_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_FINAL_PRECHECK_REPORT_ONLY.json
  precheck csv: D:\code\ccode\docs\messaging\apply\phase22ae_6_5_10fu_b_maint_cmdhelp_aligned_registration_apply_execution_controlled_apply_execution_final_precheck_report_only_v1\manifests\MESSAGE_LOCALE_PHASE22AE_6_5_10FU_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_FINAL_PRECHECK_ROWS.csv
  next gate: HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10FV_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_APPLY_EXECUTION_CONTROLLED_APPLY_EXECUTION_FINAL_PRECHECK_REVIEW_REPORT_ONLY
  reports: D:\code\ccode\docs\messaging\reports

## Controlled Apply Execution Final Precheck Rows

| row_id | precheck_item | source_evidence | result | active_apply_authorized | marker | note |
|---|---|---|---|---|---|---|
| FU_PRECHECK_001 | FT-B green status found | FT-B report | accept | 0 | FU_PRECHECK_FT_B_GREEN_STATUS_FOUND | FT-B green status found. |
| FU_PRECHECK_002 | FT-B savepoint present | MESSAGE_CATALOG_SAVEPOINT_JOURNAL.md | accept | 0 | FU_PRECHECK_FT_B_SAVEPOINT_PRESENT | FT-B savepoint present. |
| FU_PRECHECK_003 | FT-B controlled apply execution authorization review accepted | FT-B report | accept | 0 | FU_PRECHECK_FT_B_CONTROLLED_APPLY_EXECUTION_AUTHORIZATION_REVIEW_ACCEPTE | FT-B authorization review accepted. |
| FU_PRECHECK_004 | FT-B active apply held | FT-B report | accept | 0 | FU_PRECHECK_FT_B_ACTIVE_APPLY_HELD | FT-B kept active apply unauthorized. |
| FU_PRECHECK_005 | FS-B authorization plan ready | FS-B report | accept | 0 | FU_PRECHECK_FS_B_AUTHORIZATION_PLAN_READY | FS-B authorization plan ready. |
| FU_PRECHECK_006 | FS-B active apply held | FS-B report | accept | 0 | FU_PRECHECK_FS_B_ACTIVE_APPLY_HELD | FS-B kept active apply unauthorized. |
| FU_PRECHECK_007 | FR-B execution staging review accepted | FR-B report | accept | 0 | FU_PRECHECK_FR_B_EXECUTION_STAGING_REVIEW_ACCEPTED | FR-B staging review accepted. |
| FU_PRECHECK_008 | FR-B active apply held | FR-B report | accept | 0 | FU_PRECHECK_FR_B_ACTIVE_APPLY_HELD | FR-B kept active apply unauthorized. |
| FU_PRECHECK_009 | FQ-B execution staging ready | FQ-B report | accept | 0 | FU_PRECHECK_FQ_B_EXECUTION_STAGING_READY | FQ-B execution staging ready. |
| FU_PRECHECK_010 | FQ-B active apply held | FQ-B report | accept | 0 | FU_PRECHECK_FQ_B_ACTIVE_APPLY_HELD | FQ-B kept active apply unauthorized. |
| FU_PRECHECK_011 | FP-B execution plan review accepted | FP-B report | accept | 0 | FU_PRECHECK_FP_B_EXECUTION_PLAN_REVIEW_ACCEPTED | FP-B execution plan review accepted. |
| FU_PRECHECK_012 | FP-B active apply held | FP-B report | accept | 0 | FU_PRECHECK_FP_B_ACTIVE_APPLY_HELD | FP-B kept active apply unauthorized. |
| FU_PRECHECK_013 | FO-B execution plan ready | FO-B report | accept | 0 | FU_PRECHECK_FO_B_EXECUTION_PLAN_READY | FO-B execution plan ready. |
| FU_PRECHECK_014 | FK-B final authorization review accepted | FK-B report | accept | 0 | FU_PRECHECK_FK_B_FINAL_AUTHORIZATION_REVIEW_ACCEPTED | FK-B final authorization review accepted. |
| FU_PRECHECK_015 | FK-B active apply held | FK-B report | accept | 0 | FU_PRECHECK_FK_B_ACTIVE_APPLY_HELD | FK-B kept active apply unauthorized. |
| FU_PRECHECK_016 | staged artifact marker checks complete | FT/FR reports | accept | 0 | FU_PRECHECK_STAGED_ARTIFACT_MARKER_CHECKS_COMPLETE | Staged artifact marker checks are complete. |
| FU_PRECHECK_017 | aggregate prior marker checks complete | FT/FR reports | accept | 0 | FU_PRECHECK_AGGREGATE_PRIOR_MARKER_CHECKS_COMPLETE | Aggregate prior marker checks are complete. |
| FU_PRECHECK_018 | FT-B mutation counters zero | FT-B report | accept | 0 | FU_PRECHECK_FT_B_MUTATION_COUNTERS_ZERO | FT-B mutation counters are zero. |
| FU_PRECHECK_019 | warning visibility carried forward | controlled apply chain reports | warn | 0 | FU_PRECHECK_WARNING_VISIBILITY | Two report-only validation warnings are carried forward for visibility; they are not active-apply authorization. |
