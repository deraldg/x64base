# describe_fit_fixture -- AIF-201 D3a regression database

A database of its own (it owns a `schemas/` folder) for the DESCRIBE_FIT
regression spec. Only this README, the schema file and the `.gitkeep`
placeholders are tracked. The spec creates the table under `dbf/` and the
display catalogs (`SYSDISPDOM`, `SYSDISPFLD`) under `schemas/`, and erases all
of them at both ends.

- `DSCFIT.schema.json` is an order table shaped to exercise the layout rules:
  stored captions wider than their values (`ID` -> "Order number"), a C(100)
  field wider than an 80-column screen, a hidden field, a memo, a DateTime
  that displays 14 cells.

Rules: `include/cli/field_fit.hpp`. Design:
`docs/maintenance/lanes/self_describing_objects/SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md`, section 4.2.
