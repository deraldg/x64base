# autoinc_fixture -- AUTOINC regression fixture (AUTOINC plan step A0)

For the AUTOINC regression spec (`dottalkpp/data/scripts/autoinc_policy_regression.dts`,
2026-12-25 PT, owner card "Approve all as recommended" on the plan "Number rows
by field type, not by the name SID"; finding
`docs/maintenance/AIF156_FINDING_NUMBERING_BY_THE_NAME_SID_V1.md`). Only this
README, `AIB.schema.json` and the `.gitkeep` files are tracked. The spec builds
its tables under `dbf/` (x64 and VFP) and `cdb/dbf/` (FoxPro 2.6, in a database
whose `cdb/schemas/` will hold the key catalog row A3 adds) and erases them at
both ends.

- `AIB.schema.json`: a DDL schema whose ID field has type AUTOINC (ruling A-a).
  DDL refuses the type until step A1.
