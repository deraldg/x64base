# x64base ODBC on Linux (unixODBC) -- Agile PDLC (AIF-203)

Date: 2026-12-14 (Pacific). Status: **Rulings LX-a..LX-o APPROVED 2026-12-14
~9:51 PM PT, all as recommended (owner: "I accept your recommendations to
accellerate this part"). L1 (PR 223) and L2 (PR 224) merged, Windows gates PASS; L3 (PR 250) merged; L4 in review. Joint Windows+Linux release 0.3.8 after comparison testing.**
Owner: member.derald. Steward: member.ai.claude.cowork.
Program: project.x64base.odbc, lane `linux_unixodbc`. Parent lane: AIF-177
(`docs/maintenance/X64BASE_ODBC_PDLC_V1.md`). Claim:
`coordination/aif/AIF-203.claim` (run project-thread-odbc-linux).

Authorization, in the owner's words (project chat, 2026-12-14 PT):
"what is the linux version of odbc"; "that would probably fit in with the odbc
aif, or should we track it seperatly, my gut says separate"; "setup a pdlc for
it"; and "this will naturally upgrade to the jdbc or branch off".

---

## 1. The question, and the short answer

**What is "the Linux version of ODBC"?** The same ODBC 3.x C API, with a
different Driver Manager. On Windows the Driver Manager is `odbc32.dll` and
drivers are registered in the registry. On Linux the usual Driver Manager is
**unixODBC** (`libodbc.so.2`; drivers in `odbcinst.ini`, data sources in
`odbc.ini`); on macOS it is usually **iODBC**. An application (Python's pyodbc,
R's odbc package, LibreOffice Base, PHP, .NET's System.Data.Odbc, `isql`) loads
the Driver Manager, and the Driver Manager loads our driver as a shared object
(`.so`) instead of a DLL.

**Short answer for x64base.** Port the existing driver (`bindings/odbc/`), not a
new one. The engine side is already portable; measured below, the session
library and the whole SQL core build clean on Linux today. The work is in
`driver.cpp` (one text type, a few Windows calls, the export list) and in the
tests and harness around it. Recommended order:

1. **L1** move the session core into the shared library `x64base_session`
   (ruling J-d / S-b, already approved for JDBC), with no behavior change.
2. **L2** make `driver.cpp` platform-neutral (text boundary + small platform
   shim), Windows behavior unchanged and proved by `REGRESSION RUN ODBC_DRIVER`.
3. **L3** Linux build and CTest under unixODBC.
4. **L4** the oracle: the same 250 probes plus the Cascade comparison, run on
   Linux.
5. **L5** first Linux release beside the Windows one.

**This lane leads into JDBC (AIF-196).** L1 produces the portable session
library that `x64base_sqld` (AIF-196 phase J1) is to build on, and L3 proves it
builds and runs on Linux. JDBC branches off after L1 (section 9).

---

## 2. Decisions already made (read first)

| Decision | Where | What it means here |
| --- | --- | --- |
| Separate AIF, parent AIF-177 | owner 2026-12-14 ("my gut says separate") | This lane: AIF-203. AIF-177 keeps the Windows driver and every behavior ruling. |
| ODBC behavior rulings D1-D7, OW1-OW13, MW1, 01S07, blank N/F = SQL NULL | `X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`, `X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md`, parent PDLC | **Not reopened.** Linux behaves exactly like Windows. A Linux difference is a bug or a documented platform row, never a new ruling by accident. |
| Mainframe ruling M-j: "ODBC on Linux ... out [of AIF-186] for now, revisit after M5" | `X64BASE_MAINFRAME_PORT_SCOPING_V1.md` section 5 and 11 | AIF-186 lane `odbc_linux` is now served by this AIF. s390x is a later phase here (L6), after AIF-186 M5. |
| J-d / S-b: session core becomes `x64base_session` in `src/session/` + `include/session/`, namespace kept one release | `X64BASE_JDBC_DRIVER_SCOPING_V1.md` s13, `docs/contracts/X64BASE_SQLD_SERVER_V1.md` s3 | That move is this lane's L1. Done once, used by ODBC (both OSes) and by `x64base_sqld`. |
| Engine is cross-platform; WSL presets exist | `CLAUDE.md`, `CMakePresets.json` (`wsl`, `wsl-lean`, `s390x-cross`) | The driver joins an already-green platform, not a new one. |
| LMDB files are platform-local, rebuilt on target | ruling M-d | The lmdb flavor on Linux never reads a Windows-built LMDB env; it rebuilds (BUILDLMDB). |
| Free and open tools only in the PDLC | owner rule 2026-12-08 | unixODBC (LGPL), pyodbc (MIT), PowerShell 7 and .NET (MIT), SQLite (public domain). No paid driver managers or test tools. |
| Release flow | `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`; ODBC release steps in memory of AIF-177 releases | Lane branch + PR into `development`; owner merges. No push to `development`. |

---

## 3. Measured: what blocks a Linux build today

Measured 2026-12-14 PT in the cloud container: Ubuntu 24.04, g++ 13.3.0,
CMake, unixODBC 2.3.12 (`unixodbc-dev` from apt), tree at `development`
b2d7c2d. Scratch copy only (`/tmp`), nothing committed. **A cloud green is a
prediction, not the authority; WSL on Grimwood and the Windows MSVC build stay
the authority.**

### 3.1 What already builds

| Target | Result |
| --- | --- |
| `xbase`, `memo`, `xindex` (nolmdb), `sqlsel_native` (SQL core via `cmake/X64baseSqlselCore.cmake`), `odbc_session_spike` (session.cpp + order_state + path helpers) | **Built clean, 0 errors, 48 s at -j4.** |

`session.cpp` has no Windows include. The engine files that matter for the
driver (`xbase_locks.cpp`, `dbf_file.cpp`, `durable.cpp`, `ramfs.cpp`,
`dbf_create.cpp`) already carry their own `_WIN32` / POSIX branches.

### 3.2 What stops it

The ODBC `CMakeLists.txt` stops first, on purpose:
`if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8) message(FATAL_ERROR ...)`.
With that guard lifted in the scratch copy, and `odbccp32 legacy_stdio_definitions`
swapped for `odbcinst`, `odbc32` for `odbc`, and the `.def` / `.rc` dropped:

`driver.cpp` (2,436 lines) stops at `#include <windows.h>`. With that line
removed, **17 compile errors of 11 kinds**:

| Kind | Count | Lines | Fix (L2) |
| --- | --- | --- | --- |
| `wchar_t*` vs `SQLWCHAR*` (unsigned short on unixODBC) both ways, incl. `LPCWSTR` for `SQLGetPrivateProfileStringW` | 7 | 264, 268, 554, 2093, 2125, 2202, 2224, 2248, 2308 area | one internal text type (section 5.1) |
| `GetEnvironmentVariableW` | 2 | 47, 60 | platform shim: trace path |
| `_wfopen_s` | 2 | 50, 63 | platform shim: trace file |
| `MultiByteToWideChar`, `CP_UTF8`, `MB_ERR_INVALID_CHARS` | 3 | 1025-1028 | own UTF-8 -> UTF-16 codec |
| `wcsnlen_s` | 1 | | codec / bounded length helper |
| `GetTickCount64` | 1 | | `std::chrono::steady_clock` |
| `std::mt19937_64` seeded from a Windows-typed value | 1 | | portable seed |

### 3.3 What compiles but would be wrong (the real risk)

These are not in the error count, which is why the error count understates the
work:

- **`wchar_t` is 4 bytes on Linux; `SQLWCHAR` is 2 bytes on unixODBC.** The
  driver keeps text in `std::wstring` (38 uses, 21 `wchar_t`, 257 `L"..."`
  literals) and copies it out by `SQLWCHAR` count. Example, memo retrieval as
  `SQL_C_WCHAR` (`driver.cpp:1034`): `std::memcpy(output, wide.data()+start,
  n*sizeof(SQLWCHAR))` copies half of each 4-byte character. It compiles and
  returns garbage. Every `std::wstring` -> `SQLWCHAR*` path has the same shape.
- **iODBC is the other way round:** its `SQLWCHAR` is `wchar_t` (4 bytes,
  UCS-4) on Linux and macOS. A driver that works on unixODBC is not by that fact
  an iODBC driver. So the text width must be a boundary decision, not an
  assumption (ruling LX-c).
- **Exports.** Windows exports exactly the 46 names in `src/driver.def`. A Linux
  `.so` exports every non-static symbol by default, including engine internals.
  Gold: `-fvisibility=hidden` plus a linker version script listing the same 46
  names, both generated from one list (LX-f).
- **One process-wide `std::recursive_mutex`** (`driver.cpp:131`) serializes all
  connections in a process. Same on Linux; not a port issue, recorded so nobody
  "fixes" it during the port. (It is why `x64base_sqld` is process per
  connection, ruling S-a.)

### 3.4 Tests and harness

| Piece | Windows-only because | Linux plan |
| --- | --- | --- |
| `tests/session_test.cpp` | `windows.h`, `SetFileAttributesW(... READONLY)` for the read-only open refusal | `chmod a-w` on POSIX; same assertion |
| `tests/connection_test.cpp` | `wmain`, `odbc32`, process-local registry key for driver registration | temporary `ODBCSYSINI` / `ODBCINI` directory with its own `odbcinst.ini` and `odbc.ini`; unixODBC reads those env vars |
| `tests/sqlsel_test.cpp`, `commit_core_test.cpp`, `dml_context_test.cpp` | none seen | expected to build as is (measure in L3) |
| `tools/odbc_inspect/` (250 probes in `probes.psd1`, runner `OdbcProbeRunner.ps1`, raw client `OdbcProbe.cs` with 38 `[DllImport("odbc32.dll")]`, HKCU scratch key, `GetVolumeInformationW`) | Windows Driver Manager and registry | PowerShell 7 on Linux runs the same runner; `OdbcProbe.cs` gets a `NativeLibrary` resolver mapping the DM name to `libodbc.so.2`. `CharSet.Unicode` is UTF-16, which matches unixODBC's 2-byte `SQLWCHAR`. Registry steps become ini-file steps. |
| `cascade_oracle.py` | none (Python + SQLite) | runs as is |

### 3.5 Build plumbing

- **nolmdb flavor:** no dependencies beyond unixODBC headers. Ready once the
  guard and link names change.
- **lmdb flavor:** Windows takes a static LMDB from vcpkg (`x64-windows-static-md`)
  so the DLL has nothing beside it. On Linux the matching choice is vcpkg's
  `x64-linux` triplet (static by default), so the `.so` does not depend on the
  distro's `liblmdb` version (LX-g).
- **Version:** one `X64BASE_ODBC_VERSION` in `bindings/odbc/CMakeLists.txt`
  (0.3.5 at measurement) already feeds `SQL_DRIVER_VER`; the `.rc` resource is
  Windows-only and simply skipped on Linux.

### 3.6 A finding to hand to AIF-177 (not this lane)

`widen()` (`driver.cpp:1158`) turns engine bytes into wide text byte by byte
with `std::wstring(s.begin(), s.end())`, while MW1 ruled that narrow text is the
Windows code page both ways. Corrected during L2 (measured): it is not even
Latin-1. `char` is signed on MSVC, so the copy SIGN-EXTENDS, and bytes 0x80-0xFF
become U+FF80-U+FFFF (0xE9 'e-acute' arrives as U+FFE9, not U+00E9). Every byte
above 0x7F is therefore wrong today, not only 0x80-0x9F. Linux keeps **exactly**
the Windows behavior (parity, `x64text::widen_bytes`, pinned by
`odbc_text_boundary`), and the question goes to the parent lane as a
co-development finding (LX-m).

---

## 4. Lifecycle classification

id: project.x64base.odbc (lane linux_unixodbc)
title: x64base ODBC driver on Linux (unixODBC first)
area: bindings/odbc, src/session (after L1), tools/odbc_inspect
owning_lifecycle: PDLC within DotTalk++ SDLC
sdlc_lane: design
change_class: C0 for this documentation slice; L1-L3 are binding-layer changes, no engine core
build_target: documentation_only now; x64base_session (L1), x64base_odbc .so (L3)
truth_state: planned; source-evidenced and build-measured findings (section 3)
proof_state: cloud compile measurement only; no Linux ODBC runtime proof
risk_class: medium (text encoding is silent when wrong); no data mutation in this slice
source_path: docs/maintenance/X64BASE_ODBC_LINUX_PDLC_V1.md
next_gate: L3 WSL + Windows check (rulings LX-a..LX-o approved 2026-12-14 PT)
owner: member.derald
status: rulings approved; L1 and L2 merged (Windows gates PASS 2026-12-14); L3 merged; L4 in review

---

## 5. Design (planned)

### 5.1 One internal text type, converted at the API boundary

- Inside the driver, text is UTF-16 in `std::u16string` (what Windows and
  unixODBC both pass), with `u"..."` literals.
- A small header (`bindings/odbc/src/odbc_text.hpp`) owns every crossing:
  `SQLWCHAR*` <-> `std::u16string` (a copy when `sizeof(SQLWCHAR)==2`; UTF-16
  <-> UTF-32 when it is 4, which is iODBC), UTF-8 <-> UTF-16 for memo text (D7),
  and the existing byte widening for engine text (parity, section 3.6).
- Own codec, unit-tested with golden strings (BMP, surrogate pairs, invalid
  UTF-8 -> `22018` as today). No Windows API, no iconv dependency, no locale.
- Length rules stay in characters of `SQLWCHAR` exactly as the ODBC spec and the
  current driver count them, so `StrLen_or_IndPtr` values do not change on
  Windows.

### 5.2 Platform shim

One small file for the handful of OS calls: trace path from
`X64BASE_ODBC_TRACE` (same variable name on both), opening the trace file,
monotonic time, random seed, and DSN key reads (`SQLGetPrivateProfileString[W]`
exists in both `odbccp32` and unixODBC's `odbcinst`). Everything else is
standard C++20.

### 5.3 Entry points

Keep the driver Unicode-only (the 46 `W` and neutral names), as on Windows.
unixODBC maps an ANSI application's calls (for example `isql`) onto a driver's
`W` functions when the driver has no ANSI ones; `iusql` exercises the `W` path
directly. Both are tested in L4 (LX-e).

### 5.4 Files and names on Linux

| Item | Windows | Linux |
| --- | --- | --- |
| Driver | `x64base_odbc.dll`, `x64base_odbc_lmdb.dll` | `libx64base_odbc.so`, `libx64base_odbc_lmdb.so` |
| Driver registration | registry (installer) | `odbcinst.ini` stanza, installed with `odbcinst -i -d -f` from a shipped template |
| DSN | registry / ODBC admin | `~/.odbc.ini` or `/etc/odbc.ini`, same keys (`DATABASE=`, `ACCESS=`) |
| Driver names | "x64base ODBC (experimental)", "x64base ODBC lmdb (experimental)" | same names |
| Trace | `X64BASE_ODBC_TRACE` | same |

### 5.5 Data root, case and locks

- Linux file names are case-sensitive. The driver will resolve table names
  **exactly as the CLI does on Linux** (same `path_resolver`), measured in L3,
  so a script and an ODBC client see the same tables (LX-f2, folded into LX-f).
- Locking: the engine's `.lock` sidecars and their POSIX branch are used
  unchanged. Mixed Windows/Linux access to one data root over a network share is
  out of scope for this lane.

---

## 6. Phases

| Phase | Content | Gate to close |
| --- | --- | --- |
| **L0** | This PDLC, AIF-203 claim, intake row, projects.yaml lane, pointers from AIF-177 and AIF-196, search-map row | owner reads and rules LX-b..LX-o |
| **L1** | Move the session core to `src/session/` + `include/session/`, target `x64base_session` (J-d/S-b), namespace kept; ODBC DLL links it. Port `session_test` to POSIX and run it on Linux. | Windows: `REGRESSION RUN ODBC_DRIVER` pass counts identical before and after on Grimwood (both flavors); Linux: `x64base_session` + its CTest green in cloud and WSL |
| **L2** | `odbc_text.hpp` + platform shim in `driver.cpp`; no behavior change on Windows | Windows: ODBC_DRIVER counts identical, connection CTest green, codec unit test green; `driver.cpp` compiles on Linux with zero errors |
| **L3** | Linux build: CMake allows Linux x86-64 (keeps refusing 32-bit), presets `odbc-linux` and `odbc-linux-lmdb`, version script, `connection_test` on a temporary ini directory | CTest green (all ODBC tests) in cloud and WSL, nolmdb first, then lmdb |
| **L4** | Oracle on Linux (section 7): probes via PowerShell 7, pyodbc client, `isql`/`iusql`, Cascade vs SQLite | Same verdict as Windows: every probe PASS or listed as a documented platform row; Cascade 43/43 counts agree |
| **L5** | First release with Linux: tarball per flavor (`.so`, `odbcinst.ini` template, `install.sh`, user guide section, release notes, `.sha256`); capability matrix and clients table get Linux rows | Clean-container install from the tarball, then L4 green against the installed driver; owner "go" to publish the pre-release |
| **L6** (later) | iODBC / macOS (needs a Mac or a free macOS CI runner); Linux on Z under AIF-186 after M5 (QEMU); aarch64 | own gates, each by owner ruling |

**L1 status (2026-12-14 PT):** built in the cloud. `src/session/` +
`include/session/`, `cmake/X64baseSession.cmake` (`x64base_session`, and
`x64base_session_support` for `order_state` / `path_resolver` / `path_state`, which
the SQL core and xindex also need: GNU ld is single-pass, so they get a library of
their own instead of a link cycle MSVC never noticed). `bindings/odbc/CMakeLists.txt`
now accepts Linux and builds the session library plus its four CTests there, then
stops before the driver. `session_test` uses `std::filesystem::permissions` instead
of `SetFileAttributesW`. Linux (Ubuntu 24.04, g++ 13.3): ctest 4/4 PASS as root and
as an ordinary user (root cannot be denied a writable open; the test says so). The
Windows gate (ODBC_DRIVER counts unchanged on Grimwood) is the owner's run.

**L2 status (2026-12-14 PT):** built in the cloud. New
`bindings/odbc/src/odbc_text.hpp` (namespace `x64text`): driver text is
`std::u16string`; `to_sql` / `from_sql` copy across the ODBC boundary for a
2-byte `SQLWCHAR` (Windows, unixODBC) or a 4-byte one (iODBC, L6); a strict
UTF-8 to UTF-16 decoder replaces `MultiByteToWideChar` on the memo path (rejects
overlong forms, surrogates, values above U+10FFFF, truncated and stray bytes,
like `MB_ERR_INVALID_CHARS`); parity helpers keep today's `widen()` /
`narrow()` / `towupper` / `iswspace` results exactly. New
`bindings/odbc/src/odbc_platform.hpp`: trace-file open, DSN key lookup through
`SQLGetPrivateProfileStringW` (both driver managers), and the random seed.
`driver.cpp` includes `windows.h` only on Windows. Measured: `driver.cpp`
compiles on Linux (g++ 13.3) with 0 errors (was 17); new CTest
`odbc_text_boundary` plus the four L1 tests 5/5 PASS. The Windows gate
(ODBC_DRIVER counts unchanged both flavors, codec test incl. the
`MultiByteToWideChar` comparison) is the owner's run on Grimwood.

**L3 status (2026-12-15 PT):** built in the cloud (Ubuntu 24.04, g++ 13.3,
unixODBC 2.3.12). `bindings/odbc/CMakeLists.txt` builds `libx64base_odbc.so`
/ `libx64base_odbc_lmdb.so` on Linux: hidden visibility, a version script
generated at configure time from `driver.def`'s EXPORTS (one list, LX-f), and
links `libodbcinst` for DSN keys. New `bindings/odbc/CMakePresets.json`
(`odbc-linux`, `odbc-linux-lmdb`). `connection_test.cpp` is now one test for
both Driver Managers (W()/Q()/S() text helpers; on Linux a temporary
`ODBCSYSINI`/`ODBCINI` directory replaces the process-local registry view).
Measured: exports are exactly the 45 `driver.def` names; ctest 7/7 PASS for
both flavors, as root and as an ordinary user, including the full unixODBC
connection test (memo UTF-8 with a non-BMP character arrives intact as UTF-16).
Findings on the way (co-development):
- **ELF interposition.** The driver calls its own entry points (`SQLExecute`
  runs `SQLExecDirectW`). On Linux those calls bound to the Driver Manager's
  `libodbc` functions of the same name and crashed (SIGSEGV in libodbc). Fix:
  link with `-Bsymbolic`. Windows DLLs bind internal calls locally.
- **unixODBC follows the spec on IRD reads.** `SQLGetDescField` on the IRD
  before a prepare is HY007 from unixODBC (the driver is never called); the
  Windows DM passes the call on. The test expects HY007 on Linux (platform row
  for L4).
- **`xindex/lmdb_map_growth.hpp` (OI-076)** included `<lmdb.h>` whenever one was
  on the include path, so a nolmdb build broke (MDB_val redefined) on any Linux
  box with `liblmdb-dev`. Found here independently of the MSVC C2011 report;
  PR 249 fixed it the same way (guard on `DOTTALK_WITH_INDEX`), so L3 carries
  no change to that header.
- **Static LMDB on Linux needs vcpkg (LX-g confirmed).** The distribution's
  `liblmdb.a` is not position-independent and cannot go into a `.so`
  (measured: R_X86_64_PC32 relocation error). The cloud proxy refuses the
  LMDB source download, so the `odbc-linux-lmdb` preset (vcpkg `x64-linux`) is
  verified on WSL; the cloud lmdb run above used the shared system `liblmdb`.
Still open for the L3 gate: the same two presets on WSL (Grimwood), and the
Windows build of the shared `connection_test.cpp` (MSVC).

**L4 status (2026-12-15 PT):** the oracle runs on Linux (cloud: Ubuntu 24.04,
PowerShell 7.7.1, unixODBC 2.3.12, pyodbc 5.5.0). The same harness and the same
`probes.psd1` run on both platforms: `OdbcProbe.cs` resolves `odbc32.dll` to
`libodbc.so.2` (NativeLibrary resolver), the runner registers the driver in a
temporary `ODBCSYSINI` directory (libc `setenv`; .NET's environment copy is not
what libodbc reads), and `Invoke-OdbcInspection.ps1` / `Invoke-OdbcRegression.ps1`
build with Ninja and take `-CliExe` for the Linux CLI. A probe's `Linux = @{...}`
replaces Want / ExpectedRed / Known on Linux only (a documented platform row,
never a silent pass). New `tools/odbc_inspect/clients/linux_clients_check.py`:
pyodbc (DRIVER= and DSN=), `isql` and `iusql` against the Cascade SQLite oracle.
Measured:
- nolmdb: `Invoke-OdbcRegression.ps1 -Flavors nolmdb` (build + ctest + matrix)
  gate PASS: PASS 237, EXPECTED-RED 3, KNOWN-GAP 2, FAIL 0, SKIP 2.
- lmdb (system shared liblmdb, see L3): gate PASS: PASS 243, EXPECTED-RED 3,
  KNOWN-GAP 2, FAIL 0, SKIP 3.
- Cascade: 43/43 row counts and the GL totals match SQLite through the probe
  matrix, pyodbc (both connection styles), isql and iusql: 8/8 both flavors.
Platform rows:
- SKIP: `write.network-share`, `wm12.remote-lock-respected-unc`,
  `lmdb.share-refused` (UNC paths are a Windows feature).
- PASS instead of Windows' EXPECTED-RED: `cli.memo-accented-ansi-then-odbc`
  (the Linux ANSI code page is UTF-8, so the CLI writes UTF-8 memo bytes).
- **KNOWN-GAP, a real finding: `lock.pack-during-txn`, `lock.zap-during-txn`.**
  On Windows the CLI's PACK/ZAP fails because the OS will not rename a file the
  driver holds open. Linux renames it, so PACK/ZAP runs inside the open ODBC
  transaction; COMMIT then returns SQL_SUCCESS but the staged update is lost and
  memo objects are rewritten (copy-on-write FAIL). The engine has no lock rule
  that refuses PACK/ZAP while another process holds a write transaction; Windows
  was protected only by file sharing. Fix belongs to the engine core (owner scope
  check), not to this lane.
  FIXED by MW3 (owner ruling 2026-12-15 PT, branch claude/mw3-exclusive-lock):
  PACK, ZAP, TURBOPACK and FIELDMGR APPEND hold the engine table lock
  exclusively and are refused while any other session holds the table. Both
  probes now want the refusal on both platforms; the Linux overrides are gone.
  See X64BASE_ODBC_MEMO_WRITE_SCOPING_V1.md s5a.
Still open for the L4 gate: the same run on WSL with the vcpkg lmdb preset, and
the Windows run of the shared harness (counts unchanged).

L1 and L2 are refactors with an unchanged-behavior gate on Windows; they can be
reviewed as two small PRs. L3 is the first PR that adds a platform.

---

## 7. Oracle

The point of the oracle is that **Linux must give the same answers as
Windows**, and both must agree with an independent engine.

1. **One probe source.** `tools/odbc_inspect/probes.psd1` (250 probes, `Want`
   keys) stays the single list. PowerShell 7 runs on Linux, and
   `OdbcProbe.cs` already calls the raw Driver Manager API with UTF-16 strings,
   so the same runner drives unixODBC once the library name resolves to
   `libodbc.so.2`. Probes that are about the registry or Windows volumes become
   explicit platform rows (`Platform = windows`), listed, never silently
   skipped. Dogfooding: no second probe list to drift.
2. **An independent client.** pyodbc (MIT) runs a smaller smoke set (connect by
   DSN and DSN-less, `SQLTables`, `SQLColumns`, a typed SELECT, memo as `str`,
   parameter markers, one write when read-write is enabled). A bug that the
   raw client hides because it shares assumptions with the driver shows up here.
3. **Driver Manager tools.** `isql` (ANSI path through the DM's A->W mapping)
   and `iusql` (Unicode path) each run the Cascade count query.
4. **Cascade ERP vs SQLite.** The existing `cascade.*` probes and
   `cascade_oracle.py`: 43 table counts and the GL sum against the SQLite
   carrier, exactly as `REGRESSION RUN ODBC_DRIVER` does on Windows.
5. **Cross-platform agreement.** The same probe report from Windows and Linux,
   diffed: any difference outside the platform rows fails L4.

Where it runs: cloud container first (prediction), then WSL on Grimwood (the
owner's Linux authority), then CI once AIF-191 brings up development CI (LX-j).
`REGRESSION RUN ODBC_DRIVER` gains a Linux path only after L4 is green by hand.

---

## 8. Security

Same trust contract as the Windows driver: an in-process driver runs with the
caller's file rights; read-only is enforced at the engine's mutation
boundaries, not by SQL text; no shell; secrets never in diagnostics or the
trace. Linux-specific: the `.so` exports only ODBC names (version script); the
shipped `install.sh` writes only the driver stanza and, if asked, a user DSN;
nothing runs as root unless the user installs system-wide on purpose.

---

## 9. How this leads into JDBC (AIF-196)

```mermaid
flowchart LR
  L1["L1 x64base_session (src/session)"] --> L2["L2 portable driver.cpp"]
  L2 --> L3["L3 Linux .so + CTest"]
  L3 --> L4["L4 oracle on Linux"]
  L4 --> L5["L5 Linux release"]
  L1 --> J1["AIF-196 J1 x64base_sqld (read-only)"]
  L3 -. "proves x64base_session on Linux" .-> J1
  J1 --> J2["J2 pure-Java driver"]
```

- `x64base_sqld` (J1) links `x64base_session`, the library L1 creates. The
  server contract already plans a Linux build from J1 (WSL) and on Linux on Z
  under AIF-186; L3 is the first proof that the library builds and runs there.
- So JDBC **branches off after L1**: once L1 has landed, J1 can start in
  parallel with L2-L5. If L1 slips, J1 waits, because J1 must not create a
  second copy of the session core (J-d).
- Recorded both ways: AIF-196's scoping doc and intake row point here.

---

## 10. Rulings (APPROVED 2026-12-14 PT, all as recommended)

| ID | Question | Options | Recommendation |
| --- | --- | --- | --- |
| LX-a | Own AIF or part of AIF-177? | own / part of AIF-177 | **DECIDED by owner 2026-12-14: own AIF (AIF-203), parent AIF-177.** |
| LX-b | Order against JDBC | before J1 / after J1 / parallel | **L1 before J1; J1 may start once L1 lands, in parallel with L2-L5.** |
| LX-c | Internal text type | keep `std::wstring` + `#ifdef`s / `std::u16string` + boundary codec | **`std::u16string` with one boundary header**; handles unixODBC (2-byte) and iODBC (4-byte) from one source. |
| LX-d | Driver managers | unixODBC first, iODBC later / both now | **unixODBC first; baseline 2.3.12 (Ubuntu 24.04), test the current upstream release too (2.3.14 at writing); iODBC/macOS in L6.** |
| LX-e | Entry points | Unicode only / add ANSI functions | **Unicode only, as on Windows**; rely on the DM's A->W mapping and prove it with `isql`; add ANSI only if a named client fails. |
| LX-f | Exports and names | default visibility / version script; file names | **Hidden visibility + version script generated with `driver.def` from one list; `libx64base_odbc.so` / `libx64base_odbc_lmdb.so`; same driver names; table-name case resolved exactly as the CLI does on Linux.** |
| LX-g | lmdb flavor's LMDB | vcpkg static (`x64-linux`) / system `liblmdb` | **vcpkg static**, matching Windows (one file, no distro version coupling); system LMDB allowed later for distro packages. |
| LX-h | Distribution | tarball + `install.sh` / `.deb`/`.rpm` / both | **Tarball + `install.sh` + `odbcinst.ini` template** first; native packages later if users ask. |
| LX-i | Harness on Linux | reuse PowerShell probes / new Python runner / both | **Both: the PowerShell runner keeps one probe list; pyodbc is the independent client.** |
| LX-j | Where Linux tests run | cloud + WSL by hand / also CI | **Cloud and WSL by hand through L4; add an `ubuntu-24.04` CI job under AIF-191 once development CI is on.** |
| LX-k | Version line | one version for both OSes / separate | **One version**: the first release that ships Linux is the next minor (0.4.0), both OSes, both flavors. 2026-12-15 PT owner: Windows ODBC and unixODBC stay in sync (same version, same features, released together) after comparison testing; agreed with the AIF-177 release thread: the first joint release is **0.3.8** (0.3.7 + SQL_C_WCHAR parameter writes + Linux). |
| LX-l | License of the Linux driver | same as Windows driver / other | **Same as the Windows driver (the tree's GPLv3)**; no new terms. unixODBC is LGPL and only linked dynamically. |
| LX-m | `widen()` Latin-1 vs MW1 code page (section 3.6) | fix here / hand to AIF-177 | **Hand to AIF-177**; Linux keeps exact parity with Windows meanwhile. **FIXED in ODBC 0.3.6 (2026-12-15 PT, owner "fix it")**: engine text crosses through `x64odbc_platform::ansi_to_utf16` (CP_ACP on Windows, Windows-1252 on Linux). |
| LX-n | AIF-186 lane `odbc_linux` and ruling M-j | keep in AIF-186 / serve from AIF-203 | **Served by AIF-203**; s390x driver becomes L6 here, after AIF-186 M5. M-j stands as written. |
| LX-o | Credits | | **Add credit lines for unixODBC and pyodbc** (and iODBC at L6) on the third-party credits page and in the user guide, per the owner's credit rule. |

### 10.1 Approval record

LX-a decided by the owner 2026-12-14 PT ("my gut says separate"). LX-b..LX-o
approved by the owner 2026-12-14 ~9:51 PM PT, project chat: "I accept your
recommendations to accellerate this part". Each ruling is the Recommendation
column above. Next: L1 (section 6).

---

## 11. Agile execution and definition of done

As in the parent PDLC: one vertical slice in progress; each slice records
requirement ids, files, acceptance cases with negatives, evidence, gaps and the
next gate. Done means: behavior shown on Linux, Windows unchanged (ODBC_DRIVER
counts), CTest registered, capability matrix and user guide updated, platform
named on every measurement, owner review explicit. Each phase lands as its own
PR into `development`.

---

## 12. Findings from this PDLC (co-development record)

- The engine and SQL core are already portable enough for the driver: 0 errors
  on Linux. The port is a binding-layer job, not an engine job.
- `std::wstring` + `SQLWCHAR` mixing is silent on Linux (section 3.3): the
  compile error count (17) understates the work.
- `widen()` vs MW1 (section 3.6), handed to AIF-177.

---

## References

- unixODBC project and current release (2.3.14 in Arch Linux core, 2.3.12 in
  Ubuntu 24.04): https://archlinux.org/packages/core/x86_64/unixodbc/ ,
  https://answers.launchpad.net/ubuntu/+source/unixodbc/2.3.12-1
- SQLWCHAR width differs between unixODBC (UTF-16) and iODBC (UCS-4):
  https://dev.mysql.com/blog-archive/odbc-and-unicode-in-linux/
- Microsoft ODBC Unicode data: https://learn.microsoft.com/en-us/sql/odbc/reference/develop-app/unicode-data
- Parent: `docs/maintenance/X64BASE_ODBC_PDLC_V1.md` (AIF-177)
- JDBC: `docs/maintenance/X64BASE_JDBC_DRIVER_SCOPING_V1.md`, `docs/contracts/X64BASE_SQLD_SERVER_V1.md` (AIF-196)
- Mainframe: `docs/maintenance/X64BASE_MAINFRAME_PORT_SCOPING_V1.md` (AIF-186, M-j)

## NOT CLAIMED

No Linux driver exists yet. Nothing here was built into the tree, run against
a Driver Manager, installed, or released. The section 3 numbers are one cloud
compile of a scratch copy and are a prediction for WSL and CI, not a proof.
