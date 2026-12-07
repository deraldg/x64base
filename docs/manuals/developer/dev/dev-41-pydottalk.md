# DEV-41 pydottalk, the Python Binding

```yaml
page_id: DEV-41
title: pydottalk, the Python Binding
status: ACCEPTED
review: ACCEPT
accepted_by: member.derald (2026-12-07)
review_note: "Owner accepted without line review, 2026-12-07; Known-gaps decisions remain open."
anchor: ANCHOR-PYTHON-BINDINGS
last_verified: 2026-12-06
evidence_classes: [SOURCE, MEASURED]
lane: AIF-119
related_lanes: [AIF-181]
```

What `pydottalk` is, how it is built, what Python can call through it, which
tables it can read, how it is tested, and where it is weaker than its own
documents say.

**This chapter was written from the source and from fresh measurements, not
from memory.** Paths and `:line` cites were read out of
`bindings/pydottalk/src/module.cpp`, `bindings/pydottalk/CMakeLists.txt`,
`bindings/pydottalk/CMakePresets.json`, `build_pydottalk.ps1`,
`cmake/AddPydotTalkIfPresent.cmake`, `launch-common.ps1`, the launchers and the
smokes in `bindings/`, as of the commit that carries this chapter. That commit
changes only banner `lane:` lines in those files, so no cited line moves.

The measurements are in `docs/manuals/developer/evidence/dev-41/`, taken on the
Windows host (Windows 11, PowerShell 7.6.5, MSVC 2022, Python 3.12.9) on
2026-12-06 at HEAD `15e414af1`. `capture_dev41.ps1` re-runs the read-only
survey; `capture_dev41_runtime.ps1` re-runs the build and the runtime proof
(section 10). The module was built for this chapter on the owner's approval
(2026-12-07); before that, no module existed in the tree.

## 1. Why this exists

`pydottalk` lets a Python program open a DotTalk++ table and read or write its
records through the same engine code the CLI uses, without driving the CLI.

- **It is a binding, not a shell.** It wraps one engine class,
  `xbase::DbArea`. There is no way to run a DotTalk++ command line through it.
- **It is co-sourced, not copied.** The module compiles the engine's own
  `src/xbase`, `src/memo` and `src/xindex` libraries by adding their directories
  (`bindings/pydottalk/CMakeLists.txt:329-337`); it never restates their source
  lists. So the engine stays the single authority on record layout and every
  `DOTTALK_*` macro. This is the AIF-119 ruling: pydottalk is a separate product
  built from the same sources (`labtalk/registries/projects.yaml`,
  `project.pydottalk`).
- **It is trusted by declaration.** Anyone who can `import pydottalk` can read
  and write any table the process can reach. That is a written ruling, not an
  oversight (`module.cpp:15-38`;
  `docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md`). Shipping the module
  outside this tree, exposing it over a network, or adding command execution
  each needs a new ruling.

## 2. Architecture

```
Python  --import-->  pydottalk.cp312-win_amd64.pyd   (module.cpp + 3 helper TUs)
                         |  statically linked
                         +--> xbase.lib   (DbArea, records, locks)
                         +--> memo.lib    (memo_auto_on_use, MemoStore)
                         +--> xindex.lib  (linked, but nothing referenced)
```

- **One source file defines the module.** `PYBIND11_MODULE(pydottalk, m)` is at
  `module.cpp:224`. Three more translation units ride along because the module
  needs their symbols: `src/cli/order_state.cpp`, `src/common/path_resolver.cpp`
  and `src/common/path_state.cpp` (`CMakeLists.txt:352-366`).
- **The engine is static; there is no DLL search.** `xbase`, `memo` and (when it
  exists) `xindex` are static libraries linked into the `.pyd`
  (`CMakeLists.txt:377-400`). The module loads nothing of the engine at run
  time. What it does need at run time is the Python DLL and the C runtime:
  measured, `dumpbin /dependents` lists `python312.dll`, `MSVCP140.dll`,
  `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll` and the universal CRT, and **no
  `lmdb.dll`** (`build_pydottalk_footprint.console.txt`). That settles the open
  question in the `lean-lmdb-msvc` preset's description: the module references
  no lmdb symbol, so no lmdb DLL has to ship beside it.
- **The index library contributes nothing.** `module.cpp` calls no index, order
  or seek code, so the linker pulls no object from `xindex.lib`
  (`CMakeLists.txt:379-400`; OI-007). The index mode does not change the
  artifact until an index API is added.
