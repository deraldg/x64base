# dottalkpp/data/bench -- benchmark recipe book tables (AIF-207)

Runtime x64 tables written by `tools/recipes/run_recipe.py`; gitignored, so a cook
never dirties the tree. Plan and rulings:
`docs/maintenance/lanes/benchmark_recipes/BENCHMARK_RECIPE_BOOK_PLAN_V1.md`.

- `SYSRECIPE` -- the recipe catalog, rebuilt from `tools/recipes/recipes.csv` on every run.
- `SYSBENCHRUN` -- one row per cook, append-only: recipe and version, host, cores, engine SHA-256,
  commit, engine and oracle versions, pass/fail/gap/error counts, median engine and oracle seconds
  over the answered items, verdict, the run it was compared with.
- `SYSBENCHITEM` -- one row per query (or transaction type) per repeat.
- `runs/<run id>/` -- the raw reports of each cook. `_work/` -- the engine scripts and logs of the
  last ledger write. `_cook.lock` -- present only while a cook runs.

Read them like any table: `SETPATH DBF bench`, `USE SYSBENCHRUN`, `SQLSEL ...`,
or `python tools/recipes/run_recipe.py status`.
