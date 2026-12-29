# x64base Build Matrix V1

Status: proposal (owner decisions open in section 8)
Measured: 2026-12-05 against D:\code\ccode at b5320f4ed (WM-3c), read-only. No build was run.
Registries: `dottalkpp/data/metadata/SYSBUILDOPT.dbf` and `SYSBUILDMX.dbf` (x64, tracked like
SYSCMD.dbf; their .cdx and LMDB files are rebuilt by the seed and stay untracked), seeded by
`dottalkpp/data/scripts/metadata/SYSBUILD_SEED_v1.dts` from the two `*_IMPORT_v1.csv` files beside it.

## 1. Why this exists

The tree has grown several independent ways to build itself: 14 CMake presets, `build.ps1`
switches, three GitHub workflows, a WSL script, and two separate CMake projects for the ODBC
driver. Each answers "how do I build" for one person on one day. None answers "which
combinations are we promising work, and what proves it". Commit 23f760c7a (CTest builds the
ODBC driver from the same commit) closed one gap of this kind. This document finds the rest.

## 2. Dogfooding: the inventory is two x64 tables

The inventory lives where the tree keeps its other system registries (SYSCMD, SYSFUNC,
SYSHELP): x64 tables in `dottalkpp/data/metadata`, seeded from tracked CSVs by a DotScript.
The CSV is the reviewable, diffable source. The table is what DotTalk++ and SQLsel query.
This document explains the design and the decisions; the rows live in the tables.

| Table | One row per | Key columns |
|---|---|---|
| SYSBUILDOPT (70 rows) | build switch, cache variable, compile macro, build vector, source probe, platform macro | OPT_ID, KIND, SCOPE, DEFLT, CHOICES, SET_BY, EFFECT, SRC_USES, STATE, COVERED, NOTE |
| SYSBUILDMX (42 rows in the CSV since 2026-12-29; the tracked .dbf holds the first 39 until the seed is run again) | build combination | MX_ID, OS, COMPILER, ARCH, CONFIG, PRESET, INDEX_MODE, PRODUCT, PROFILE, TV, GUI, WX, PYDT, ODBC, TIER, RUNS_ON, STATE, EVIDENCE |

STATE values. SYSBUILDOPT: `live` (a real choice that reaches code), `derived` (computed from
another switch), `forced` (a user `-D` is overwritten), `inert` (defined but nothing reads it),
`probe` (a `__has_include` test inside a .cpp), `local` (header default no build sets).
SYSBUILDMX: `running` (a build dir or gate exists and is used), `configured` (a workflow
exists; run status not checked from here), `unrun` (preset with no runner), `dead` (never
built anywhere), `proposed` (section 6).

SRC_USES counts `#if`/`#ifdef` lines in tracked src, include, bindings, gui and tools files.

Queries (run inside DotTalk++ after seeding):

```
USE SYSBUILDOPT
LIST OPT_ID, NOTE FOR STATE = "inert"
SQLSEL SELECT OPT_ID,SRC_USES,COVERED FROM SYSBUILDOPT WHERE KIND = "option"
SQLSEL SELECT MX_ID,PRESET,RUNS_ON FROM SYSBUILDMX WHERE TIER = "push"
SQLSEL SELECT MX_ID,EVIDENCE FROM SYSBUILDMX WHERE STATE = "dead"
```

## 3. The switches, by layer

**Product layer (authoritative, root CMakeLists.txt).** `DOTTALK_INDEX_MODE`
(NONE, LEGACY, LMDB) and `DOTTALK_PRODUCT` (LEAN, PROFESSIONAL, EDUCATIONAL, DEVELOPMENT) are
the real selectors. They derive `DOTTALK_HAS_XINDEX` (79 source reads, the most-read build
macro), `DOTTALK_WITH_INDEX` (21), and the `DOTTALK_COMPONENT_*` macros. `DOTTALK_PROFILE`
(DEV, PROD) sets the defaults for `DOTTALK_EXTRA_DIAGNOSTICS` (9 reads).

