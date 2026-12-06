---
page_id: USER-INSTALL-01
title: Installing DotTalk++
audience: new users on Windows x64
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-06
runtime_scope: "Windows x64, PowerShell 7 x64; release v1.3.0-beta (beta 1.d, 33674082) and public main 336740829"
anchor: ANCHOR-USER-INSTALL
proofs:
  - proofs/user_install_release_v1.dts
  - proofs/user_install_release_v1.console.txt
  - proofs/user_install_source_v1.console.txt
---

# Installing DotTalk++

There are two ways to get a working DotTalk++ on Windows x64. Both were run
from scratch on 2026-12-06. Both end with the same check: the sample
STUDENTS table in last-name order, with Anderson as record one.

| Route | You need | Time measured |
| --- | --- | --- |
| A. Release zip | PowerShell 7 x64 | download, then about 3 s for the first run |
| B. Build from source | VS 2022, CMake 3.21+, vcpkg, Python 3, Git | configure 60 s, build 5 min, sample data 8.5 s (with a warm vcpkg cache) |

> **Use 64-bit PowerShell.** On some machines the `pwsh` on PATH is the
> 32-bit build (`C:\Program Files (x86)\PowerShell\7`). Start
> `C:\Program Files\PowerShell\7\pwsh.exe` explicitly.

## A. Release zip

**Purpose:** run the released engine without building anything.

1. Download `x64base-v1.3.0-beta-windows-x64.zip` and its `.sha256` file
   from the GitHub release `v1.3.0-beta`.
2. Check the hash:

   ```powershell
   ((Get-FileHash .\x64base-v1.3.0-beta-windows-x64.zip -Algorithm SHA256).Hash.ToLower()) -eq ((Get-Content .\x64base-v1.3.0-beta-windows-x64.zip.sha256) -split '\s+')[0]
   ```

   It prints `True` when the hash matches. In the proof the hash was
   `3194bb341c9185e5c2248a911330327db59aa4fe41446daa200fd122da7c4c8d`.
3. Unzip anywhere. There is no installer. The zip unpacks to a single folder,
   `x64base-v1.3.0-beta-windows-x64\`, of 1,158 files (96.7 MB):
   - `bin\` holds `dottalkpp.exe`, its DLLs, `sqlite3.exe` and the three
     `.ini` files.
   - `data\` holds the sample databases, scripts and HELP tables.
   - The top folder holds `start.ps1`, `start.cmd`, `README.md`,
     `CHANGELOG.md`, `RELEASE_NOTES.md`, `LICENSE`, `product.manifest` and
     `product-inventory.json`.
4. First run:

   ```powershell
   cd x64base-v1.3.0-beta-windows-x64
   .\start.ps1 -FirstRun
   ```

   `-FirstRun` builds the LMDB indexes that the zip does not ship: 12
   environments for the x64 sample lane and 34 for Cascade ERP. It asks no
   questions. The index build is silent apart from two "building LMDB
   indexes" lines, and then the shell starts. Later runs use `.\start.ps1`
   without `-FirstRun`. In the proof the first run took 2.7 s.

   **Upgrading from v1.2.0-beta:** run `.\start.ps1 -FirstRun` once in the new
   folder. LMDB indexes with numeric keys built by older releases must be
   rebuilt (RELEASE_NOTES.md).

   `start.cmd` skips the index build. If you use it, run
   `DO scripts\mcc\mcc_build_x64_lmdb.dts` and then `CLOSE ALL` once
   yourself. (Later runs without `-FirstRun`, and this `start.cmd` route:
   per RELEASE_NOTES.md; not run in this proof.)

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
arguments to the exe.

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
- **Clone:** public main at `336740829` (2026-12-06), 2.35 GB on disk after
  the build and databuild.
- **Configure:** 60 s. vcpkg restored 12 packages from a warm binary cache. A
  machine with an empty cache spends much longer here, while vcpkg builds
  the dependencies.
- **Build:** 5 min 0 s, 0 warnings, 0 errors.
- **Sample data:** the sample tables are already in the clone. The databuild
  rebuilds all three lanes (MS-DOS, VFP and x64) and builds the 12 x64 LMDB
  environments, in 8.5 s. Without `-Yes` it stops and waits for you to type
  `YES`.
- **Start:** `datarun.ps1` stages the new exe into `dottalkpp\bin` and starts
  the shell with `dottalkpp\data` as the data root. Extra arguments go to the
  exe, so `.\datarun.ps1 --script <file>` runs a script.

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