- **Opening a table runs the memo layer.** `open()` calls
  `pydottalk_open_with_memo` (`module.cpp:119-128`), which opens the table and
  then `cli_memo::memo_auto_on_use`. For an x64 table that is the step that
  finds, or creates, the `.dtx` memo sidecar (section 5).
- **Paths are plain paths.** `open(path)` makes the path absolute against the
  current directory (`resolve_abs_path`, `module.cpp:88-92`). There is no DATA
  root, no `SET PATH` and no catalog lookup.
- **Locking is the engine's.** Writes go through `DbArea`, which takes the
  record lock itself (`module.cpp:27-33`, citing `src/xbase/dbarea.cpp`). The
  module adds none, so Python, `dottalkpp` and `dottalk_bbsd` share the store as
  three cooperating processes.

## 3. Build

### The ways in

| Route | What it configures | Output |
| --- | --- | --- |
| `.\build_pydottalk.ps1` (the documented entry) | `bindings/pydottalk` as its own CMake project: the three libraries and the module, no CLI, no TUI, no BBS | `build-pydottalk\python\pydottalk.cp312-win_amd64.pyd` |
| `cmake --preset lean-legacy-msvc` (or another preset in `bindings/pydottalk/CMakePresets.json`) | the same standalone project, index mode chosen by the preset | `build-pydottalk/<preset>/python/` |
| `.\build_pydottalk.ps1 -ViaRootBuild`, or the root build with `-DBUILD_PYDOTTALK=ON` | the whole tree; `cmake/AddPydotTalkIfPresent.cmake` adds `bindings/pydottalk` as a subdirectory (root `CMakeLists.txt:480`) | also builds `dottalkpp.exe` |

All `build-*` directories are gitignored (`.gitignore:3`, `/build-*/`).

`bindings/pydottalk/CMakeLists.txt` is written to be both a standalone project
and a subdirectory of the root build. It tells them apart at `:64-68` and, when
standalone, does what the root build would otherwise do for it: emits the
`DOTTALK_*` feature flags as explicit `=1`/`=0` (`:211-253`), sets the MSVC
runtime and `NOMINMAX` (`:268-279`), generates `build_vectors.hpp` from
`config/` (`:295-323`) and turns on position-independent code (`:112`).

### Index mode

`DOTTALK_INDEX_MODE` is `LMDB`, `LEGACY` or `NONE` (`CMakeLists.txt:156-174`).
The presets default to `LEGACY`. **`build_pydottalk.ps1` passes no mode, so it
gets the CMake default, `LMDB`** (measured: `DOTTALK_INDEX_MODE:STRING=LMDB` in
`build-pydottalk\CMakeCache.txt`). Today that makes no difference to the module
(section 2).

### Presets in the root build

Only two root presets turn the binding on, both MSVC: `windows-lean-table` and
`pro-md-labtalk` (`CMakePresets.json`, `BUILD_PYDOTTALK: ON`). The house
default `pro-md` and both WSL presets leave it off. Detail: DEV-21.

### Dependencies

| Need | Where it comes from |
| --- | --- |
| A C++20 compiler | MSVC 2022 on Windows; GCC 11 built it on Linux on 2026-08-17 (`CMakeLists.txt:87-97`) |
| CMake 3.21+ | `CMakeLists.txt:11` |
| Python 3.12 with headers and import library | the vcpkg install's `tools\python3\python.exe`; `build_pydottalk.ps1` resolves it from `$VcpkgRoot` and warns on another version |
| pybind11 | **vcpkg, classic mode**: `vcpkg install pybind11:x64-windows`, found as `pybind11_DIR = <VCPKG_ROOT>/installed/x64-windows/share/pybind11` |
| lmdb | only for `DOTTALK_INDEX_MODE=LMDB`, from the same vcpkg |