**Feature layer.** `DOTTALK_WITH_TV` (real gate is whether tvision is found, which defines
`DOTTALK_TV_AVAILABLE`, 38 reads), `DOTTALK_WITH_GUI`, `DOTTALK_WITH_WX`, `BUILD_PYDOTTALK`,
`DOTTALK_WITH_RELATIONS`, `DOTTALK_BUILD_BBSD`, plus seven OFF-by-default tool and probe
targets.

**Capacity layer.** The 14 build vectors in `config/build_vectors.cmake` (AIF-044), shared by
the CLI and the ODBC driver through the generated `build_vectors.hpp`. Every build uses the
defaults; no combination varies them.

**Toolchain layer.** Generator and arch (VS 2022 x64 or Ninja), `CMAKE_BUILD_TYPE`,
`CMAKE_MSVC_RUNTIME_LIBRARY` (/MD or /MT), `VCPKG_MANIFEST_FEATURES`, `BUILD_TESTING`.

**ODBC driver layer (bindings/odbc, its own CMake project).** Hard-codes
`DOTTALK_HAS_XINDEX=0`, `DOTTALK_WITH_INDEX=0`, all `DOTTALK_COMPONENT_*=0`, and
`SQLSEL_CORE_ONLY=1` on `sqlsel_native` (25 reads). Refuses anything but Windows x64.
`tools/odbc_inspect` repeats the same definitions.

**ODBC driver flavors (owner 2026-12-05, after WM-12).** The driver has two permanent
flavors from one source, chosen by the cache variable `X64BASE_ODBC_FLAVOR` in
`bindings/odbc/CMakeLists.txt`, which also holds `X64BASE_ODBC_VERSION`: `nolmdb` (file-backed
indexes only -- CNX, INX, native CDX -- and no LMDB linked; first released as 0.2.0) and
`lmdb` (WM-14, first released as 0.3.0: vcpkg manifest feature `lmdb` from `bindings/odbc/vcpkg.json`, triplet `x64-windows-static-md`, LMDB linked in statically, DLL `x64base_odbc_lmdb.dll`). Both stay built: a
driver that never touches LMDB is a supported product, not a stage. The flavor is visible in
`SQL_DRIVER_VER` (`00.03.0000 nolmdb`, `00.03.0000 lmdb`) and the DLL's file version. The inspection harness builds either (`Invoke-OdbcInspection.ps1 -Flavor lmdb` uses `build-odbc-inspect-lmdb`). Correction to the paragraph
above, measured 2026-12-06: since WM-8b the driver defines `DOTTALK_HAS_XINDEX=1` (the
file-backed providers), not 0; `DOTTALK_WITH_INDEX=0` is what keeps LMDB out.

**Source-local layer.** Six `HAVE_*` probes (`HAVE_RELATIONS`, `HAVE_PATHS`, `HAVE_SETPATH`,
`HAVE_CNX`, `HAVE_TABLE`, `HAVE_ORDER_ITERATOR`) set by `__has_include` inside .cpp files, and
two header defaults (`DOTTALK_ENABLE_VT_OUTPUT`=0, `DOTTALK_FOXPRO_PALETTE`=1).

**Front doors.** `build.ps1` (-Config, -UseNinja, -NoIndex, -NoTV, -NoGui/-WithGui, -WithWx,
-WithPyDotTalk, -NoTests), `CMakePresets.json` (14 configure presets), `wslbuild.sh`
(wsl-lean), `tools/staging/dual_build_check.ps1` (Windows + WSL, Derald's last gate before
push), and three workflows: `ci.yml`, `build-windows.yml`, `release.yml`
(a fourth since 2026-12-29, `build-macos.yml`).

## 4. What is actually built today

