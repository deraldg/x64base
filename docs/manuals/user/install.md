---
page_id: USER-INSTALL-01
title: Installing DotTalk++
audience: new users on Windows x64
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-24
runtime_scope: "Windows x64, PowerShell 7 x64; release v1.4.0-beta (beta 1.e) and public main, both b82e4015"
anchor: ANCHOR-USER-INSTALL
proofs:
  - proofs/user_install_release_v1.dts
  - proofs/user_install_release_v1.console.txt
  - proofs/user_install_startcmd_v1.dts
  - proofs/user_install_startcmd_v1.console.txt
  - proofs/user_install_source_v1.console.txt
---

# Installing DotTalk++

There are two ways to get a working DotTalk++ on Windows x64. Both were run
from scratch on 2026-12-24. Both end with the same check: the sample
STUDENTS table in last-name order, with Anderson as record one.

| Route | You need | Time measured |
| --- | --- | --- |
| A. Release zip | PowerShell 7 x64 | download, then about 6 s for the first run |
| B. Build from source | VS 2022, CMake 3.21+, vcpkg, Python 3, Git | clone 4 min, configure 65 s, build 6 min 24 s, sample data 12 s (with a warm vcpkg cache) |

> **Use 64-bit PowerShell.** On some machines the `pwsh` on PATH is the
> 32-bit build (`%ProgramFiles(x86)%\PowerShell\7`). Start
> `%ProgramFiles%\PowerShell\7\pwsh.exe` explicitly.

## A. Release zip

**Purpose:** run the released engine without building anything.

1. Download `x64base-v1.4.0-beta-windows-x64.zip` and its `.sha256` file
   from the GitHub release `v1.4.0-beta`.
2. Check the hash:

   ```powershell
   ((Get-FileHash .\x64base-v1.4.0-beta-windows-x64.zip -Algorithm SHA256).Hash.ToLower()) -eq ((Get-Content .\x64base-v1.4.0-beta-windows-x64.zip.sha256) -split '\s+')[0]
   ```

   It prints `True` when the hash matches. In the proof the hash was
   `d4b66b8fc02ed6febe24c419adb46fb9c57f8f9a6a937cf398e9b54228bf510f`.
3. Unzip anywhere. There is no installer. The zip unpacks to a single folder,
   `x64base-v1.4.0-beta-windows-x64\`, of 1,208 files (99.5 MB):
   - `bin\` holds `dottalkpp.exe`, its DLLs, `sqlite3.exe` and the three
     `.ini` files.
   - `data\` holds the sample databases, scripts and HELP tables.
   - `tools\` holds the helper for the optional Microsoft 365 connector.
   - The top folder holds `start.ps1`, `start.cmd`, `README.md`,
     `CHANGELOG.md`, `RELEASE_NOTES.md`, `LICENSE`, `product.manifest` and
     `product-inventory.json`.
4. First run:

   ```powershell
   cd x64base-v1.4.0-beta-windows-x64
   .\start.ps1 -FirstRun
   ```

   `-FirstRun` builds the LMDB indexes that the zip does not ship: 12
   environments for the x64 sample lane and 34 for Cascade ERP. It asks no
   questions. The index build is silent apart from two "building LMDB
   indexes" lines, and then the shell starts. Later runs use `.\start.ps1`
   without `-FirstRun`. In the proof the first run took 5.6 s.

   **Upgrading from v1.3.0-beta or older:** run `.\start.ps1 -FirstRun` once in
   the new folder. This release refuses LMDB indexes built by older ones until
   they are rebuilt. For tables you indexed yourself, run `BUILDLMDB YES` on
   each. (Per RELEASE_NOTES.md; the proof was a fresh install, not an upgrade.)

   `start.cmd` skips the index build. If you use it, run
   `DO scripts\mcc\mcc_build_x64_lmdb.dts` and then `CLOSE ALL` once
   yourself. The proof ran this route too, in a second unzipped copy, with the
   same result.

**Check** (in the shell):

```text
DO X64
WORKSPACE OPEN DBF CDX
SELECT STUDENTS
SET ORDER TO TAG LNAME
GO TOP
SMARTLIST 10
```

Record one should be Anderson (Taylor, physical record 21).

**Proof:** `proofs/user_install_release_v1.dts` and
`proofs/user_install_release_v1.console.txt`. The proof ran
`.\start.ps1 -FirstRun --script <file>`, because `start.ps1` passes extra
arguments to the exe. The `start.cmd` route is
`proofs/user_install_startcmd_v1.dts` and
`proofs/user_install_startcmd_v1.console.txt`.

## B. Build from source

**Purpose:** build the engine yourself, for example to get fixes newer than
the last release.

**Prerequisites:**
- Visual Studio 2022 (v143 toolset)
- CMake 3.21 or newer
- Git
- **Python 3 on PATH.** CMakeLists.txt requires it at configure time
  (`find_package(Python3 Interpreter REQUIRED)`). In the proof it found
  Python 3.13.5.
- vcpkg, with `VCPKG_ROOT` set. The `pro-md` preset reads `VCPKG_ROOT`. Other
  presets (`windows-core`, `core-vcpkg`, the editions) read
  `VCPKG_INSTALLATION_ROOT`, so set both.

**Steps:**

```powershell
git clone https://github.com/deraldg/x64base.git
cd x64base
cmake --preset pro-md
cmake --build --preset pro-md-Release --target dottalkpp
.\dottalkpp\scripts\mcc\build_mcc_demo_bases.ps1 -Yes
.\datarun.ps1
```

What each step did in the proof:
- **Clone:** public main at `b82e4015` (the v1.4.0-beta commit), 4 minutes
  here, 2.5 GB on disk after the build and databuild.
- **Configure:** 65 s. vcpkg restored 12 packages from a warm binary cache. A
  machine with an empty cache spends much longer here, while vcpkg builds
  the dependencies.
- **Build:** 6 min 24 s, 3 compiler warnings, 0 errors.
- **Sample data:** the sample tables are already in the clone. The databuild
  rebuilds all three lanes (MS-DOS, VFP and x64) and builds the 12 x64 LMDB
  environments, in 12 s. Without `-Yes` it stops and waits for you to type
  `YES`.
- **Start:** `datarun.ps1` stages the new exe into `dottalkpp\bin` and starts
  the shell with `dottalkpp\data` as the data root. To run a script, use
  `.\datarun.ps1 -CommandLines 'DOTSCRIPT <full path to the file>'`.

> **Trap:** `.\datarun.ps1 --script <file>` stops with `Cannot validate argument
> on parameter 'Config'` in v1.4.0-beta. Use the `-CommandLines` form above. The
> release zip's `.\start.ps1 --script <file>` works.

**Check:** run the same commands as in route A. Record one is Anderson.

**Proof:** `proofs/user_install_source_v1.console.txt`. Configure and build
are trimmed to their first and last 40 lines, plus every warning, error and
Python line.

## Caveats

- Only Windows x64 is proven here. Linux builds use the `wsl-lean` lane
  (`./wslbuild.sh`, see BUILDING.md), which this page has not proven. No
  macOS lane is proven.
- Other presets (`windows-lean-*`, educational, development) are not
  certified from a cold clone (RELEASE_NOTES.md).
- The tracked files `dottalkpp\bin\dottalkpp.ps1`, `.bat` and `.sh` are
  empty. Use `datarun.ps1` (source) or `start.ps1` (release).

## Next

[Getting started](getting-started.md).