**Classic mode, not manifest mode.** The repository root has a `vcpkg.json`, so
`vcpkg install <port>` run from the clone root is refused. The standalone
binding has no manifest of its own, so its configure reads the vcpkg root's
`installed\` tree. Run the install from any other directory
(`vcpkg_pybind11.console.txt` runs it from `%TEMP%`).

**A mis-measurement, corrected.** The first survey for this chapter reported
pybind11 absent from vcpkg. It was present (3.0.1, installed 2025-12-10); the
probe was wrong, because `Get-ChildItem` on a wildcard path with `-Filter`
returned nothing. Ask vcpkg instead: `vcpkg list pybind11`, run outside the
clone root. The wrong line is kept as captured in
`module_build_status.console.txt`, with the correction at the top of
`evidence/dev-41/SURVEY_REPORT.md`; the probe in `capture_dev41.ps1` is fixed.
pybind11 is genuinely absent from `.venv312`, which the build does not use.

### Measured build

`build_pydottalk.console.txt`: configure and build of target `pydottalk`, Visual
Studio 17 2022, Release, exit 0, `Built OK`. Output directory after the build:
`pydottalk.cp312-win_amd64.pyd` (444,928 bytes), `pydottalk.lib`,
`pydottalk.exp`, and copies of `python312.dll` and `zlib1.dll` that vcpkg's
app-local deployment placed beside it. The build changed nothing that
`git status -uall` reports and did not touch the main trees' CMake caches
(`build_pydottalk_footprint.console.txt`).

## 4. The Python API

Measured from the built module with `dir()` and the pybind11 signatures
(`api_runtime.console.txt`); `:line` is `module.cpp`.

### Top level

| Name | Signature | Line |
| --- | --- | --- |
| `version` | `version() -> str`, returns `"pydottalk 0.4.0"` | :228 (string at :64) |
| `ping` | `ping(name='world') -> str` | :229 |
| `list_dbf` | `list_dbf(directory) -> list[str]`, the `.dbf` files in one directory | :230 |
| `HAVE_XBASE` | `True` in every build of this tree | :236 |
| `xbase` | submodule | :238 |
| `Dbf` | alias of `xbase.DbArea` | :355 |

`xbase.MemoKind` is an enum with `NONE`, `FPT`, `DBT` (`:240-244`), exported to
the submodule as well.

### `xbase.DbArea`

One object is one open table. Most methods exist twice, as the engine's
camelCase name and a snake_case twin; the table gives the snake_case one.

| Group | Methods | Lines |
| --- | --- | --- |
| Lifecycle | `DbArea()`, `open(path)`, `close()`, `is_open()` | :247-257 |
| Navigation | `top()`, `bottom()`, `goto_rec(recno)`, `skip(delta)`, `bof()`, `eof()`, `recno()` | :264-268, :323-327 |
| Schema | `fields()` (list of dicts: `name`, `type`, `length`, `decimals`), `field_count()` | :281-283 |
| Read | `get(idx1)`, `get_field(name)`, `read_record()` (dict of the current record), `scan_records(skip_deleted=True)` (list of dicts, whole table), `get_memo_text(name)` | :284, :286-292, :302-320 |
| Write | `set(idx1, value)`, `set_field(name, value)`, `write_current()`, `append_blank()`, `delete_current()`, `is_deleted()` | :260-261, :273-278, :285, :293-301 |
| Facts | `rec_count()`, `rec_length()`, `recordLength()`, `cpr()`, `filename()`, `dbf_dir()`, `dbf_basename()`, `logical_name()`, `name()`, `memo_path()`, `memo_kind()`, `version_byte()`, `table_flags()`, `area_kind()` | :323-352 |

Things to know when calling it:

- **Every value is a string.** `get`, `get_field` and `read_record` return the
  stored text (right-trimmed), not Python numbers or dates. A date reads as
  `'20250220'`, a numeric as `'2.97'`.
- **Field indexes are 1-based** (`get(idx1)`, `set(idx1, ...)`).
- **Most calls report failure by returning `False`, not by raising.**
  `top()`, `skip()`, `write_current()` and the rest return a `bool`. The
  exceptions are `get_field`/`set_field`/`get_memo_text` (raise `KeyError` for
  an unknown field) and `open` (raises if the memo layer fails).
- **x64 memo fields read as text.** For an x64 table's 8-byte memo field,
  `get_field` and `read_record` return the memo's text, looked up through the
  `.dtx` store (`module.cpp:166-183`), not the stored object id.

### What is not there

No index, tag, `SET ORDER`, `SEEK` or `FIND`; no relations; no filters or
scopes; no transactions or `COMMIT`; no way to run a command line. The
binding reads and writes records in physical order and nothing else. These are
listed as later milestones in `bindings/PYDOTTALK_STARTER_README.md`.

### Two `Table` wrappers

There are two small Python wrappers over `Dbf`, and they are not the same
class: `bindings/pydottalk/src/table.py` (`Table`, used by `test_table.py`) and
`bindings/pydottalk_helpers.py:73` (`Table`, a context manager with
`describe()` and `rows()`, used by the smokes). Neither is installed anywhere;
both are imported by path.

## 5. Data and tables

### Which sample tables a clean clone has

The smokes default to `dottalkpp/data/dbf/sandbox/`, and **that directory is
gitignored** (`.gitignore:624`). It exists on a working machine and not on a
clean clone. The tracked student tables are:

| Path | Format | Records | Fields |
| --- | --- | --- | --- |
| `dottalkpp/data/dbf/x32/STUDENTS.dbf` | dBase III, version byte `0x03` | 200 | 9 |
| `dottalkpp/data/dbf/x64/STUDENTS.dbf` (+ tracked `STUDENTS.dtx`) | x64, version byte `0x64` | 200 | 10 (adds `NOTES`, memo) |
| `dottalkpp/data/dbf/x32/STUDENTS64.dbf`, `dbf/vfp/STUDENTS.dbf`, `dbf/x64/Original Vector Name Sizes/STUDENTS.DBF` | not measured here | | |

Counts are measured through the module on the committed blobs
(`read_scratch_copy.console.txt`), and on the tracked x64 table in place
(`read_tracked_tables.console.txt`).

### Opening an x64 table can write (OI-062)

Measured (`read_scratch_copy_nosidecar.console.txt`): opening a scratch copy of
`dbf/x64/STUDENTS.dbf` **without** its `.dtx` beside it created a 4,096-byte
`STUDENTS.dtx`. The memo layer auto-creates a missing sidecar
(`src/memo/memo_auto.cpp:101-102`), and pydottalk runs that layer on every
`open()`. With the sidecar present, the same open changed no byte of either file
(`read_scratch_copy.console.txt`). So an open that looks read-only is read-only
only when the sidecar is already there. Copy `STUDENTS.*`, not just
`STUDENTS.dbf`. This engine behaviour was found by writing this chapter; it is
open as OI-062 and recorded as C15 in
`docs/maintenance/X64BASE_USER_MANUAL_CODEVELOPMENT_ENGINE_GAINS_V1.md`.

### The sandbox naming trap

In the gitignored sandbox, the names say the opposite of the contents:
`students.dbf` has version byte `0x64` (x64, 215 records) and
`students_x64.dbf` has `0x03` (dBase III, 204 records)
(`sample_table_expected.console.txt`). The starter README's
`DOTTALK_X64_DBF = ...students_x64.dbf` therefore points an "x64" smoke at a
dBase III table on this host. Measure the version byte (`version_byte()`), do
not trust the file name.

### A working copy is not the commit

On this host the working copy of `dbf/x32/STUDENTS.dbf` had been edited before
these measurements began (its blob differs from `HEAD`), so its records are not
what a clean clone holds. The capture scripts therefore never read a working
copy of a sample table: they extract the committed blob with
`git show HEAD:<path>` into a scratch directory and open that. The one in-place
open (`read_tracked_tables.console.txt`) is of `dbf/x64/STUDENTS.dbf`, and only
after `git status` shows that directory equal to `HEAD`. Every value in this
chapter is from the committed tables.

## 6. Testing

| What | How it runs | Data | Writes |
| --- | --- | --- | --- |
| `pydottalk_smoke_readonly` | ctest, registered by `CMakeLists.txt:429-440` with `PYDOTTALK_BIN` set to the module's directory | sandbox `STUDENTS.dbf` in place | nothing (measured: sandbox unchanged) |
| `pydottalk_xbase_contract_smoke` | ctest, same registration | a temp copy of sandbox `STUDENTS.dbf` | the temp copy only |
| `bindings/pydottalk_probe_api.py`, `_smoke_x64.py`, `_x64_read_matrix.py` | manual or the runner | sandbox | none |
| the `*_sandbox.py` smokes (write, update, delete, lifecycle, memo, cursor, error contract, field-type matrix) | manual | sandbox, under `PYDT_*` names | **yes**: they create `PYDT_*` tables in the sandbox |
| `bindings/pydottalk/src/test_table.py` | manual | sandbox `STUDENTS.dbf` | none |
| `run-pydottalk.ps1`, `labtalk/aops/run-pydottalk.ps1` | manual | via `bindings/run_pydottalk_smokes.ps1` | as the smokes |
| `pydottalk.ps1` | manual | none, import check only | none |

**Both ctest smokes need the gitignored sandbox**, so on a clean clone they fail
for want of data, not for want of a module.

## 7. Runtime proof

Measured 2026-12-06 on the Windows host, at HEAD `15e414af1`, against the
module built in section 3.

| Check | Result | Evidence |
| --- | --- | --- |
| ctest, both registered smokes | 2 of 2 passed (0.33 s, 0.52 s); the sandbox directory was byte-identical before and after | `ctest_pydottalk.console.txt` |
| Import with only `build-pydottalk\python` on `sys.path` (`python -I`) | `__file__` is the `.pyd`; `version()` = `pydottalk 0.4.0`; `HAVE_XBASE` = `True`; `Dbf is xbase.DbArea` | `import_runtime.console.txt` |
| API | 6 top-level names, 53 `DbArea` methods, signatures as in section 4 | `api_runtime.console.txt` |
| Read `dbf/x32/STUDENTS.dbf` | version `0x03`, 200 records, record length 109, 9 fields `SID N8, LNAME C20, FNAME C15, DOB D8, GENDER C1, MAJOR C4, ENROLL_D D8, GPA N4.2, EMAIL C40`; first three records read; `is_open()` False after `close()` (committed blob, scratch copy) | `read_scratch_copy.console.txt` |
| Read `dbf/x64/STUDENTS.dbf` | version `0x64`, 200 records, record length 117, 10 fields (the 9 above plus `NOTES M8`); first three records read, `NOTES` empty (committed blob with its `.dtx`, and the tracked file in place) | `read_scratch_copy.console.txt`, `read_tracked_tables.console.txt` |
| The tracked `dbf/x64` directory after the in-place open | byte-identical (names, sizes, SHA-256) | `read_tracked_tables.console.txt` |
| The same x64 table with no `.dtx` beside it | the open creates a 4,096-byte `STUDENTS.dtx` (OI-062) | `read_scratch_copy_nosidecar.console.txt` |
| The namespace-package false pass (red) | see section 8, gap 2 | `namespace_false_pass_RED.console.txt` |

**Proven:** build on Windows/MSVC, import, the API surface, and the read path
(open, fields, count, navigate, read, close) on both tracked student tables.
**Not proven here:** any write call, memo reading with real memo content, the
Linux build (measured only on 2026-08-17, `CMakeLists.txt:87-97`), and the
`lean-*` presets.

## 8. Known gaps

1. **The smoke runner is not in git.** `bindings/run_pydottalk_smokes.ps1` is
   untracked and not ignored, yet `run-pydottalk.ps1`,
   `labtalk/aops/run-pydottalk.ps1` and `launch-common.ps1:777` all require it.
   Both launchers fail on a clean clone. `bindings/run_pydottalk_nonmemo_proofs.ps1`
   is in the same state.
2. **A smoke can pass with no module.** `bindings/pydottalk/` has no
   `__init__.py`, and the smokes put `bindings/` on `sys.path`. With no `.pyd`
   on the path, `import pydottalk` succeeds and returns an empty namespace
   package. `bindings/pydottalk_probe_api.py` then prints
   `OK: API probe completed.` and exits 0; `pydottalk_smoke_readonly.py` fails
   with `AttributeError: ... 'version'`, which reads like API drift
   (`namespace_false_pass_RED.console.txt`, `package_tests.console.txt`). When a
   real `.pyd` is anywhere on the path it wins, so the trap shows only when the
   module is missing.
3. **Stale module paths.** The smokes and the untracked runner default
   `PYDOTTALK_BIN` to `build-labtalk\python` (a tree reclaimed 2026-09-17); the
   runner's error text recommends `build.ps1 -WithPyDotTalk`; the two datadict
   helpers in `tools/datadict/catalog/` look only in `build\python`. The build
   writes `build-pydottalk\python`. Only `launch-common.ps1:588`
   (`Resolve-DotTalkPyModuleDir`) checks all three.
4. **Lane labels.** Until this chapter's commit, the binding's banners said
   `lane: AIF-118` (the guards lane). The pydottalk lane is AIF-119. Many smokes
   in `bindings/` still carry an empty `lane:`.
5. **A stale pointer.** Root `CMakeLists.txt:431` cites
   `bindings/pydottalk/CMakeLists.txt:95` for the PIC line, which is at `:112`.
6. **The README lagged the code.** It said `pydottalk 0.3.0`; the module says
   `0.4.0`. It listed memo read and writes as unproven; the module exposes
   both. No committed proof shows memo read or any write green, so the README
   now points here rather than claiming either.
7. **A dead second module.** `src/bindings/pydottalk.cpp` defines another
   `PYBIND11_MODULE(pydottalk)` (`:213`), a CLI-driving `Session`. No build
   compiles it (`src/CMakeLists.txt:162-165` excludes `src/bindings/`) and the
   switch it names, `BUILD_PYDOT_TALK`, exists nowhere.
8. **`pydottalk_api` does not use pydottalk.** `pycrud/pydottalk_api` is a
   FastAPI service over SQLAlchemy and SQLite; it carries the name and never
   imports the module. The anchor row listed it as evidence.
9. **The default data is not shipped**, and the sandbox file names say the
   opposite of the formats (section 5).
10. **Two `Table` classes** with different method sets (section 4).
11. **`build_pydottalk.ps1` ignores the presets.** It configures with the CMake
    default index mode (`LMDB`), not the presets' `LEGACY`, and needs lmdb
    resolvable even though the module uses none of it.
12. **Opening an x64 table without its `.dtx` creates one** (section 5;
    OI-062; C15 in `docs/maintenance/X64BASE_USER_MANUAL_CODEVELOPMENT_ENGINE_GAINS_V1.md`).
13. **`test_table.py` opens `STUDENTS.dbf`** where the sandbox file is
    `students.dbf`: it works only on a case-insensitive file system.
14. **`eof()` never turns true.** `skip(1)` on the last record returns `False`
    and stays there, so an `eof()`-driven loop never ends; loop on the return
    values instead (OI-066; C16; `docs/manuals/user/proofs/user_pydottalk_read_v1.console.txt`).

## 9. Where to look

- `bindings/pydottalk/src/module.cpp` -- the whole API and the trust posture.
- `bindings/pydottalk/CMakeLists.txt` -- the build, each decision argued in
  comments with the measurement that forced it.
- `bindings/pydottalk/CMakePresets.json` -- the `lean-*` presets.
- `build_pydottalk.ps1`, `pydottalk.ps1`, `run-pydottalk.ps1`,
  `launch-common.ps1` (`Resolve-DotTalkPython`, `Resolve-DotTalkPyModuleDir`).
- `bindings/PYDOTTALK_STARTER_README.md` -- the how-to.
- `docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md` -- the trust ruling.
- `docs/maintenance/AIF_119_PYDOTTALK_CO_SOURCED_PRODUCT_LANE_V1.md`,
  `docs/maintenance/PYDOTTALK_SDLC_CHARTER_v0.md`,
  `docs/maintenance/PYDOTTALK_CAPABILITY_REVIEW_AND_CRUD_READINESS_V1.md`.
- `labtalk/registries/projects.yaml`, `project.pydottalk`.
- `coordination/OPEN_ITEMS.md` -- OI-003 (`build.ps1` cannot build the module
  alone), OI-007 (re-measure index mode when an index API lands), OI-062 (an
  open creates a missing `.dtx`).
- DEV-21 (build system).

## 10. Measuring

No count is stated above that cannot be re-measured. Run from the clone root in
64-bit PowerShell 7, with `$py12 = Join-Path (git rev-parse --show-toplevel)
'.venv312\Scripts\python.exe'`.

| Quantity | Command |
| --- | --- |
| Survey, read-only | `pwsh -NoProfile -File docs/manuals/developer/evidence/dev-41/capture_dev41.ps1 -Out <scratch dir>` |
| Build and runtime proof | `pwsh -NoProfile -File docs/manuals/developer/evidence/dev-41/capture_dev41_runtime.ps1 -Out <scratch dir>` (`-Phase build` or `-Phase run` for half) |
| Is a module built | `Get-ChildItem build-pydottalk\python -Filter 'pydottalk*.pyd'` |
| Build it | `.\build_pydottalk.ps1` (writes only `build-pydottalk\`) |
| Import without the namespace trap | `& $py12 -I docs/manuals/developer/evidence/dev-41/pydottalk_runtime_probe.py --module-dir build-pydottalk\python import` |
| The API | the same probe with `api` |
| A table | the same probe with `read <path>` |
| The registered smokes | `ctest --test-dir build-pydottalk -C Release -L pydottalk --output-on-failure` |
| What the module loads | `dumpbin /dependents build-pydottalk\python\pydottalk.cp312-win_amd64.pyd` |

**Rerunning safely.** `capture_dev41.ps1` writes only into its `-Out` folder.
`capture_dev41_runtime.ps1` also writes the vcpkg install (a no-op when
pybind11 is present) and `build-pydottalk\`. It reads the sample tables from
their committed blobs in a scratch directory, never from a working copy, and
opens one tracked table in place (`dbf/x64/STUDENTS.dbf`) only when the scratch
open changed nothing and that directory equals `HEAD`. Do not run the `*_sandbox.py` smokes to measure: they create
tables.
