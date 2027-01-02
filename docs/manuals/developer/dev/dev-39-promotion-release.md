# DEV-39 Promotion, Staging and Release

```yaml
page_id: DEV-39
title: Promotion, Staging and Release
status: ACCEPTED
review: ACCEPT
accepted_by: member.derald (2026-12-07)
review_note: "Owner accepted without line review, 2026-12-07; Known-gaps decisions remain open."
anchor: ANCHOR-PROMOTION-RELEASE
last_verified: 2026-12-06
evidence_classes: [SOURCE, MEASURED]
lane: AIF-181
related_lanes: [AIF-092, AIF-120, AIF-050]
```

How a change travels from the development clone to the public `main` branch,
and from `main` to a downloadable release: the allow-list that decides what
publishes, the staging rebuild and its recovery tools, the drift audit, the
CMake packaging that builds the release zip, and the tag-driven workflow that
uploads it.

**This chapter was written from the source and from fresh measurements, not
from memory.** Every path, line and ruling below was read out of
`PROMOTION_PROCESS.md`, `PROMOTION_CHECKLIST.md`, `PROMOTE.manifest`,
`docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md`,
`tools/staging/rebuild-staging.ps1`, `tools/staging/audit-drift.ps1`,
`tools/staging/preserve_staging_worktree.py`,
`tools/staging/create_public_baseline_escrow.py`,
`tools/staging/plan_gate5_staging_overlay.py`,
`tools/staging/execute_gate5_staging_rebuild.py`,
`tools/staging/generate_public_manifest.py`,
`tools/staging/check_version_coherence.py`,
`tools/staging/repository_role_guard.py`, `tools/staging/prepush_gate.py`,
`tools/staging/README.md`, the root `CMakeLists.txt`, `CMakePresets.json`,
`config/package/*.manifest`, `tools/packaging/build_product_inventory.py`,
`tools/packaging/start.ps1`, `tools/packaging/start.cmd`,
`.github/workflows/release.yml`, `ci.yml` and `build-windows.yml`,
`RELEASE_NOTES.md`, `CHANGELOG.md` and `BUILDING.md`. **Line numbers are as of
the commit that carries this chapter**, whose parent is `0598f8ee7`
(2026-12-06); that commit also adds `@dottalk.file v1` banners to most of the
scripts above, which moved their lines. They will drift, but the function and
step names next to them will not. The one exception is
`tools/staging/prepush_gate.py`, whose banner is held as a separate patch
because the file carried another session's uncommitted edit; it is cited by
function name only.

**Documents this commit corrects**, because they disagreed with the scripts
they describe (owner ruling 2026-12-06, "fix them in the dev-39 commit"):
`PROMOTION_PROCESS.md` section 5 step 2 (it said `.gitignore` guards the
overlay; it does not) plus a new section 10, "Release";
`PROMOTION_CHECKLIST.md` (tool arguments, a pointer to a file that never
existed, a release step); the role and promotion contract (rules 7-8, Tag
Convention rules 2 and 4, a note under rule 10); and the header comment of
`rebuild-staging.ps1`. DEV-21 gained a build-matrix section in the same commit.

The measurements are in `docs/manuals/developer/evidence/dev-39/` and were
taken the same day on the Windows host, PowerShell 7, against `C:\x64base`
and GitHub read-only. `capture_dev39.ps1` there re-runs all of them. Nothing
in that folder writes to staging.

## 1. Why this exists

There are four places a line of DotTalk++ can be, and it moves through them
in one direction:

```
D:\code\ccode (development)  --PROMOTE.manifest overlay-->  C:\x64base (main)
        --push-->  github main  --annotated tag-->  release.yml  --> GitHub release
```

- **Development** (`D:\code\ccode`, branch `development`) is the only
  authoring surface. Pushing it updates the integration branch and publishes
  nothing to `main`.
- **Staging** (`C:\x64base`, branch `main`) is a rebuildable build output, not
  a second authority. It is the only clone that commits and pushes `main`.
- **`main` on GitHub** is the public snapshot, canonical for downloads and
  pull requests.
