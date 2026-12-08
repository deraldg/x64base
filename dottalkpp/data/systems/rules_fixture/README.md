# rules_fixture -- AIF-184 regression database

A database of its own (it owns a `schemas/` folder) for the RULES_* regression
specs. Only the text under `schemas/` is tracked. The specs create their tables
under `dbf/` and erase them at both ends.

Design: `docs/maintenance/FIELD_RULES_PER_DATABASE_SCOPING_V1.md`.
