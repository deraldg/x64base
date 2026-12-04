# x64base ODBC native-session spike (AIF-177)

Experimental native adapter and development ODBC DLL. Native tests exercise
disposable x64-format tables; the Driver Manager test exercises connections and
handles. There is no SQL execution, query result binding, installer or release.

Build target: standalone Windows x64, index NONE, native xbase/memo libraries.
Uses the repository's source lists and generated build-vector authority.
Visual Studio 2022 C++ tools, Windows SDK and CMake are required. No downloads
or external packages are required by this isolated target.

```powershell
Push-Location D:/code/ccode
try {
  cmake -S bindings/odbc -B build-odbc-spike -G "Visual Studio 17 2022" -A x64
  if ($LASTEXITCODE -ne 0) { throw 'Configure failed' }
  cmake --build build-odbc-spike --config Release --target odbc_session_test x64base_odbc odbc_connection_test --parallel 4
  if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
  ctest --test-dir build-odbc-spike -C Release --output-on-failure
  if ($LASTEXITCODE -ne 0) { throw 'ODBC tests failed' }
} finally { Pop-Location }
```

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
CTest writes an opt-in API-entry trace to build-odbc-spike/odbc-driver-trace.log;
only API names and opaque handles are logged, never connection strings.

The session opens native disk DBFs with DbArea::OpenMode::ReadOnly and exposes
no mutating API. The test verifies Windows read-only file access, rejected native
mutations, byte stability and sibling writer lock preservation. This is not a
security sandbox; root containment checks are preliminary
and do not establish security against racing path/reparse-point changes. Use
only disposable fixtures. See the complete experimental contract:
`docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`.

Next: SQLsel's explicit context/result seam and read-only ODBC execution.
SQL transaction isolation,
same-file write lock lifetime, production security and client compatibility
remain open gates. Existing CLI source was not changed; shared engine consumers
must rebuild because the additive access-mode field changes DbArea's layout.
