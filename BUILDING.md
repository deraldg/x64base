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
| `macos-core` | Ninja + Apple clang + vcpkg (macOS) | **LMDB** | none | The shell and the SQL server on a Mac. See `docs/getting-started/MACOS_QUICKSTART.md`. |
| `wsl` | Ninja (Linux) | LMDB | none | Linux/WSL, full manifest. |
| `wsl-lean` | Ninja (Linux) | **LMDB** | none | **The maintained Linux lane.** Installs four vcpkg packages, no Turbo Vision or wxWidgets. |
| `wsl-gui-core` | Ninja (Linux) | LMDB | none | GUI-neutral Linux core. |

**If you just want a working database runtime on Windows, use `pro-md`** -- it is
the fullest build (indexing, the Turbo Vision UI and the house GUI) and is the one
named for day-to-day development.

**The house GUI, the ArcticTalk Workbench (`WORKBENCH` at the prompt), is built
by default on Windows** by `pro-md`, and by `.\build.ps1 -WithWorkbench` (plain
`.\build.ps1` builds the programs only: `dottalkpp`, the SQL server and the BBS
server; owner, 2026-12-24; `-WithTests` adds the test programs, `-All` both). The
CLI sources compile once for both; under `pro-md` building `dottalkpp` builds the
Workbench too, and the build stages it into `dottalkpp\bin` with an
`arctictalk_workbench.stamp` naming the commit it came from. `WORKBENCH` refuses
a copy from another commit (`WORKBENCH STALE` launches anyway). The first build
installs wxWidgets through vcpkg once. `.\build.ps1 -NoWorkbench` leaves
wxWidgets out too.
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

## Build only what you need

House rule (owner, 2026-12-25): a build names its targets with `--target`
whenever possible, so it uses less of the computer. This holds for people, AIs
and scripts.

```powershell
.\build.ps1 -Target dottalkpp                    # the CLI
.\build.ps1 -Target dottalkpp,uidef_form_test    # the CLI and one test program
.\build.ps1 -Target cascade_app                  # one app
```

`-Target` builds the named CMake targets and what they are made from, nothing
else. It takes the build conch, skips the configure step when the tree is
already configured, and rebuilds a running SQL or BBS server safely. On Linux:
`./wslbuild.sh <target>`, or `cmake --build <dir> --target <names>`.

- **Name every program your change reaches.** The others keep their last build.
  A change to code that the servers also compile needs
  `dottalkpp,x64base_sqld,dottalk_bbsd`, which is what plain `.\build.ps1` builds.
- **Name the tests before you run them.** `ctest` runs whatever is on disk, so a
  test you did not build is an old one, and its PASS proves nothing.
- **A full build is still right** for a release, a change to core code that every
  program shares, and a full regression run: `.\build.ps1 -All`. The house apps
  (`cascade_app`, `sap_app`, `house_app`) are not in `-All`; name them. The
  GitHub checks also build everything, because they run every test.
- **A script** that calls `cmake --build` passes `--target`. One that must build
  everything says why in its header (`build_help.ps1` does).

## Build it on Linux or WSL

You need git, a C++ compiler, CMake >= 3.21, Ninja and Python 3, plus the tools
vcpkg uses to fetch and build the packages. On Ubuntu:

```bash
sudo apt-get install -y git build-essential cmake ninja-build python3 \
  curl zip unzip tar pkg-config autoconf autoconf-archive automake libtool
```

You also need a full (not shallow) clone of vcpkg, bootstrapped: `vcpkg.json`
pins a specific vcpkg commit, which has to be in that clone's history. It also
asks for libsodium 1.0.23, which vcpkg added on 2026-12-22, so an older clone
must be updated first (`git -C "$VCPKG_ROOT" pull`; the same on Windows).

**First build in a fresh clone.** Configure once by hand, from the repository
root, then run the wrapper:

```bash
export VCPKG_ROOT="$HOME/vcpkg"    # or wherever your vcpkg checkout is
cmake --preset wsl-lean -DVCPKG_MANIFEST_INSTALL=ON
bash ./wslbuild.sh
```

The first `cmake` line installs four base packages -- libsodium, lmdb,
nlohmann-json and sqlite3. It is needed because the `wsl-lean` preset turns
package installation off to keep repeat configures fast. Without it, configure
stops with `Could not find a package configuration file provided by
"unofficial-lmdb"`, and running the wrapper again then fails with
`loading 'build.ninja': No such file or directory`. The same `cmake` line
repairs a build folder left in that state. Run it again after `vcpkg.json`
changes or if you delete `build-wsl-lean/`.

Turbo Vision and wxWidgets are NOT installed on this lane: `vcpkg.json` declares
them behind the `tv` and `wx` features, and `wsl-lean` requests only `index`.

**After that, use the wrapper.** It is the maintained Linux lane: it builds, it
stages the built binary into `dottalkpp/bin-wsl-lean/`, and it warns you when a
source file is newer than the binary it just staged. It uses `$HOME/vcpkg` when
`VCPKG_ROOT` is not set.

```bash
bash ./wslbuild.sh                      # build dottalkpp, stage it
bash ./wslbuild.sh xbase                # build one target
bash ./wslbuild.sh dottalkpp -r         # build, then run over dottalkpp/data
bash ./wslbuild.sh dottalkpp -t IDXDIFF # build, then REGRESSION RUN IDXDIFF
bash ./wslbuild.sh dottalkpp -a         # build, then REGRESSION ALL
```

The commands start with `bash` because these scripts are not marked executable
in git; in a fresh clone `./wslbuild.sh` stops with `Permission denied`.

To run a binary you already built, without rebuilding:

```bash
bash ./wslrun.sh       # newest staged Linux binary, over dottalkpp/data
bash ./datarun.sh      # same, but re-stages into dottalkpp/bin first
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
