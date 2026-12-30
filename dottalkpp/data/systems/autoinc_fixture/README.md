# autoinc_fixture -- AUTOINC regression fixture (AUTOINC plan step A0)

For the AUTOINC regression spec (`dottalkpp/data/scripts/autoinc_policy_regression.dts`,
2026-12-25 PT, owner card "Approve all as recommended" on the plan "Number rows
by field type, not by the name SID"; finding
`docs/maintenance/AIF156_FINDING_NUMBERING_BY_THE_NAME_SID_V1.md`). Only this
README and the `.gitkeep` files are tracked. The spec builds
its tables under `dbf/` (x64 and VFP) and `cdb/dbf/` (FoxPro 2.6, in a database
whose `cdb/schemas/` stays empty: since A3 the counter is in the table file) and erases them at
both ends.

The x64 arms use a one-field PRIMARY key, which numbers its rows; an x64
AUTOINC field is not planned until a table needs one (owner, 2026-12-25 PT).
