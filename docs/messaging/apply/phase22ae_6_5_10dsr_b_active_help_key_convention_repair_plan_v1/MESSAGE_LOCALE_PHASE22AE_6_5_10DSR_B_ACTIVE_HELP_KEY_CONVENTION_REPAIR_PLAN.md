# Phase 22AE.6.5.10DSR-B Active HELP Key Convention Repair Plan

- Status: MESSAGE_CATALOG_PHASE22AE_6_5_10DSR_B_ACTIVE_HELP_KEY_CONVENTION_REPAIR_PLAN_GREEN_DTB_HELD_KEY_POLICY_CORRECTED
- Validation issues: 0
- DS0-B status green: 1
- DS-B status green: 1
- DS-B savepoint present: 0
- DT-B savepoint present: 0
- Active HELP key convention evidence accepted: 1
- DS-B key policy repair required: 1
- Old DT-B held/superseded if not run: 1
- Rebuild DT-B required with active key policy: 1
- Corrected candidate key shape rows: 3
- Active DBF/CDX/LMDB write authorized now: 0
- Active DBF/CDX/LMDB write executed now: 0
- Dry-run authorized now: 0
- Apply execution authorized now: 0
- Source mutation authorized now: 0
- Permanent Python/tool promotion authorized now: 0
- Latest pointer changed by DSR-B: 0
- Next gate: HOLD_OR_REBUILD_PHASE22AE_6_5_10DT_B_PACKAGE_LOCAL_SOURCE_LOCALE_HELP_DRY_RUN_STAGING_PLAN_WITH_ACTIVE_KEY_POLICY

Operator runtime evidence shows active HELP catalog keys use `CATALOG|TOPIC` format, for example `DOT|ABOUT`, with `CATALOG=DOT` and `TOPIC=ABOUT`. DSR-B repairs the prior policy and holds the old DT-B dry-run staging package until it is rebuilt against this convention.
