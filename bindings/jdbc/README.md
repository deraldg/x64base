# JDBC tests

From the repository root run `mvn -B -ntp -f bindings/jdbc/pom.xml test` with JDK 11
or newer. The protocol vectors, fake peers and parameter tests need no server.
Live tests skip unless one of the configurations below is supplied.
The driver and test suite use no native bridge.

## Reproduce the live cases on Windows

Use an existing x64 Release server build. The optional fixture utility runs once
outside Maven to create the test database using the same helpers as ODBC.
In an x64 VS 2022 Developer PowerShell, starting at the repository root, use
the following commands for a build with the index and LMDB libraries enabled.
Adjust `$build` to your build folder. Use a fresh output directory on each run.

```powershell
$root = $PWD.Path
$build = "$root/build"
$env:PATH = "$build/Release;$build/vcpkg_installed/x64-windows/bin;$env:PATH"
New-Item -ItemType Directory -Force bindings/jdbc/target | Out-Null
Push-Location bindings/jdbc/target
try {
    cl.exe /nologo /std:c++20 /EHsc /MD /DNDEBUG /DNOMINMAX /DDOTTALK_HAS_XINDEX=1 /DDOTTALK_WITH_INDEX=1 `
        /I"$root" /I"$root/include" /I"$build/generated" /I"$build/vcpkg_installed/x64-windows/include" `
        ../src/test/fixtures/fixture.cpp /link "$build/src/xbase/Release/xbase.lib" `
        "$build/src/memo/Release/memo.lib" "$build/src/xindex/Release/xindex.lib" `
        "$build/src/Release/dottalk_inx_payload.lib" "$build/vcpkg_installed/x64-windows/lib/lmdb.lib" `
        "$build/vcpkg_installed/x64-windows/lib/libsodium.lib" ws2_32.lib advapi32.lib
    if ($LASTEXITCODE) { throw 'Fixture build failed' }
    ./fixture.exe fixtures
    if ($LASTEXITCODE) { throw 'Fixture creation failed or directory already exists' }
} finally { Pop-Location }
```

## Full live suite including writes

After building `target/fixture.exe` as above, set the root containing the
Release builds of sqld, sqld_test_host and odbc_inspect_fixture. Run from
the repository root with PowerShell 7 (`pwsh` on PATH).

```powershell
$env:X64BASE_JDBC_BUILD_ROOT = $root
$env:PATH = "$build/Release;$build/vcpkg_installed/x64-windows/bin;$root/dottalkpp/bin;$env:PATH"
mvn -B -ntp -f bindings/jdbc/pom.xml test
```

The read suite starts a read-only host for Cascade and fresh JDBC fixtures.
The write suite starts a separate `--write` host with only disposable copies
of keyed ODBC and keyless JDBC fixtures. Both use private accounts and
ephemeral ports. Each run leaves its scratch folders under `target`.
The host resets its copies after each write case. The tests read SQL,
parameters and expected results from `tools/odbc_inspect/probes.psd1`.
They check JDBC-visible results. They do not inspect memo storage internals,
use a network share or emulate ODBC data-at-execution streaming. The share
probe runs its SQL locally, and long parameters are materialized in memory.
JDBC fixes access at login and rolls back on close.

## Existing read-only listener option

With `X64BASE_JDBC_BUILD_ROOT` unset, only the read tests use
`X64BASE_JDBC_TEST_PORT`. Copy `tools/sqld/sqld.example.json` to `bindings/jdbc/target/jdbc2.json`. Set
`127.0.0.1:8767`, `access` to `read_only`, and a private log under `target`.
Keep the example data root and Cascade directory. Add `fixtures` to `databases`
with the absolute path of the new fixtures directory. Use forward slashes in JSON.
Leave the application server on port 8766 alone. The tests include an INSERT
refusal check and require the read-only server. The Windows test account
`member.ai.codex.local` needs `data.sql.read` and its usual local BBS token file.

```powershell
$config = (Resolve-Path bindings/jdbc/target/jdbc2.json).Path
$exe = "$build/Release/x64base_sqld.exe"
./start_sqld.ps1 start -Config $config -Exe $exe
# After confirming this started your own listener:
try {
    $env:X64BASE_JDBC_TEST_PORT = '8767'
    mvn -B -ntp -f bindings/jdbc/pom.xml test
} finally {
    Remove-Item Env:X64BASE_JDBC_TEST_PORT
    ./start_sqld.ps1 stop -Config $config -Exe $exe
}
```

Cascade exercises overlapping queries, row limits, prepared statements, read-only
refusal and JDBC catalog browsing. The live key checks use CASCADE_BOM_Headers
and its relation to CASCADE_Items. The other fixtures exercise nulls, blank
policy, native types, chunked memos, General, timeout and cancellation.

Report a SQL capability as supported only when a live test successfully runs
the SQL a client tool would generate for it.

DatabaseMetaData exposes the connected database as the only catalog, with no
schemas. Tables and columns accept XWP patterns (% and _). Primary keys, indexes
and foreign key lookups use exact table names. Indexes and foreign keys require XWP
1.4 and retain the server's additional X64_* columns. Type information comes
from the driver. XWP 1.2 adds transactions and 1.3 adds generated keys. JDBC escape rewriting is unavailable.
Statement.setEscapeProcessing accepts either setting and leaves SQL unchanged.

Results fetch one batch at a time. Opening another query on the same connection
buffers the unread rows of the previous query. Long cells are assembled in
memory before returning a reader or stream. Set a row limit for large results.
