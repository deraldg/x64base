# tools/passes -- scheduled maintenance passes (AIF-193)

Home of the pass catalog and, from phase P1, its runner. Concept, tiers, tables
and the open rulings: `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`.

Like checking your oil every week and changing it every three months:

- a CHECK is the dipstick -- quick, read-only, frequent, needs no AI, gives a
  verdict (OK, REVIEW, FAIL);
- a SERVICE is the oil change -- deep, rare, usually needs an AI or the owner,
  and ends in a pull request, never a direct change to `development`.

## What is here now (phase P0)

- `passes.csv` -- the DRAFT catalog, every row `proposed`. It becomes the
  reviewable source of the x64 table `SYSPASS` once ruling P-a is given. Adding
  a pass is a row here and a PR.

## What is not here yet

- `run_passes.py` (`due`, `run`, `record`), the `SYSPASS` / `SYSPASSRUN` seed
  script and the `x64base Pass Runner` scheduled task. Phase P1, after the
  rulings. Nothing in this folder is scheduled or run today.
