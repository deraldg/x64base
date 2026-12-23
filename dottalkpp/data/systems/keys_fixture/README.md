# keys_fixture -- KEYS regression fixture (DQ-0149 phase K0)

For the KEYS regression spec (`dottalkpp/data/scripts/keys_policy_regression.dts`,
2026-12-22 PT, owner card "Approve plan, start tests"; plan
`docs/maintenance/X64_COMPOSITE_KEYS_SCOPING_V1.md`). Only this README, the
schema files, the CSVs and `dbf/.gitkeep` are tracked. The spec builds KUQ,
KPL, KPLD, KPT and KPTD under `dbf/` and erases them at both ends.

- `KUQOK.csv` / `KUQDUP.csv`: rows for IMPORTSQL into KUQ (TXT, CODE; CODE is
  marked UNIQUE). KUQDUP repeats C001, which KUQ already holds.
- `KPL.schema.json`: one-field primary key LINE_ID plus a two-field unique
  index (PO_ID, LINE_NO), the shape of Cascade PO_Lines. `KPL.csv` is clean;
  `KPLDUP.csv` repeats (100, 1).
- `KPT.schema.json`: a two-field primary key (PLAYLIST, TRACK), the shape of
  Chinook PlaylistTrack. `KPT.csv` is clean; `KPTDUP.csv` repeats (1, 10).

- `KPU.schema.json` (K1, 2026-12-23 PT): the KPL shape with its two-field
  unique key declared in `keys` (UQ_PO_LINE = PO_ID, LINE_NO) instead of as a
  unique index. The spec builds `ukdb/dbf/KPU.dbf`; `ukdb/schemas/` is that
  table's own database, so its SYSKEY and SYSKEYFLD land there (not in the
  data root's schemas folder) and are erased at both ends.

The Chinook shape credits Luis Rocha's Chinook database (MIT).
