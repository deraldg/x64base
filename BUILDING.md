# Building DotTalk++ / x64base

The front door for building the engine from a fresh clone. It describes the
build presets **that exist in this repository right now**. A prebuilt Windows
x64 zip ships with each GitHub release (see `docs/manuals/user/install.md`,
route A). Build from source to get changes newer than the last release: you
build the runtime yourself, then run the data build.

If a command below fails, that is a bug in this page -- please report it. This
page is meant to describe only what a cold clone actually contains.

## Prerequisites (Windows)

- **Visual Studio 2022** (MSVC v143, "Desktop development with C++").
- **CMake >= 3.21** (the Visual Studio installer can provide it).
- **Python 3 on PATH** (configure requires it: `find_package(Python3
  Interpreter REQUIRED)`).
- **vcpkg** -- clone and bootstrap from https://github.com/microsoft/vcpkg
- **Set the vcpkg environment variable.** The presets reference two names for
  historical reasons; set **both** to your vcpkg checkout so every preset
  resolves:

  ```powershell
  $env:VCPKG_ROOT              = "C:\path\to\vcpkg"
  $env:VCPKG_INSTALLATION_ROOT = "C:\path\to\vcpkg"
  ```

  Dependencies are declared in `vcpkg.json` and restored automatically on the
  first configure (manifest mode).

## Choose a build

Pick the preset that matches what you want. All are defined in
`CMakePresets.json`.

| Preset | Toolchain | Index engine | GUI/TUI | For |
| --- | --- | --- | --- | --- |
| `windows-core` | MSVC + vcpkg | none | none | The simplest Windows build of the core engine. |
| `index-vcpkg` | Ninja + vcpkg | **LMDB** | none | Core plus LMDB indexing. |
| `pro-md` | MSVC + vcpkg (/MD) | **LMDB** | Turbo Vision + house GUI (ArcticTalk Workbench, wx) | Full DotTalk++ development build. |
| `pro-md-labtalk` | MSVC + vcpkg (/MD) | **LMDB** | Turbo Vision + Python | Development build with the pydottalk bindings. |
| `ansi-mt` | MSVC (/MT static) | LMDB | none | ANSI, static runtime, no TV. |
| `core` / `core-vcpkg` | Ninja | none | none | Portable core (system deps via pkg-config / vcpkg). |
| `termux-core` | Ninja + Termux clang (Android, native) | none | none | Android phone/tablet inside Termux. See `docs/getting-started/ANDROID_TERMUX_QUICKSTART.md`. |
| `wsl` | Ninja (Linux) | LMDB | none | Linux/WSL, full manifest. |
| `wsl-lean` | Ninja (Linux) | **LMDB** | none | **The maintained Linux lane.** Installs four vcpkg packages, no Turbo Vision or wxWidgets. |
| `wsl-gui-core` | Ninja (Linux) | LMDB | none | GUI-neutral Linux core. |

**If you just want a working database runtime on Windows, use `pro-md`** -- it is
the fullest build (indexing, the Turbo Vision UI and the house GUI) and is the one
named for day-to-day development.

**The house GUI, the ArcticTalk Workbench (`WORKBENCH` at the prompt), is built
by default on Windows** by `pro-md` and `.\build.ps1` (owner, 2026-12-15). The
CLI sources compile once for both; building `dottalkpp` builds the Workbench
too, and the build stages it into `dottalkpp\bin` with an
`arctictalk_workbench.stamp` naming the commit it came from. `WORKBENCH` refuses
a copy from another commit (`WORKBENCH STALE` launches anyway). The first build
installs wxWidgets through vcpkg once. `.\build.ps1 -NoWorkbench` skips it.
Linux presets leave it off. The older wx GUI, `dottalk_wb` (APPGUI), is frozen
and built only with `.\build.ps1 -WithWx`.

## Build it

```powershell
# Full Windows development build (indexing + TV)
cmake --preset pro-md
cmake --build --preset pro-md-Release --target dottalkpp

# Or the minimal core engine
cmake --preset windows-core
cmake --build --preset windows-core --target dottalkpp
```

DuckDB is optional twice. The `DUCKDB` command is built by default and needs
no DuckDB at build time; `-DDOTTALK_WITH_DUCKDB=OFF` leaves it out. The DuckDB
library is a separate download that the command loads when it is used:
`tools\duckdb\Get-DuckDB.ps1` (see `docs/manuals/user/duckdb.md`).

## Build it on Linux or WSL

Use the wrapper. It is the maintained Linux lane and it does three things a
bare `cmake --preset` does not: it configures `wsl-lean` only on the first run,
it stages the built binary into `dottalkpp/bin-wsl-lean/`, and it warns you when
a source file is newer than the binary it just staged.

```bash
./wslbuild.sh                      # configure if needed, build dottalkpp, stage it
./wslbuild.sh xbase                # build one target
./wslbuild.sh dottalkpp -r         # build, then run over dottalkpp/data
./wslbuild.sh dottalkpp -t IDXDIFF # build, then REGRESSION RUN IDXDIFF
./wslbuild.sh dottalkpp -a         # build, then REGRESSION ALL
```

