# x64base ODBC driver (AIF-177)

Experimental ODBC driver for x64base tables: SQL SELECT over every supported
format, and since the first write release (2026-12-05, WM-1..WM-9) INSERT,
UPDATE and DELETE on x64 tables, autocommit or manual transactions, with index
maintenance and crash recovery. There is no installer. What it does for a
user: `docs/manuals/user/odbc.md`. What changed in each release:
`RELEASE_NOTES.md`. The contract: `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`.

The paragraphs below describe how to build and test it. Some of them date from
the read-only spike; where they say "read-only" they mean a read-only
connection, which is still the default.

Build target: standalone Windows x64, index NONE, native xbase/memo libraries.
Uses the repository's source lists and generated build-vector authority. The
SQL core's sources come from `cmake/X64baseSqlselCore.cmake`, the one list the
CLI build also checks against (WM-3e).
Visual Studio 2022 C++ tools, Windows SDK and CMake are required. No downloads
or external packages are required by this isolated target.

The CLI build's CTest `odbc_driver_build_and_test` builds this project from the
same commit into `build/odbc-check` and runs its three tests, so the usual way
to build and test the driver is:

```powershell
cd D:/code/ccode
ctest --test-dir build -C Release -R odbc_driver_build_and_test --output-on-failure
```

The older standalone `build-odbc-spike` tree is retired (WM-3e, 2026-12-04);
configure `-S bindings/odbc` into a build folder of your own only to work on
the driver alone.

The test exclusively creates a uniquely named x64odbc-spike-* directory under
the process temporary directory. It creates real X64 DBFs through native engine
APIs, interleaves exact rows across roots, verifies cursor ownership and error
codes, verifies values above 32-bit range, and compares main fixture bytes.
Success removes that test-owned directory; failure reports and retains it.

The second test loads Release/x64base_odbc.dll through Windows odbc32.dll.
Windows rejected an unregistered absolute DLL path in DRIVER. The harness uses
a unique volatile scratch registry key and RegOverridePredefKey for its own
process. It restores the normal view and verifies scratch-key removal; it never
installs a user/machine ODBC driver or DSN. A crash may leave a volatile scratch
key until logoff, and failed test directories are retained for diagnosis.
The empty HKCU/Software/x64base/ODBCConnectionTests parent may remain.

Connection syntax for the harness: DRIVER={x64base-connection-test};DATABASE={root};
The name exists only in the harness's registry view. A normal external client
cannot use it without a future reviewed installation step.
CTest writes an opt-in API-entry trace to odbc-driver-trace.log in its build folder;
only API names and opaque handles are logged, never connection strings.

The session opens native disk DBFs with DbArea::OpenMode::ReadOnly and exposes
no mutating API. The test verifies Windows read-only file access, rejected native
mutations, byte stability and sibling writer lock preservation. This is not a
security sandbox; root containment checks are preliminary
and do not establish security against racing path/reparse-point changes. Use
only disposable fixtures. See the complete experimental contract:
`docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`.

Write mode (2026-12-05): a connection with `ACCESS=READWRITE` writes through
the same SQL core, buffer, journal and locks as the CLI; the read-only
statements above hold for every other connection. Production security,
an installer and wider client compatibility remain open gates. The full probe
matrix is `tools/odbc_inspect/Invoke-OdbcInspection.ps1` (64-bit pwsh).