- **A release** is a tag on `main` plus the zip a workflow builds from it.

The arrow is not a merge. `PROMOTION_PROCESS.md` opens with the non-negotiable
rule: never push `development:main` and never merge `development` into
`main`. The overlay copies FILES, so `main` never inherits development's
history.

## 2. Repository roles and the manifest

**Roles are declared, then guarded.**
`docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md` states which
clone may push which ref, and `tools/staging/repository_role_guard.py`
enforces it from the pre-commit and pre-push hooks (`main` at `:735`; the tag
arm at `:497-562`). A clone recognises itself by path or by
`git config --local x64base.role` (`DECLARED_ROLE_KEY`, `:166`). The guard is
covered in depth by DEV-40; what matters here is that it only runs where its
hook is installed (section 8).

**`PROMOTE.manifest` is an allow-list, not an ignore-list.** A file publishes
only if a glob in it matches the file AND git tracks the file in development.
Every entry sits under a PRODUCT or a MODEL/DEV publish-lane section
(`PROMOTION_PROCESS.md` section 3). Since 2026-09-12 engine source travels in
the same overlay as data and documents: `src/**`, `include/**` and
`bindings/**` are at `PROMOTE.manifest:181-183`, beside `CMakeLists.txt`,
`CMakePresets.json`, `cmake/**`, `config/*`, `tools/packaging/*` and the
workflows. The separate source-promotion branch that used to carry source
is retired. The non-publish MDO lanes (`messaging`, `metadata`, `sandbox`)
must never match.

**`.gitignore` and `PROMOTE.manifest` do not overlap.** The first is the
universal deny-list, the second decides what leaves development, and `git
ls-files` is the guard between them (`PROMOTION_PROCESS.md` section 4 rule 3).

## 3. The staging rebuild

**`tools/staging/rebuild-staging.ps1`** is the overlay. It is REPORT-ONLY
unless `-Execute` (`:477-480`), and it never commits or pushes.

| Step | Where | What it does |
| --- | --- | --- |
| Parameters | `:76-87` | `-Dev` defaults to the clone the script lives in; `-Staging C:\x64base`; `-Fresh`, `-StrictTracked`, `-Execute`, `-RecoveryManifest` |
| Escrow check | `Get-VerifiedEscrow`, `:96-197`; called at `:199-212` | `-Fresh -Execute` refuses to run without a verified recovery manifest whose HEAD matches staging and `origin/main` |
| Baseline | `:222-281` | clones `main` if there is no clone; with `-Fresh -Execute` resets to `origin/main`, cleans, and restores the preserved dirty and ignored layers |
| Plan | `:284-358` | expands every manifest glob, then keeps only files in development's `git ls-files`; untracked matches are dropped, listed, and written to `tmp/overlay_untracked.txt` |
| Dirty report | `:405-444` | a tracked file whose worktree differs from HEAD publishes ANYWAY and is listed as DIRTY (`tmp/overlay_dirty.txt`); `-StrictTracked` refuses instead |
| Tripwire | `:447-460` | the residual `$deny` regex must match no tracked file, or it throws |
| Copy | `:486-494` | `-Execute` only |
| Local-path guard | `:518-573` | reports machine-absolute paths in the overlaid text files, using `tools/common/local_paths.json` |
| Next steps | `:578-585` | prints the review, commit and push commands for staging |

