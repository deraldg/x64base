# fkey_fixture -- FOREIGN_KEYS regression fixture (AIF-184 phases FK0 and FK2)

For `dottalkpp/data/scripts/foreign_keys_regression.dts` and
`tools/checks/fkey_two_sessions.py` (2026-12-23 PT, owner card "Approve both,
start tests"; plan `docs/maintenance/X64_FOREIGN_KEYS_SCOPING_V1.md`). Only this
README, the schema files, the CSVs and the two `.gitkeep` files are tracked. The
tables are built under `dbf/`, their keys and foreign keys under `schemas/`, and all are
erased at both ends.

- `FKP`: the parent, IDs 1 to 9. Each arm uses its own parent row.
- `FKC` (HARD, RESTRICT), `FKS` (SOFT), `FKX` (HARD, CASCADE): children of FKP.
- `FKI`: a child whose reference is its first column, because IMPORTSQL maps CSV
  columns by position. `FKIORPH.csv` holds one good row and one orphan.
- `FKT`: refers to itself. `FKZ` and `FKY`: a parent to overwrite, zap and erase.
- `FKM` and `FKN`: a two-field reference to a two-field unique key, `UK_FKM`.
- `FKCBAD.csv`: seed rows with an orphan.
