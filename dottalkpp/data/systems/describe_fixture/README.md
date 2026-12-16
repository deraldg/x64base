# describe_fixture -- AIF-201 D2 regression database

A database of its own (it owns a `schemas/` folder) with a nested database
`child/`, for the DESCRIBE_STORED and TRANSFORM_PICTURE regression specs. Only this README, the
schema files and the `.gitkeep` placeholders are tracked. The spec creates the
tables under `dbf/` and `child/dbf/` and the display catalogs
(`SYSDISPDOM`, `SYSDISPFLD`) under each `schemas/`, and erases all of them at
both ends.

- `DSCDOM.schema.json` declares the domain MONEY (in the parent database).
- `DSCKID.schema.json` builds a table in `child/` whose field uses MONEY, so
  the domain resolves up the database chain.
- `DSCBAD.schema.json` carries an unknown display key; the spec checks it is
  refused by name with nothing stored.
- `DSCFMT.schema.json` carries a display format outside the picture subset
  (`$999,999.99`); the TRANSFORM_PICTURE spec (AIF-201 U2) checks DDL VALIDATE
  refuses it by name. No table is built from it.

Design: `docs/maintenance/lanes/self_describing_objects/SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md`.