| Combination | Where | Index / Product / Profile | Notes |
|---|---|---|---|
| CI_WIN_CORE | ci.yml, push and PR to main | NONE / LEAN / PROD, Ninja | run status not checked from here |
| CI_LINUX_CORE | ci.yml | NONE / LEAN / PROD, GCC | run status not checked |
| CI_WIN_MSVC | build-windows.yml | LMDB / DEVELOPMENT / DEV, TV | inline -D flags, not a preset |
| CI_MACOS_CORE | build-macos.yml | LMDB / LEAN / DEV | preset `macos-core`; reports only |
| REL_WIN_PROMD | release.yml on tag | LMDB / DEVELOPMENT / DEV, TV, sqlite | the shipped beta |
| LOCAL_WIN_DEV | Grimwood `build` | LMDB / DEVELOPMENT / DEV, TV, GUI | CMakeCache 2026-12-04 |
| LOCAL_WSL_LEAN | wslbuild.sh via dual_build_check | LMDB / DEVELOPMENT / DEV | manual last gate |
| LOCAL_ODBC_* | build-odbc-spike, build-odbc-inspect, build-odbc-inspect-lmdb, and CTest | nolmdb: LEGACY (file-backed) / LEAN; lmdb: LMDB static | Windows x64, both flavors |

The prepush gate builds nothing; it classifies paths and runs house checks. Every automated
build is Release and x64.

## 5. Findings: dead, inert and misleading combinations

Each finding is measured from the files unless marked **predicted**.

1. **`build.ps1 -NoIndex` is ignored on an existing build dir.** build.ps1 passes only
   `DOTTALK_WITH_INDEX`. CMake derives `DOTTALK_INDEX_MODE` from it only when INDEX_MODE is
   empty, which is true only on first configure; afterwards the cached INDEX_MODE wins and
   WITH_INDEX is FORCE-overwritten to match. build.ps1 wipes the dir for generator, WSL-path
   and pydottalk mismatches but not for an index change. Same for PRODUCT: build.ps1 never
   passes it, so every build.ps1 build is DEVELOPMENT.
