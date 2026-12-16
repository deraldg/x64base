# dottalkpp/data/passes -- scheduled pass tables (AIF-193)

Runtime x64 tables written by `tools/passes/run_passes.py`; gitignored, so a run
never dirties the tree. Concept and rulings:
`docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`.

- `SYSPASS` -- the pass catalog, rebuilt from `tools/passes/passes.csv` on every run.
- `SYSPASSRUN` -- one row per run, append-only. The only state nothing can rebuild.
- `SYSPASSFIND` -- one row per finding key; rebuilt whole on each run.
- `_work/` -- the engine scripts and logs of the last run (for diagnosis).

Read them like any table: `SETPATH DBF passes`, `USE SYSPASSRUN`, `SQLSEL ...`,
or `python tools/passes/run_passes.py status`.
