# dev-41 pydottalk -- survey report (review-needed, uncommitted)

> **CORRECTION 2026-12-06 (same session, before the build).** Section 4 below
> says pybind11 was absent from the vcpkg install. That was a probe error, not a
> fact: `Get-ChildItem (Join-Path $env:VCPKG_ROOT "installed\*\share") -Filter
> "pybind11*"` returns 0 even when the directory exists (a wildcard path plus
> `-Filter`). `vcpkg list pybind11` shows `pybind11:x64-windows 3.0.1`, installed
> 2025-12-10 (`vcpkg_pybind11.console.txt`), so the approved install was a no-op.
> `module_build_status.console.txt` keeps the wrong line as captured; the probe in
> `capture_dev41.ps1` is fixed. pybind11 IS absent from `.venv312` (pip), which
> the build does not use. The build and runtime proof that followed are in the
> chapter, `docs/manuals/developer/dev/dev-41-pydottalk.md` section 7.

Captured 2026-12-06 on the Windows host, PowerShell 7.6.5, HEAD `15e414af1`
(= origin/development). Read-only: nothing built, configured, installed,
staged or committed. Re-run: `pwsh -NoProfile -File docs/manuals/developer/evidence/dev-41/capture_dev41.ps1`.

## 1. Commit check

`head_and_remote.console.txt`: HEAD, origin/development and `ls-remote` all
`15e414af1104d21a05a4900c63b9f35b862e4648`, branch `development`.

## 2. Inventory (line counts are exact, `ReadAllLines`)

| path | lines | banner | role / entry | invoked by |
|---|---|---|---|---|
| `bindings/pydottalk/CMakeLists.txt` | 449 | yes (lane AIF-118) | standalone OR subdirectory build; `pybind11_add_module` at :369; PIC at :112; 2 ctest smokes :429-440 | `build_pydottalk.ps1`, `cmake/AddPydotTalkIfPresent.cmake` |
| `bindings/pydottalk/CMakePresets.json` | 101 | no (JSON) | lean-legacy (default), lean-lmdb, lean-none, lean-legacy-msvc, lean-lmdb-msvc; binaryDir `build-pydottalk/<preset>` | `cmake --preset` |
| `bindings/pydottalk/src/module.cpp` | 357 | yes, `status: supported`, contract PYTHON_BINDING_TRUST_CONTRACT_V1 | the module; version string `pydottalk 0.4.0` at :64 | compiled by the above |
| `bindings/pydottalk/src/table.py` | 153 | yes | `Table` wrapper over `pydottalk.Dbf` | `test_table.py` |
| `bindings/pydottalk/src/test_table.py` | 32 | yes | manual read smoke, `dottalkpp/data/dbf/sandbox/STUDENTS.dbf` | manual |
| `bindings/pydottalk_helpers.py` | 207 | yes | a SECOND `Table` class (:73) used by the smokes | smokes |
| `bindings/pydottalk_smoke_readonly.py` | 102 | yes | ctest `pydottalk_smoke_readonly` | ctest, runner |
| `bindings/pydottalk_xbase_contract_smoke.py` | 160 | yes | ctest `pydottalk_xbase_contract_smoke` (copies STUDENTS.dbf to a temp dir) | ctest |
| `bindings/pydottalk_probe_api.py`, `_smoke_x64.py`, `_x64_read_matrix.py`, `_smoke.py`, `_cursor_matrix_sandbox.py`, `_error_contract_sandbox.py`, `_fixed_field_type_matrix_sandbox.py`, `_append_update_delete_lifecycle_sandbox.py`, `_smoke_write/update/delete_sandbox.py`, `_smoke_memo_read/legacy_read/legacy_mutation_sandbox.py`, `_diag_memo_legacy_write_sandbox.py`, `_nonmemo_common.py` | 51-325 | all yes | probes and sandbox write smokes | runners / manual |
| `bindings/PYDOTTALK_STARTER_README.md` | 114 | no | the only how-to | -- |
| `build_pydottalk.ps1` | 225 | yes (lane AIF-118) | lean build; `-ViaRootBuild`, `-Clean`; output `build-pydottalk\python` | manual |
| `cmake/AddPydotTalkIfPresent.cmake` | 30 | **no** | root `-DBUILD_PYDOTTALK=ON` hook (CMakeLists.txt:480) | root build |
| `pydottalk.ps1` | 34 | **no** | import check launcher | manual |
| `run-pydottalk.ps1` | 46 | **no** | smoke launcher -> `bindings/run_pydottalk_smokes.ps1` | manual; projects.yaml launcher |
| `labtalk/aops/run-pydottalk.ps1` | 10 | **no** | same, via `labtalk/aops/launch-common.ps1:186` | manual |
| `tools/run_pydottalk_smoke.ps1` | 171 | yes | smoke runner (separate) | manual |
| `bindings/run_pydottalk_smokes.ps1` | 2808 B | n/a | **UNTRACKED, not ignored** -- yet both `run-pydottalk.ps1` launchers and `launch-common.ps1:777` require it | launchers |
| `bindings/run_pydottalk_nonmemo_proofs.ps1` | 2033 B | n/a | **UNTRACKED, not ignored**; cited by `AUTOLOG_PYDOTTALK_NONMEMO_PROOF_SUITE_v1_2026-05-11.md` | manual |
| `src/bindings/pydottalk.cpp` | 230 | yes, but empty `owns:` and `lane:` | an OLDER, CLI-backed `PYBIND11_MODULE(pydottalk)` (:213); its build switch `BUILD_PYDOT_TALK` exists nowhere; `src/CMakeLists.txt:162-165` excludes `src/bindings/` | nothing |
| `pycrud/pydottalk_api/**` (10 files) | 2-159 | **no** | FastAPI over SQLAlchemy/SQLite; **never imports pydottalk** (only the name, `app/main.py:9,49`) | `setup.ps1`, `run.ps1` |
| `tools/datadict/catalog/pydottalk_readonly_datadict_helper.py`, `pydottalk_runtime_readback.py` | 337, 384 | **no** | datadict consumers (DD-043, DD-062) | manual |

