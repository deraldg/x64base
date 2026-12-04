# Phase 22AE.6.5.10CT-B Native Candidate Table Materialization Staging

- Status: MESSAGE_CATALOG_PHASE22AE_6_5_10CT_B_NATIVE_CANDIDATE_TABLE_MATERIALIZATION_STAGING_GREEN_DTS_AND_CSV_STAGED_SOURCE_HELD
- Validation issues: 0
- Corrected concept: DotTalk++ native table/materialization command path
- CS-B status green: 1
- CS-B savepoint present: 1
- Official latest before CT-B: `MSG-022AE.6.5.10DD`
- Candidate tables: `MSGHELP_CT`, `CMDCHK_CT`, `MSGGATE_CT`
- Candidate input rows: 11
- DTS executed by package: 0
- DBF created by package: 0
- CDX/LMDB created by package: 0
- Native table materialization confirmed now: 0
- HELP DATA apply executed: 0
- CMDHELPCHK apply executed: 0
- Latest pointer changed by CT-B: 0
- Next gate: HOLD_OR_RUN_CT_B_DOTTALK_NATIVE_TABLE_MATERIALIZATION_DTS_AND_CAPTURE_TRANSCRIPT

CT-B stages candidate CSV files and a DotTalk++ `.dts` proof script using native commands: SETPATH, CREATE X64, IMPORT, COUNT, FIELDS, STRUCT, DISPLAY, SMARTLIST ALL, CDX CREATE, CDX ADDTAG, BUILDLMDB, SET INDEX, SET ORDER TO TAG, CLOSE, WORKSPACE, and AREA.