2. **FIXED in bad7001b0: the ODBC CTest gate under Ninja.** As committed in 23f760c7a,
   `odbc_driver_build_and_test` passed `--build-generator-platform x64` with the parent
   generator, which CMake rejects for Ninja (ci.yml's Windows `core-vcpkg` job). bad7001b0
   (WM-3d) passes the platform only to Visual Studio generators. The CI run itself is still
   unconfirmed.
3. **Four inert switches.** `DOTTALK_WITH_EDUCATION` (FORCE-set, no readers),
   `DOTTALK_MAX_AREA` (superseded by build vector `DOTTALK_MAX_AREAS`; build_vectors.cmake
   already says so), `DOTTALK_COMPONENT_EDU_ESSENTIALS` and `DOTTALK_XEXPR_AVAILABLE` (defined
   on every target, read nowhere). `DOTTALK_PROFILE_DEV/PROD` macros are also read nowhere.
4. **Two forced options.** `DOTTALK_WITH_DEV` and `DOTTALK_WITH_INDEX` are declared as
   `option()` but overwritten with FORCE, so `-D` on them silently does nothing. WITH_DEV is
   also declared a second time in src/CMakeLists.txt.
5. **`defined()` tests on a 0/1 macro.** `include/test.h`, `include/palette_test.h`,
   `src/pch/pch.h` and the `src/tv` files test `defined(DOTTALK_TV_AVAILABLE)`, which is always
   true because CMake always defines it as 0 or 1. Harmless today only because those files are
   compiled only when TV is on (pch.h is not wired at all). Gold practice: always-defined 0/1
   macros, tested with `#if X`, with `-Wundef` (GCC/Clang) and C4668 (MSVC) turned on so an
   undefined macro is an error rather than a silent 0.
6. **The ODBC driver leaves macros undefined.** It does not define `DOTTALK_WITH_DEV`,
   `DOTTALK_WITH_RELATIONS` or `DOTTALK_EXTRA_DIAGNOSTICS`, so any engine file it compiles
   that tests them reads 0 silently. That is probably the intent; finding 5's warning flags
   would make it explicit.
7. **Values never built.** `INDEX_MODE=LEGACY` is the CMake default yet no preset, script or
   CI selects it. `PRODUCT=PROFESSIONAL` has no preset. `DOTTALK_WITH_RELATIONS=OFF` was never
   built (and only gates one block; the real relation gate is the `HAVE_RELATIONS` probe).
8. **Dead probe branches.** The `HAVE_*` = 0 branches cannot compile in-tree because the
   probed headers always exist. That is dead code in 7 command files.
9. **Platforms and configs never built.** No Debug build anywhere automated. No x86 (ODBC-X86
   open; the ODBC CMake refuses x86). No macOS, yet 16 `__APPLE__` branches (built since
   2026-12-29: `CI_MACOS_CORE`). No sanitizers,
   and `MEMORYCHECK_COMMAND` is deliberately empty. wx GUI and pydottalk have no automated
   build.
10. **Eleven presets have no runner** (windows-core, windows-lean-table, windows-lean-lmdb,
    windows-educational-lmdb, windows-development-lmdb, index-vcpkg, pro-md-labtalk, ansi-mt,
    wsl-gui-core, core, and the superseded `wsl`). A preset nobody builds rots silently.
11. **The release artifact ships the DEV profile** (pro-md: PROFILE=DEV, PRODUCT=DEVELOPMENT,
    EXTRA_DIAGNOSTICS=ON). That may be deliberate for a beta; it is worth a ruling before 1.2
    final.

## 6. Proposed matrix (industry practice)

The common shape in mature C++ projects is a tiered matrix:
a small required set on every push, a wider scheduled set that catches slow rot, and a
release set that must be green on the exact commit being tagged. Presets are the only entry
point, so a CI job, a developer and a script all mean the same thing by a name.

| Tier | When | Combinations | Purpose |
|---|---|---|---|
| P1 push | every push and PR to main, required | Win MSVC windows-development-lmdb + ODBC gate; Win core-vcpkg (NONE/LEAN/PROD); Linux core-vcpkg; Linux wsl-lean (LMDB) | Every shipped engine shape builds and passes ctest; ODBC driver never drifts |
| P2 nightly | GitHub schedule (cron), report to board.worklog | Win Debug; Linux Clang ASan+UBSan; Win wx GUI; product sweep LEAN/EDUCATIONAL/PROFESSIONAL build-only; pydottalk; wsl-gui-core | Catches what Release-only and one-product builds hide |
| P3 release | tag | pro-md + sqlite-tool, plus P1 and P2 green on that commit | Ship only what the matrix has proven |
| P4 weekly / on demand | cron weekly or workflow_dispatch | clang-cl (second compiler); x86 ODBC only if ruled in | Conformance and optional ports |

Local gates stay as they are: Derald's dual_build_check (Windows + WSL) remains the last gate
before push, and is the same pair as two of the P1 rows, so local green predicts CI green.

Cost: P1 is four jobs, about what CI already runs. P2 runs once a night on GitHub's runners
and needs no machine time on Grimwood. The new presets are a few lines each in
CMakePresets.json. Nothing here is platinum.

## 7. Keeping it current (phase 2)

Following the house rule from generate_syscmd.py (derive, do not type):

1. A generator script (planned, not yet written; it would sit beside
   generate_syscmd.py's pattern) derives SYSBUILDOPT rows from `option()` and
   `CACHE` lines in every CMakeLists.txt and `config/build_vectors.cmake`, and SRC_USES from
   the source `#if` sweep. Only EFFECT, COVERED and NOTE stay declared. It also derives one
   SYSBUILDMX row per preset and per workflow job.
2. A prepush sub-gate fails when a CMake switch or preset has no row, or a row names a switch
   that no longer exists. That is the same pattern as the contract-drift and
   AI-orthogonality gates.
3. The nightly P2 job writes back each combination's last result and commit into SYSBUILDMX
   (STATE plus a LAST_GREEN column), so "what proves this works" is a query, not a memory.

## 8. Decisions for Derald

1. Approve the tiers in section 6, and whether P2 runs on GitHub cron (recommended: free and
   off Grimwood) or as a local scheduled task.
2. Retire the four inert switches and the two forced options (finding 3, 4), or keep them as
   compatibility shims with a deprecation message.
3. LEGACY index mode: test it (add to P2) or remove it and make NONE or LMDB the default.
4. macOS: claim it (add a P4 job) or remove the `__APPLE__` branches. CLAIMED, 2026-12-28 PT
   (owner "yes" to a first Mac build): `build-macos.yml`, reporting only.
5. Release profile: should 1.2 final ship PROD with diagnostics off?
6. Fix finding 1 (build.ps1 should pass INDEX_MODE and PRODUCT explicitly). Finding 2 is
   already fixed in bad7001b0.
