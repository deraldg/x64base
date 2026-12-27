# ODBC inspection harness (AIF-177)

A repeatable, inspectable check of the x64base ODBC driver (`bindings/odbc`)
through the real Windows ODBC Driver Manager. Every run builds the driver as it
currently stands in the working tree (committed or not), runs the bindings/odbc
ctest suite, generates fresh fixture tables, runs a probe matrix, and writes a
dated report that is compared with the previous one.

It exists so each ODBC-0xx step (by Claude or Codex) can be inspected the same
way and compared with the step before it, and so it can grow into the driver's
regression gate.

## When to run it

- **After every ODBC-0xx step, before its commit** (whoever wrote the step,
  Codex or Claude). Commit the new report with the step; the report is the
  step's measured before/after. Pointer from the hand-off:
  `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` section 12.4.
- When a reviewer (or Derald) wants to see what the driver does right now.
- Owner of record `member.derald`; harness author `member.ai.claude`
  (2026-12-03); the driver itself is AIF-177, steward `member.ai.codex`.

## Run it

```powershell
cd D:\code\ccode
& 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\odbc_inspect\Invoke-OdbcInspection.ps1 -Label 'ODBC-009'
```

- Needs Visual Studio 2022 C++ tools, CMake, and 64-bit PowerShell 7. The
  default `pwsh` on Grimwood is the 32-bit build, which cannot load an x64
  driver (IM003, system error 193). The script relaunches itself in 64-bit
  PowerShell if started from 32-bit.
- **From Explorer, double-click `Run-OdbcInspection.cmd`**, not the `.ps1`. It
  runs the harness in 64-bit PowerShell 7 with no profile, from any folder, and
  keeps the window open until you press a key. Arguments pass through
  (`Run-OdbcInspection.cmd -Label ODBC-012`). Opening the `.ps1` itself from
  Explorer ("Open with PowerShell 7") also works now: the script notices it was
  started by Explorer, relaunches itself and waits for Enter. Before that fix
  the window closed the moment the run ended, so any result or error vanished
  (2026-12-03, run `run-20261203-185607`: its probes completed with the same
  results as the good runs, then it stopped before writing a report; the error,
  if any, was lost with the window, and a rerun from the CLI passed).
- First run builds in about 1-2 minutes; later runs are incremental.
- Report: `tools/odbc_inspect/reports/ODBC_INSPECTION_<yyyyMMdd-HHmmss>.md`
  (read this one) plus a `.json` twin (the next run compares against it).
- Console: one line per probe, then the gate summary. Exit 0 = gate passed.

Useful switches: `-SkipBuild` (reuse the existing build), `-SkipCtest`,
`-Keyed` (fixture tables with a primary key, for `-Only 'write.*'` and `'txn.*'`),
`-Only 'type.*'` (a subset of probes), `-NoReport` (gate only, nothing written
to reports), `-ReportDir <dir>` (write somewhere else, e.g. for a scratch run).

## What it does, in order

1. Configures `tools/odbc_inspect` into `build-odbc-inspect` (gitignored). That
   project `add_subdirectory()`s `bindings/odbc` unchanged and adds the fixture
   generator. Nothing in `bindings/odbc` is edited.
2. Runs the bindings/odbc ctest suite in that build.
3. Fingerprints the source: branch, HEAD, and a sha256 of every uncommitted
   file under the driver's sources, so a report says exactly which code it saw.
4. Generates fixture tables with `odbc_inspect_fixture` into a fresh run
   folder: a mini ERP set (customers, orders, lines, items), NULL vs blank and
   a value above 32 bits, and one table per column type (decimal, date, blank
   date, logical, integer, currency, float, double, memo, memo-not-selected).
5. Runs `OdbcProbeRunner.ps1` in a child 64-bit process. It registers the
   driver for THAT PROCESS ONLY (volatile HKCU scratch key plus
   RegOverridePredefKey, the same technique as
   `bindings/odbc/tests/connection_test.cpp`): nothing is installed and no DSN
   is created. It drives the raw ODBC API (`OdbcProbe.cs`) so a probe sees the
   driver, not a client library's workarounds, plus one .NET
   System.Data.Odbc probe to show what an ordinary client sees.
6. Checks that every fixture file is byte-identical afterwards and that the
   scratch registry key is gone.
7. Judges every probe, compares with the newest previous report, and writes
   the report.

## The probe matrix (`probes.psd1`)

Each probe states what CORRECT ODBC behaviour looks like (`Want`), not what the
driver does today. Verdicts:

| Verdict | Meaning | Gate |
|---|---|---|
| PASS | meets Want | passes |
| KNOWN-GAP | misses Want, marked `Known = 'gap'` with a `GapNote` | passes |
| GAP-CLOSED | meets Want but still marked as a gap | passes, flagged: delete the `Known` line |
| FAIL | misses Want and is not a known gap | **fails** |
| SKIP | a fixture table could not be created | passes, flagged |

So closing a gap flips KNOWN-GAP to GAP-CLOSED, and removing its `Known` line
turns that probe into a regression guard. A regression (a probe that met Want
in the previous report and now misses) is listed at the top of the report.

