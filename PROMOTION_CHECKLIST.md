# Promotion Checklist -- reviewed development work to `main`

Companion to `PROMOTION_PROCESS.md`. This is the ordered runbook for the FIRST
promotion after the manifest restructure, with the drift audit wired in as a
pass/fail gate. Existing scripts are referenced by their real names in
`tools/staging/`; the one NEW piece is `audit-drift.ps1`.

Most steps are report-only until an explicit `-Execute` / `--execute`. Read each
script's own help first — do not assume flags.

Amended 2026-12-06 (dev-39): the Gate 5 commands below now carry their
REQUIRED arguments as `<placeholders>` (each tool's `argparse` refuses to run
without them), the `PROMOTE.additions.manifest` pointer in step 6 is gone (that
file was never created, `PROMOTION_PROCESS.md` section 9.3), and step 9 points
at the release procedure.

## 0. Pre-flight (one-time decisions for this promotion)

- [ ] Run `python tools/staging/repository_role_guard.py` and confirm
      `D:\code\ccode`, branch `development`, allowed remote branch
      `development`.
- [ ] Confirm that this is a reviewed promotion, not a plan to push
      `development:main` or merge the `development` branch into `main`.
- [ ] **ONE LANE as of 2026-09-12.** `PROMOTE.manifest` now CARRIES `src/**`,
      `include/**`, `bindings/**`, `cmake/**`, `config/build_vectors.*`,
      `CMakeLists.txt`, `CMakePresets.json` and `vcpkg*.json`. The separate
      reviewed-source-branch lane is retired: it had not run since 2026-08-09
      and left `main` 71 source files behind with no `src/sqlsel/`. They still
      never arrive through a merge of `development` -- the overlay copies files,
      not history.
- [ ] **Reconcile `BUILDING.md`.** Manifest promotes it at repo root; `main`
      carries it at `docs/getting-started/BUILDING.md`. Pick one location.
- [ ] **Commit the manifest + process docs on `development`** (done:
      `965b39650`) and push only to `development`.
- [ ] Place `audit-drift.ps1` in `tools/staging/` and commit it.

## 1. Preserve current staging state

- [ ] `python tools/staging/preserve_staging_worktree.py --staging-root C:\x64base`
      `--repo-root D:\code\ccode --output-root <preservation dir>`
      `--baseline-csv <reviewed baseline csv> --expected-head <staging HEAD sha>`
      (Python 3.12; all five arguments required, `preserve_staging_worktree.py:244-248`)
      Binds branch/HEAD/status/hashes and backs up every dirty staging file
      with a byte-verified manifest. Writes nothing to `C:\x64base`.

## 2. Escrow the recoverable baseline

- [ ] `python tools/staging/create_public_baseline_escrow.py --staging-root C:\x64base`
      `--development-root D:\code\ccode --output-dir <escrow dir>`
      `--preservation-root <preservation dir> --overlay-plan-root <plan dir>`
      `--expected-head <staging HEAD sha>`
      (all six required, `create_public_baseline_escrow.py:429-434`)
      Git bundle + tar snapshot + SHA-256 ledger + preserved dirty/ignored
      layers. Required before any destructive `-Fresh` rebuild.

## 3. Plan the overlay (report-only)

- [ ] `python tools/staging/plan_gate5_staging_overlay.py --repo-root D:\code\ccode`
      `--staging-root C:\x64base --output-root <plan dir>`
      `--delta-candidate <reviewed manifest-delta candidate>`
      `--expected-delta-sha256 <sha256 of that candidate>`
      `--preservation-root <preservation dir> --expected-head <staging HEAD sha>`
      (all seven required, `plan_gate5_staging_overlay.py:302-308`)
      Expands the manifest delta, compares blob identity to clean HEAD, and
      FAILS if the plan touches any preserved dirty path beyond the expected
      `PROMOTE.manifest` delta. Resolve any failure here before executing.

## 4. Rebuild staging (report, then execute)

- [ ] `pwsh tools/staging/rebuild-staging.ps1`            # report-only
- [ ] Review the expanded file set. Since 2026-09-12 `src/**`, `include/**`,
      bindings and build configuration in an overlay plan are EXPECTED, not an
      error. What to check instead: the source set is COMPLETE (a subset breaks
      the build -- `config/build_vectors.cmake` is a non-optional CMake include)
      and the untracked report is empty or understood. This is still the moment
      a bad glob is caught cheaply.