Exported API (module.cpp, static listing in `api_listing_static.console.txt`):
top level `version()` :228, `ping(name="world")` :229, `list_dbf(directory)` :230,
`HAVE_XBASE` :236, alias `Dbf` = `xbase.DbArea` :355; submodule `xbase` :238 with
enum `MemoKind` {NONE, FPT, DBT} :240 and class `DbArea` :246 -- open/close
(open runs `memo_auto_on_use`, :119-128), is_open, is_deleted, goto_rec, top,
bottom, skip, read_current, write_current, append_blank, delete_current, fields,
field_count, get/set (1-based), get_field/set_field (by name, :286/:293),
get_memo_text (:302), read_record, scan_records(skip_deleted=True), recno,
rec_count, bof, eof, rec_length, recordLength, cpr, filename, dbf_dir,
dbf_basename, logical_name, name, memo_path, memo_kind, version_byte,
table_flags, area_kind. Most have camelCase and snake_case twins. No index,
order, seek, relation or command-shell entry points.

How it finds things: no DLL search of its own -- xbase/memo/xindex are linked
static into the `.pyd` (CMakeLists :377-400). Python finds the `.pyd` by
`PYTHONPATH`/`PYDOTTALK_BIN`; `launch-common.ps1:588` resolves newest of
`build-pydottalk\python`, `build-labtalk\python`, `build\python`. Tables are
opened by path (`resolve_abs_path`, cwd-relative); there is no DATA root concept.

## 3. Existing docs (one line each)

- Anchor (`manual_generation_anchor_map_v1.csv:35`): `ANCHOR-PYTHON-BINDINGS,spine,binding_surface,...,bindings/pydottalk/; pycrud/; build_pydottalk.ps1; bindings/PYDOTTALK_STARTER_README.md,"Python Integration; pydottalk, pydottalk_api, pycrud; Using x64base from Python",developer; developer; user,chapter; section; chapter,observed,Separate proven binding calls from development possibilities; ... Write dev-41 and the user page (2026-12-06).`
- `PYDOTTALK_STARTER_README.md`: says `pydottalk 0.3.0` (code: 0.4.0); lists memo read and writes as unproven (code exposes `get_memo_text`, write calls, and sandbox write smokes exist); names a user-profile path (redact if quoted).
- `docs/manuals/developer/dev/dev-21-build-system.md:32,90,138-200`: build matrix, `:369` citation correct; "no preset builds pydottalk on Linux".
- `BUILDING.md:41`: `pro-md-labtalk` = development build with pydottalk.
- `AI_README.md:400,718`: routing row and `.\run-pydottalk.ps1`.
- `labtalk/registries/projects.yaml:374`: `project.pydottalk`, status active_beta, lanes python_api/lean_build/crud/packaging/index_api.
- `docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md` + `CONTRACT_REGISTRY_V1.md:67`.
- Lane: **AIF-119** (intake row 187, charter `docs/maintenance/AIF_119_PYDOTTALK_CO_SOURCED_PRODUCT_LANE_V1.md`), SDLC charter `PYDOTTALK_SDLC_CHARTER_v0.md`, CRUD review `PYDOTTALK_CAPABILITY_REVIEW_AND_CRUD_READINESS_V1.md`.
- Open items: OI-003 (build.ps1 cannot build module alone), OI-007 (re-measure index mode when an index API lands).
- No user-manual page exists (`docs/manuals/user/` has none); no dev-41 file yet.

## 4. Evidence and one-line results