To add a probe: add a hashtable to `probes.psd1` (the header comment lists the
kinds and Want keys). If it needs a new table, add it to `fixture_gen.cpp`.

## Regression gate

The build directory also registers the matrix as a ctest:

```powershell
cd D:\code\ccode
ctest --test-dir build-odbc-inspect -C Release -R odbc_inspection_matrix --output-on-failure
```

It runs the matrix with `-SkipBuild -SkipCtest -NoReport` against the DLL just
built, and fails on any FAIL verdict, changed fixture byte, or surviving
registry key. Running plain `ctest --test-dir build-odbc-inspect -C Release`
runs the bindings/odbc suite and the matrix together. Promoting it into
`bindings/odbc/CMakeLists.txt` itself, or into REGRESSION RUN, is a later,
reviewed step; this harness deliberately leaves bindings/odbc untouched.

## The ODBC driver regression (both flavors, one verdict)

`Invoke-OdbcRegression.ps1` runs this harness once per flavor (nolmdb, then lmdb) and writes one summary whose last line is `ODBC_REGRESSION_VERDICT: PASS` or `FAIL`. Reports go to `build-odbc-regression\reports\<flavor>` (gitignored), so a regression run never dirties the tree.

```powershell
cd D:\code\ccode
& 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\odbc_inspect\Invoke-OdbcRegression.ps1
```

It is registered as `REGRESSION RUN ODBC_DRIVER` (explicit-run, group ODBC_DRIVER). The spec shells out to the script and `validate_odbc_driver()` grades the summary, which must name both flavors as PASS. Like PKDURABLE it needs `DOTTALK_ALLOW_HOST_COMMANDS=1` and a live `USER GRANT host.shell TO member.ai.regression` (grants expire).

Probe groups added 2026-12-07: `fetchscroll.*` (SQLFetchScroll NEXT as DBeaver reads, HY106 for other orientations), `catalog.foreignkeys*` / `catalog.procedure*` (empty standard ODBC 3 result sets), and `cascade.*`. The cascade probes run on a fresh copy of `dottalkpp/data/SYSTEMS/CASCADE_ERP/dbf` (`data\cascade` in the run folder; probe key `Root`). They check that all 43 row counts equal the bundle's SQLite carrier (`cascade_oracle.py`) and that the GL journal balances at 14,794.75. New Want keys: `ColumnNames` (ordered result-set column names) and `NoCell` (no kept cell equals the value).

## Files

| File | Role |
|---|---|
| `Invoke-OdbcInspection.ps1` | orchestrator: build, ctest, fingerprint, fixtures, verdicts, report, exit code |
| `Invoke-OdbcRegression.ps1` | both flavors, one summary and verdict; REGRESSION RUN ODBC_DRIVER's child |
| `cascade_oracle.py` | Cascade row-count oracle from the SQLite carrier |
| `OdbcProbeRunner.ps1` | child process: process-local driver registration, runs the probes, raw JSON |
| `OdbcProbe.cs` | raw ODBC 3 client over odbc32.dll (compiled at run time by Add-Type) |
| `probes.psd1` | the probe matrix |
| `fixture_gen.cpp` | writes the fixture tables through the engine (`odbc_inspect_fixture`) |
| `Remove-OldInspectionRuns.ps1` | removes old run folders; called at the start of every run |
| `Test-InspectionRunCleanup.ps1` | checks that cleanup on throwaway folders (ctest `odbc_inspection_cleanup`) |
| `CMakeLists.txt` | separate build project and the `odbc_inspection_matrix` ctest |
| `reports/` | dated reports; commit the ones that mark an ODBC-0xx step |
| `Test-ExcelPowerQuery.ps1` | drives a hidden Excel through COM over the INSTALLED driver: a Power Query query, refresh, saved workbook (not part of the gate) |
| `Test-KeyClients.ps1` | checks one driver file, installed or not, through .NET, Access (DAO) and Excel: a write that repeats a key is refused `23000`, and a number may start with its point. Uses its own test table and a temporary user DSN (not part of the gate) |
| `clients/` | WM-11: .NET, Access (DAO) and LibreOffice (headless) driven against the driver; see `clients/README.md` (not part of the gate) |

## Residue per run

`build-odbc-inspect/inspection-work/run-<stamp>/` (fixtures, raw JSON, logs)
and `build-odbc-inspect/ctest-work/`. Both are under the gitignored build
directory. An lmdb run (`build-odbc-inspect-lmdb`) is about 1 GB, so each run
first removes older ones: it keeps the newest two, itself included, and every
run named under `docs/manuals` (owner ruling 2026-12-26 PT). Runs named in a
committed file under `reports/` or `labtalk/proofs` are kept too, so evidence
stays checkable; an uncommitted report does not count, because every plain run
writes one. `-KeepRuns 5` keeps more. Only runs with an `auto-cleanup.txt` file are removed: delete that file to
keep a run. Runs made before this rule have none and stay until someone deletes them. The volatile registry key is removed on
exit and cannot outlive the logon session.