`VCPKG_ROOT` defaults to `$HOME/vcpkg`; export it if vcpkg lives elsewhere.
The first configure installs four base packages -- libsodium, lmdb,
nlohmann-json and sqlite3. Turbo Vision and wxWidgets are NOT installed on this
lane: `vcpkg.json` declares them behind the `tv` and `wx` features, and
`wsl-lean` requests only `index`.

To run a binary you already built, without rebuilding:

```bash
./wslrun.sh            # newest staged Linux binary, over dottalkpp/data
./datarun.sh           # same, but re-stages into dottalkpp/bin first
```

Both name the binary they chose before running it. If that path is not the tree
you just built, stop -- you are about to read a stale result.

Note: configure-preset names and build-preset names differ -- the build presets
carry a `-Release` suffix (e.g. `pro-md` configures, `pro-md-Release` builds).

## After the build

The sample tables are in the repository, but the x64 LMDB indexes they need
are not. `build_mcc_demo_bases.ps1` rebuilds the sample tables and builds those
indexes (this is self-contained -- it resets, extracts the canonical archive,
and builds all three lanes plus the x64 LMDB indexes):

```powershell
.\dottalkpp\scripts\mcc\build_mcc_demo_bases.ps1
```

It warns before overwriting and waits for you to type `YES`; pass `-Yes` to
skip the prompt. Then run the shell and query:

```powershell
.\datarun.ps1
```
```text
DO X64                    && sets the DBF, INDEXES and LMDB paths to the x64 lane
WORKSPACE OPEN DBF CDX    && opens every x64 table with its CDX index set (LMDB-backed)
SELECT STUDENTS
SET ORDER TO TAG LNAME
SMARTLIST 10
```

`DO X64` first: the default DBF path is `data\dbf`, not a lane. `DO X64` points
DBF/INDEXES/LMDB at the x64 lane (`DO X32` and `DO VFP` select the other
flavors). `WORKSPACE OPEN DBF CDX` then opens every table in that lane with its
CDX index set, whose tags are LMDB subindexes, and `SELECT STUDENTS` makes
STUDENTS current. Record 1 by `LNAME` should read `Anderson`.

WORKSPACE also restores saved work: `WORKSPACE LOAD <name>` reopens a saved
set of tables, indexes and relations. For example, after
`DO systems/cascade_erp/scripts/cascade_erp.dts`, `WORKSPACE LOAD cascade_all`
restores all 43 Cascade ERP tables and their 58 relations.

Notes:
- `datarun.ps1` copies the freshly-built `dottalkpp.exe` (and its runtime DLLs)
  from your build output into `dottalkpp\bin` automatically -- you don't stage it
  by hand. This currently expects a **`pro-md`** build (`build\src\Release`).
- On x64, ordered reads are LMDB-backed, so the `SET ORDER` above needs the
  LMDB envs that `build_mcc_demo_bases.ps1` builds. The `.cnx`/`.cdx` shipped in
  the repo let you open and read, but ordered x64 access requires that databuild.

Full walkthrough: `dottalkpp/data/scripts/mcc/README.md`.

## Editions

**Corrected 2026-08-17.** This section previously said the edition system was
"not on the public repository yet" and told readers not to expect
`DOTTALK_PRODUCT` or `windows-lean-*` presets in this clone. That is wrong, and
was wrong on `main` as well: `origin/main`'s `CMakePresets.json` carries 28
occurrences of those names, including the `windows-lean-table` and
`windows-lean-lmdb` presets. The page was telling readers that features present
in their own checkout were absent.

Both axes are live and are **independent** of each other:

- **Products** (`DOTTALK_PRODUCT`): `LEAN`, `PROFESSIONAL`, `EDUCATIONAL`,
  `DEVELOPMENT`. Default `DEVELOPMENT`.
- **Index modes** (`DOTTALK_INDEX_MODE`): `NONE`, `LEGACY`, `LMDB`.

`LEAN` does not mean engine-only and does not mean no-index. Note also that the
default index mode is **`LEGACY`, not `NONE`**: passing `-DDOTTALK_WITH_INDEX=OFF`
disables only the LMDB backend and leaves the house index in place.

**Full reference:** [DEV-21 Build System](https://github.com/deraldg/x64base/blob/development/docs/manuals/developer/dev/dev-21-build-system.md)
on the `development` branch (the developer manual is not published on `main`)
documents every target, option, preset, entry-point script and platform
status, with the measured landmines.

Design and proof records for the edition work:

- `docs/maintenance/XBASE_XINDEX_BUILD_PROOF_MATRIX_V1.md`
- `docs/maintenance/XBASE_OPTIONAL_INDEX_ARCHITECTURE_DECISION_V1.md`
- `docs/maintenance/X64BASE_ENGINE_EDITION_SEPARATION_PLAN_V1.md`

Still outstanding: a cold-clone build certification for the edition matrix. The
presets exist and are used daily; what has NOT been demonstrated is a fresh
clone building each product/index combination from scratch on a clean machine.

## License

Dual-licensed: **GPL-3.0-only** (`LICENSE`), or a separate commercial license
for closed or proprietary use. Terms and rationale: `LICENSING.md` and
<https://x64base.com/licensing/>.