| file | result |
|---|---|
| `head_and_remote` | PASS, 15e414af1 everywhere |
| `inventory` | 2 runners untracked-not-ignored; `src/bindings/pydottalk.cpp` built by nothing; pydottalk_api never imports pydottalk |
| `module_build_status` | **no module in the tree** (0 `.pyd`/`.so`; no build-pydottalk/build-labtalk/build\python); both caches `BUILD_PYDOTTALK=OFF`; resolver returns empty; **pybind11 absent** from `.venv312` and from VCPKG_ROOT\installed; only 2025 cp313 `.pyd` files exist OUTSIDE the tree (not HEAD, not used) |
| `import_smoke` | `import pydottalk` -> ModuleNotFoundError; `pydottalk.ps1` refuses cleanly ("Build it first"). **Trap:** with `bindings/` on sys.path, `bindings/pydottalk/` (no `__init__.py`) imports as an EMPTY NAMESPACE PACKAGE |
| `package_tests` | `test_table.py` ModuleNotFoundError; `pydottalk_smoke_readonly.py` imports the namespace package and dies on `version` AttributeError; **`pydottalk_probe_api.py` prints "OK: API probe completed." exit 0 with no module** (a guard that cannot fail); `run-pydottalk.ps1` fails pointing at `build-labtalk\python` and advising `build.ps1 -WithPyDotTalk`; 23 untracked `PYDT_*` residue tables from 2026-05 smokes sit in the sandbox |
| `api_listing_static` | static `.def` listing with lines (dir() impossible without a module) |
| `sample_table_expected` | header-only baseline: sandbox dir is gitignored (.gitignore:624) so the smokes' default data is NOT in a clean clone; tracked alternatives `dbf/x32/STUDENTS.dbf` (0x03, 200 recs, 9 fields) and `dbf/x64/STUDENTS.dbf` (0x64, 200 recs); sandbox `students.dbf` is 0x64 while `students_x64.dbf` is 0x03 (names inverted vs content) |
| `docs_and_anchor` | anchor row, doc mentions, lane mismatch, stale :95 citation |

## 5. Gaps and contradictions

1. Banners on module.cpp, both CMake files, build_pydottalk.ps1 and every smoke say `lane: AIF-118`; AIF-118 is the guards lane, the pydottalk lane is **AIF-119**.
2. `CMakeLists.txt:431` cites `bindings/pydottalk/CMakeLists.txt:95` for the PIC line; it is at **:112**.
3. README version 0.3.0 vs code 0.4.0; README "unproven" list is stale.
4. Smokes and the untracked runner default `PYDOTTALK_BIN` to `build-labtalk/python` (reclaimed 2026-09-17); the build writes `build-pydottalk/python`. Runner's error text names the heavy build, not `build_pydottalk.ps1`.
5. Runners required by tracked launchers are not tracked -> broken on any clean clone.
6. Namespace-package shadowing makes failures look like API drift, and `probe_api` passes with no module.
7. Two `Table` classes (bindings/pydottalk/src/table.py vs pydottalk_helpers.py) with different method sets.
8. `src/bindings/pydottalk.cpp`: dead second definition of the same module name, build flag nonexistent.
9. Anchor evidence_paths and manual_targets name `pycrud/` and `pydottalk_api`, which do not use the binding.
10. `test_table.py` uses `STUDENTS.dbf` against an on-disk `students.dbf`: Windows-only by case.
11. Unbannered files the chapter will cite: `cmake/AddPydotTalkIfPresent.cmake`, `pydottalk.ps1`, `run-pydottalk.ps1`, `labtalk/aops/run-pydottalk.ps1`, `bindings/PYDOTTALK_STARTER_README.md`, `pycrud/pydottalk_api/*`, the two datadict helpers.

## 6. Proposed (not done) to get runtime evidence

`.\build_pydottalk.ps1` (lean-legacy equivalent) needs pybind11 first:
`vcpkg install pybind11:x64-windows` writes into `<USERPROFILE>\vcpkg\installed`
(or `pip install pybind11` into a throwaway venv). The build then writes only
`build-pydottalk\` (gitignored via `/build-*/`). After it: import + `version()`,
`ctest --test-dir build-pydottalk -C Release` (the contract smoke works on a temp
copy), a read-only open of `dottalkpp/data/dbf/x32/STUDENTS.dbf` expecting 200
records / 9 fields, and a `dir()` dump to replace the static listing.

## 7. User page feasibility

Not yet. Nothing about the binding is runtime-proven at HEAD on this host: no
module, no build prerequisite. A user page now could only describe build steps
and a source-derived API, which is the "development possibilities" side the
anchor says to keep separate. Feasible right after the build in section 6:
the read path (open, fields, count, iterate, close) on a tracked table is small
and would be proven by that one run. Write paths should stay out of the user
page until the trust contract's "shipping outside this tree" ruling exists.
