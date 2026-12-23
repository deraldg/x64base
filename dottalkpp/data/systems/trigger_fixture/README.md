# trigger_fixture -- TRIGGERS regression fixture (AIF-087 phase T0)

For `dottalkpp/data/scripts/triggers_regression.dts` and
`tools/checks/trigger_sessions.py` (2026-12-23 PT, owner card "Approve and start
tests"; plan `docs/maintenance/X64_TRIGGER_COMMAND_SCOPING_V1.md`). Only this
README, the CSVs and the two `.gitkeep` files are tracked. The tables are built
under `dbf/` and erased at both ends. `schemas/` is where SYSTRIGGER will live.

- `TGO.csv`: nine clean rows (A is never above B; row 3 is the KEEP row).
- `TRGCOV.csv`: the one row the coverage run loads (`REGRESSION TRIGGERVETO COVERAGE`).
- `TGOOK.csv`: one clean row. `TGOBAD.csv`: one clean row, then one with B below A.