**Report-only still writes inside development.** The untracked and dirty
lists go to `D:\code\ccode\tmp\` (gitignored), overwriting the previous run's.

**The Gate 5 tools are the recovery-bound path.** They were added after
agents treated staging as scratch and destroyed uncommitted work
(`labtalk/ai_portal/PROMOTION_MODEL_SEED_V1.md`). Each takes its inputs as
required arguments and refuses to run without them; the exact commands are in
`PROMOTION_CHECKLIST.md` steps 1-4.

| Tool | Required arguments | Job |
| --- | --- | --- |
| `preserve_staging_worktree.py` | `:244-248` | binds staging branch, HEAD and status to a reviewed baseline, then backs up every dirty staging file with a byte-verified manifest; never writes `C:\x64base` |
| `create_public_baseline_escrow.py` | `:429-434` | Git bundle, tar snapshot, per-file SHA-256 ledger, public-baseline-only ledger, and self-contained copies of the preserved layers and the Gate 5 plan |
| `plan_gate5_staging_overlay.py` | `:302-308` | expands the reviewed manifest delta, compares each file's Git blob identity to the clean staging HEAD, and fails if the plan touches a preserved dirty path other than the expected delta |
| `execute_gate5_staging_rebuild.py` | `:413-418` | report-only unless `--execute`; verifies the bindings, refuses a moved public baseline, resets, restores, applies only the bound ledger, verifies, and reconstructs the pre-run state from escrow if verification fails |

`rebuild-staging.ps1 -Fresh -Execute -RecoveryManifest <json>` consumes the
escrow manifest that `create_public_baseline_escrow.py` writes (schema
`dottalk.staging.public_baseline_escrow.v1`); it verifies an escrow, it never
creates one.

**After the overlay, staging must build and pass its suite before anything is
pushed.** `PROMOTION_PROCESS.md` section 5 steps 3-3c make the staging build,
`REGRESSION CURATED SUITE`, a closure check for the scripts that
`cmd_regression.cpp` registers, and the LMDB regeneration GATING. None of
those steps is scripted end to end; they are run by hand from that section.

## 4. Drift audit

**`tools/staging/audit-drift.ps1`** is the pass/fail gate for
`PROMOTION_PROCESS.md` section 6. It enumerates what a clone of `main`
actually gets, `git -C C:\x64base ls-files` (`:118`), and classifies each
tracked file:

| Class | Meaning | Fails the gate |
| --- | --- | --- |
| projection match | on the allow-list and byte-identical to development | no |
| projection DRIFT | on the allow-list, content differs from development | yes |
| OFF-projection | tracked on `main`, matched by no glob | yes |
| GONE | on the allow-list on `main`, absent in development | only with `-StrictGone` |
| junk | `__pycache__` or `*.pyc` | yes |
| non-publish lane | `messaging`, `metadata` or `sandbox` path | yes |

Comparison is by SHA-256 (`:143-145`), not date. `AI_PORTAL.md`,
`AI_README.md` and `dottalkpp/bin/init.ini` are staging-owned and exempt
(`:135`). `-ReportOnly` always exits 0 (`:174-178`). The script writes
nothing.

**Read a DRIFT count between promotions as the size of the next promotion,
not as a fault.** Development moves daily; drift is zero only immediately
after a rebuild. The evidence run shows a large DRIFT list and no
off-projection, junk or non-publish file.

**`generate_public_manifest.py`** derives `MANIFEST.txt`, the publication
receipt that ships at the root of `main`. `--check` (`:252`) exits 2 when the
committed receipt no longer matches the tree; the evidence run returned 2, so
the receipt is due a `--write` before the next promotion.

## 5. Release packaging

**The version has one home.** `project(DotTalkpp VERSION X.Y)` at
`CMakeLists.txt:24` is the authority. `check_version_coherence.py` (bannered,
run by the pre-commit gate) refuses a second declaration. The displayed label
is derived, never typed: `DOTTALKPP_MATURITY` (`:88`, a cache string: alpha,
beta, rc or release) plus the version renders "beta 1.d" for 1.3, because the
minor number becomes a letter (`:60-84`). Configure also records the short
commit, the commit date and a dirty flag that counts tracked files only
(`:92-134`), and writes them into the generated header
`generated/dottalk/version_stamp.hpp` from `config/version_stamp.hpp.in`
(`:405-411`).

**What goes into the zip is decided by CMake install rules**, not by a copy
script:

| Piece | Where |
| --- | --- |
| `dottalkpp.exe` and its runtime DLLs, plus `sqlite3.dll` and `libsodium.dll` | `install(TARGETS dottalkpp ...)` and `TARGET_RUNTIME_DLLS`, `CMakeLists.txt:1134-1162` |
| The GUI executable when it is built | `:1123-1125` |
| `LICENSE`, `start.ps1`, `start.cmd` at the package root | `:897-903` |
| The product manifest and inventory, renamed `product.manifest` and `product-inventory.json` | `:905-909` |
| The license of every outside piece, unchanged, in `licenses/`, and `THIRD_PARTY_NOTICES.txt` | `tools/packaging/package_licenses.py`; a new piece needs a row in `config/package/outside_pieces.csv`, or the install stops |
| The tracked runtime data the product manifest selects | `:891` |

**A product manifest is the third filter.** `.gitignore` never versions a
file, `PROMOTE.manifest` publishes it to `main`, and
`config/package/<product>.manifest` decides what a named product ships
(`CMakeLists.txt:787-811`). `DOTTALK_PRODUCT` picks the manifest.
`tools/packaging/build_product_inventory.py` reads it at configure time,
keeps only git-tracked files (`tracked_files`, `:40`), refuses binaries,
LMDB sidecars and scratch paths (`forbidden_reason`, `:63`), and writes a
SHA-256 inventory (schema `dottalk-product-inventory-v1`, `:110`) into
`build/package/`. A ctest per product (`package_manifest_<product>`,
`:913-931`) re-runs the same validation. `DOTTALK_SKIP_PACKAGE_INVENTORY`
(`:801`) turns the step off for in-loop builds; `wsl-lean` sets it.

| Product | What its manifest ships |
| --- | --- |
| DEVELOPMENT | the three runtime `.ini` files and all tracked `dottalkpp/data/**` |
| EDUCATIONAL | the `.ini` files, the help store, and the small x32 teaching set |
| LEAN | the `.ini` files only |
| PROFESSIONAL | the `.ini` files only, identical to LEAN |

**`start.ps1` and `start.cmd` are the user's front door.** The runtime treats
its launch directory as the data root, so both push into `data\`, run
`bin\dottalkpp.exe` with any arguments passed through, and return the shell
to where it was (`start.ps1:40-64`). `start.ps1 -FirstRun` (`:42-57`) builds
the LMDB indexes once, MCC x64 then Cascade ERP, each in its own process,
because LMDB environments are derived and never shipped. Their banners are
comment lines above the code and change nothing they do.

**`.github/workflows/release.yml` builds the download.** On a `v*` tag
(`:40`) it runs on `windows-2022` (`:49`), configures `pro-md` with the
`tv;index;sqlite-tool` features (`:68`), builds and runs ctest (`:71-72`),
installs into `stage/x64base-<tag>-windows-x64` (`:77`), adds `LICENSE`,
`README.md`, `CHANGELOG.md` and `RELEASE_NOTES.md` (`:78`), zips it (`:79`),
writes `<zip>.sha256` as `<lowercase hash>  <name>` (`:80`), and creates a
DRAFT release with the notes file as its body (`:88-93`). The release build is
therefore DEVELOPMENT product, LMDB, Turbo Vision. It runs none of the house
gates, and its own banner says so.

## 6. The release procedure

The procedure is recorded once, in `PROMOTION_PROCESS.md` section 10,
"Release", and `PROMOTION_CHECKLIST.md` step 9 points at it. In outline:
bump the version and write the notes on development, promote, cut an
annotated `vX.Y.Z-<maturity>` tag on `main` in `C:\x64base`, push it, let
`release.yml` build the draft, then publish it and mark it prerelease by
hand. Read that section for the measured detail and for the steps marked
"owner to confirm".

Two facts from the evidence anchor it:

- The v1.3.0-beta tag in staging peels to staging's HEAD, and the published
  zip's GitHub digest equals the SHA-256 recorded in
  `docs/manuals/user/install.md`.
- The workflow creates a draft and passes no prerelease flag, yet every v1
  release is a published prerelease. The publish step is manual.

## 7. ODBC releases

The ODBC driver ships as its own release family, tagged
`odbc-v<version>-lmdb` and `odbc-v<version>-nolmdb`, one release per flavor.
No workflow builds them; they are built and uploaded by hand. Their notes are
`bindings/odbc/RELEASE_NOTES.md`, and the driver, its two flavors and its
version stamp are DEV-37. They do not pass through the `PROMOTE.manifest`
overlay as a separate artifact: the driver source travels with
`bindings/**`, and the release assets are uploaded directly.

## 8. Gates touching promotion

DEV-40 covers the gates. The ones a promotion meets:

- **Pre-commit in development:** `tools/staging/prepush_gate.py`, installed by
  `python tools/staging/prepush_gate.py --install-hook`, runs
  `repository_role_guard.py`, the AIF and R-number collision gates,
  `check_version_coherence.py`, the `MANIFEST.txt` receipt check
  (`generate_public_manifest.py`) and others. Despite its name it runs at
  commit time.
- **In staging:** `PROMOTION_CHECKLIST.md` step 7 asks for the role guard and
  `prepush_gate.py` before the `main` commit. Measured 2026-12-06,
  `C:\x64base\.git\hooks` held only sample hooks, so nothing runs them there
  automatically.
- **On GitHub:** `ci.yml` (repository policy, `core-vcpkg` on Windows and
  Ubuntu), `build-windows.yml` (MSVC) and `release.yml` prove that the code
  builds and its tests pass. Each carries a banner saying it runs none of the
  house gates (OI-024 decision 3).
- **Projection:** `audit-drift.ps1` (section 4) is run by hand.

## 9. Testing and evidence

All read-only; all in `docs/manuals/developer/evidence/dev-39/`, each file
starting with the exact command.

| File | What it shows |
| --- | --- |
| `tags_and_releases.console.txt` | local `v*` tags, the `v1*` tags on origin with their peeled commits, and the GitHub release list including the `odbc-v*` family |
| `release_v130_assets.console.txt` | v1.3.0-beta is published, prerelease, not draft; the zip's GitHub digest; the matching line in the user install page |
| `staging_head.console.txt` | staging's HEAD, its v1 tags, and the v1.3.0-beta tag peeling to that HEAD |
| `audit_drift_reportonly.console.txt` | the projection audit against `C:\x64base` |
| `closure_check_3b.console.txt` | `PROMOTION_PROCESS.md` step 3b against `C:\x64base`; the one miss is a pinocchio script that `PROMOTE.manifest` deliberately withholds |
| `generate_public_manifest_check.console.txt` | the `MANIFEST.txt` receipt is stale (exit 2) |
| `check_version_coherence.console.txt` | one version authority, no second declaration |
| `cmake_presets.console.txt` | configure presets visible on Windows, build presets, and the four `package_manifest_*` ctests |
| `build_matrix_drift.ps1`, `.console.txt` | the SYSBUILD registries against the tree (DEV-21) |
| `package_inventory.console.txt`, `package_inventory_<product>.json` | the product inventories for all four products, run with the configure-time tool |

The zip itself was not re-hashed locally; it is no longer on disk, and the
GitHub asset digest is the comparison.

## 10. Known gaps

- **No gate ties a tag to the version.** The tag's `X.Y` should equal
  `project(VERSION)` and its suffix `DOTTALKPP_MATURITY`; nothing compares
  them, and `release.yml` names the zip from the tag alone. One v1 tag
  (`v1.1.0-beta`) is lightweight, which the tag convention forbids.
- **Five glob engines read the allow-lists and nothing proves they agree:**
  `rebuild-staging.ps1` (Get-ChildItem with a `**` split, `:314-349`),
  `audit-drift.ps1` (`Convert-GlobToRegex`, `:71`),
  `generate_public_manifest.py` (`_match`, `:153`),
  `plan_gate5_staging_overlay.py` (`expand_entry`, `:75`), and
  `build_product_inventory.py` (`matches`, `:55`) for the product manifests.
- **The release build and the house build differ.** `release.yml` uses preset
  `pro-md` plus `sqlite-tool`; `build.ps1` passes inline `-D` flags and no
  preset. A green house build is not the release build.
- **PROFESSIONAL has no preset, and its package manifest selects exactly
  LEAN's files.** DEV-21 notes that LEAN and PROFESSIONAL also select the same
  component set.
- **`audit-drift.ps1` hashes the development WORKTREE, not development
  HEAD** (`:144`), so an uncommitted edit reads as drift until it is
  committed, and a dirty file can mask a real difference.
- **`rebuild-staging.ps1` prints `git add -A` as the staging next step**
  (`:581`). In staging the whole tree is the overlay, so that is defensible
  there; it is forbidden in development, and the chapter says so to stop the
  habit travelling.
- **Two open items in `PROMOTION_PROCESS.md` section 9:** where `BUILDING.md`
  lives on `main` (9.2) and the purge of `__pycache__` and non-publish files
  (9.4).
- **Staging carries no hooks,** so the tag rules and the change-set gate are
  manual there (section 8).
- **The `MANIFEST.txt` receipt is stale** at the evidence commit.
- **Build-matrix drift.** The SYSBUILD registries are hand-seeded with no
  generator; DEV-21 "Build options and the build matrix" lists the drift
  measured today.
- **The release publish step, the CHANGELOG timing and the ODBC packaging
  steps are not recorded anywhere in the tree;** `PROMOTION_PROCESS.md`
  section 10 marks them "owner to confirm".

## 11. Where to look

- `PROMOTION_PROCESS.md` -- the procedure, including section 10, Release.
- `PROMOTION_CHECKLIST.md` -- the ordered runbook with every command.
- `PROMOTE.manifest` -- the allow-list and its NOT PUBLISHED section.
- `docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md` -- roles, push
  rules and the tag convention.
- `labtalk/ai_portal/PROMOTION_MODEL_SEED_V1.md` -- why staging is
  recoverable and development is the authority.
- `tools/staging/README.md` -- the Gate 5 tools in one page.
- `docs/maintenance/PUBLICATION_SURFACE_RECOVERY_PDLC_LANE_V1.md` -- the
  AIF-092 publication lane.
- `docs/maintenance/X64BASE_BUILD_MATRIX_V1.md` and DEV-21 -- presets, options
  and the build matrix.
- `BUILDING.md` and `docs/manuals/user/install.md` -- the user-facing build
  and install pages.
- `RELEASE_NOTES.md`, `CHANGELOG.md`, `bindings/odbc/RELEASE_NOTES.md`.
- DEV-37 (ODBC driver), DEV-40 (gates).

## 12. Measuring

No count is stated above; each is one command away. Run from the clone root in
64-bit PowerShell 7, with `$py12 = Join-Path (git rev-parse --show-toplevel)
'.venv312\Scripts\python.exe'`.

| Quantity | Command |
| --- | --- |
| Everything in section 9 at once | `pwsh -NoProfile -File docs/manuals/developer/evidence/dev-39/capture_dev39.ps1 -Out <scratch dir>` |
| Projection drift, off-projection, GONE | `pwsh -NoProfile -File tools/staging/audit-drift.ps1 -ReportOnly` |
| What the next overlay would copy | `pwsh tools/staging/rebuild-staging.ps1` (report-only; writes two lists under `tmp\`) |
| Release tags on origin and where they point | `git ls-remote --tags origin "v1*"` |
| Tag type (annotated or lightweight) | `git -C C:\x64base cat-file -t <tag>` |
| Releases, draft and prerelease state, asset digests | `gh release list --repo deraldg/x64base` and `gh release view <tag> --json isDraft,isPrerelease,assets` |
| Files and bytes per product | `& $py12 tools/packaging/build_product_inventory.py --root . --manifest config/package/<p>.manifest --product <P> --output <json>` |
| Version authority | `& $py12 tools/staging/check_version_coherence.py` |
| `MANIFEST.txt` freshness | `& $py12 tools/staging/generate_public_manifest.py --check` |
| Hooks installed in staging | `Get-ChildItem C:\x64base\.git\hooks` |
| Build-matrix drift | `pwsh -NoProfile -File docs/manuals/developer/evidence/dev-39/build_matrix_drift.ps1` |
