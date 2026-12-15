# describe_fixture -- AIF-201 D2 regression database

A database of its own (it owns a `schemas/` folder) with a nested database
`child/`, for the DESCRIBE_STORED regression spec. Only this README, the
schema files and the `.gitkeep` placeholders are tracked. The spec creates the
tables under `dbf/` and `child/dbf/` and the display catalogs
(`SYSDISPDOM`, `SYSDISPFLD`) under each `schemas/`, and erases all of them at
both ends.

- `DSCDOM.schema.json` declares the domain MONEY (in the parent database).
- `DSCKID.schema.json` builds a table in `child/` whose field uses MONEY, so
  the domain resolves up the database chain.
- `DSCBAD.schema.json` carries an unknown display key; the spec checks it is
  refused by name with nothing stored.

Design: `docs/maintenance/lanes/self_describing_objects/SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md`.