- [ ] `pwsh tools/staging/rebuild-staging.ps1 -Execute`   # apply
      (or the bound executor: `python tools/staging/execute_gate5_staging_rebuild.py`
      `--staging-root C:\x64base --development-root D:\code\ccode`
      `--escrow-root <escrow dir> --expected-escrow-manifest-sha256 <sha256>`
      `--output-root <run dir> --execute`; without `--execute` it only reports,
      `execute_gate5_staging_rebuild.py:413-418`)

## 5. Purge junk & non-publish lanes from `main`

Run in the `C:\x64base` (main) clone. These were leaking into the public repo:

- [ ] `git rm -r --cached **/__pycache__`  and add `__pycache__/` + `*.pyc` to
      `.gitignore`   (58 files)
- [ ] `git rm -r --cached` the messaging/metadata lanes now in `main`  (41 files):
      `docs/maintenance/lanes/messaging`, `docs/maintenance/lanes/metadata`,
      `dottalkpp/data/messaging`, `dottalkpp/data/indexes/messaging`,
      `dottalkpp/data/scripts/messaging`, `dottalkpp/docs/messaging`

## 6. DRIFT GATE (pass/fail) — the verification step

- [ ] `pwsh tools/staging/audit-drift.ps1`
      PASS requires: **0 off-allow-list DIFF**, **0 `__pycache__`/`*.pyc`**,
      **0 non-publish-lane files**. Nonzero exit = do not push.
      - GONE files are reported, not fatal (staging-authored docs like
        `CHANGELOG.md`). Use `-StrictGone` only if you expect none.
      - `-ReportOnly` prints the report without failing (for a dry look).
- [ ] If it FAILS on off-allow-list DIFF: either add those paths to
      `PROMOTE.manifest` itself and re-run from step 4, or purge them from
      `main`. There is no second allow-list file (`PROMOTION_PROCESS.md`
      section 9.3).

## 7. Change-set gate + push

Run in the `C:\x64base` (main) clone:

- [ ] `python tools/staging/repository_role_guard.py` must identify sterilized
      staging on `main` with `main` as the only allowed remote branch.
- [ ] `python tools/staging/prepush_gate.py`   # inspects the staged change set
      (exit 0 clean · 2 hard-block · 3 warn-needs-ack). Use `--allow-data` only
      for a fixture change you deliberately named.
- [ ] Confirm `development` is not an ancestor of the proposed `main` tip.
- [ ] `git commit` then `git push` to `main` from `C:\x64base` only.
- [ ] In `D:\code\ccode`: `git fetch --prune` (drop the old branch ref);
      in `C:\x64base`: `git fetch --prune`.

## 8. Post-promotion

- [ ] Re-run `pwsh tools/staging/audit-drift.ps1` — should be a clean PASS with
      off-allow-list DIFF trending to 0.
- [ ] Retire or rewrite `WORKFLOW_X64BASE.md` (superseded by
      `PROMOTION_PROCESS.md`).
- [ ] Run `python tools/staging/repository_role_guard.py --install-hooks` so the
      role guard runs on every commit and push and the change-set gate runs on
      every commit.

## 9. Release (only when this promotion is a tagged release)

- [ ] Follow `PROMOTION_PROCESS.md` section 10, "Release": an annotated
      `vX.Y.Z-<maturity>` tag cut in `C:\x64base` on `main`, pushed, built by
      `.github/workflows/release.yml` into a DRAFT release, then published and
      marked prerelease by hand. Nothing in this checklist replaces that section.

## Gate summary

| Gate | Script | Scope | Fail = |
|---|---|---|---|
| Overlay plan | `plan_gate5_staging_overlay.py` | overlay vs clean HEAD | touches unexpected dirty path |
| **Drift** | **`audit-drift.ps1`** | **tree parity dev↔main + allow-list** | **off-list DIFF / junk / non-publish lane** |
| Change-set | `prepush_gate.py` | staged diff | build junk / binaries / unacked data |
