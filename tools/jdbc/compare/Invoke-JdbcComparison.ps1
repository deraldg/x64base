# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: the entry point of the CLI / ODBC / JDBC comparison (one verdict, one summary file)
# project: project.x64base.jdbc
# lane: AIF-196
# owner: member.derald
# status: experimental
# invoked_by: dottalkpp/data/scripts/jdbc_compare_regression.dts (REGRESSION RUN JDBC_COMPARE)

<#
.SYNOPSIS
  Asks the CLI, the ODBC driver and the JDBC driver the same questions and
  compares the answers.
.DESCRIPTION
  1. Runs tools\odbc_inspect\Invoke-OdbcInspection.ps1 (nolmdb): it builds the
     ODBC driver, makes the fixture tables and a copy of Cascade, and judges the
     ODBC answers against probes.psd1.
  2. Reads every Cascade table whole through the same ODBC driver.
  3. jdbc_compare.py compiles the JDBC driver from the tree, starts a scratch
     x64base_sqld over the same tables (own login catalog, own port, read-only),
     asks it the same questions over JDBC, asks the CLI, and compares.
  4. Runs the JDBC driver's write tests (WriteTest in bindings/jdbc, the write.* and
     txn.* probes) against a second scratch server that writes only to its own copies.
  Nothing is installed. The house server on port 8766, its config and the house
  login catalog are not used. Every table read is a copy.

  Needs what the ODBC regression needs, a JDK 11 or newer (JAVA_HOME or PATH),
  Maven (mvn on PATH), and .\build.ps1 -Target x64base_sqld,sqld_test_host.

  The summary is deleted first and written last, so a summary on disk belongs to
  a run that finished. Its last line is JDBC_COMPARE_VERDICT: PASS or FAIL.
  Exit code: 0 PASS, 1 a difference that is not accepted, 2 not run.
.EXAMPLE
  cd D:\code\ccode
  & 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\jdbc\compare\Invoke-JdbcComparison.ps1
#>
param(
  [string]$Summary = '',
  [string]$WorkDir = '',
  [string]$BuildDir = '',       # the house build that holds x64base_sqld and sqld_test_host
  [string]$OdbcBuildDir = '',   # default: the ODBC inspection's own
  [string]$CliExe = '',
  [switch]$SkipBuild            # use the ODBC driver already built
)
$ErrorActionPreference = 'Stop'
$onWin = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
$pwsh64 = if ($onWin) { 'C:\Program Files\PowerShell\7\pwsh.exe' } else { (Get-Command pwsh).Source }
if (-not [Environment]::Is64BitProcess -or $PSVersionTable.PSVersion.Major -lt 7) {
  if (-not (Test-Path $pwsh64)) { Write-Host "The JDBC comparison needs 64-bit PowerShell 7; $pwsh64 was not found."; exit 2 }
  $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath)
  foreach ($k in $PSBoundParameters.Keys) {
    $v = $PSBoundParameters[$k]
    if ($v -is [System.Management.Automation.SwitchParameter]) { if ($v.IsPresent) { $argList += "-$k" } } else { $argList += "-$k"; $argList += "$v" }
  }
  & $pwsh64 @argList
  exit $LASTEXITCODE
}
function Stop-NotRun([string]$why) { Write-Host "JDBC comparison: NOT RUN -- $why"; exit 2 }

$here = $PSScriptRoot
$root = (& git -C $here rev-parse --show-toplevel).Trim()
$inspect = Join-Path $root 'tools/odbc_inspect'
if (-not $WorkDir) { $WorkDir = Join-Path $root 'build-jdbc-compare' }
if (-not $BuildDir) { $BuildDir = Join-Path $root 'build' }
if (-not $OdbcBuildDir) { $OdbcBuildDir = Join-Path $root 'build-odbc-inspect' }
if (-not $CliExe) { $CliExe = if ($onWin) { Join-Path $root 'dottalkpp/bin/dottalkpp.exe' } else { Join-Path $BuildDir 'src/dottalkpp' } }
# REGRESSION RUN JDBC_COMPARE names the file it will grade before the shell-out.
if (-not $Summary -and $env:X64BASE_JDBC_COMPARE_SUMMARY) { $Summary = $env:X64BASE_JDBC_COMPARE_SUMMARY }
if (-not $Summary) { $Summary = Join-Path $WorkDir 'JDBC_COMPARE_SUMMARY.txt' }
$Summary = [IO.Path]::GetFullPath($Summary, (Get-Location).Path)
New-Item -ItemType Directory -Force $WorkDir, (Split-Path $Summary) | Out-Null
Remove-Item -LiteralPath $Summary -Force -ErrorAction SilentlyContinue
if (Test-Path -LiteralPath $Summary) { Stop-NotRun "cannot remove the old summary $Summary" }

$sqld = Join-Path $BuildDir $(if ($onWin) { 'Release/x64base_sqld.exe' } else { 'x64base_sqld' })
$testHost = Join-Path $BuildDir $(if ($onWin) { 'Release/sqld_test_host.exe' } else { 'sqld_test_host' })
$dll = Join-Path $OdbcBuildDir $(if ($onWin) { 'odbc/Release/x64base_odbc.dll' } else { 'odbc/libx64base_odbc.so' })
$py = Join-Path $root $(if ($onWin) { '.venv312/Scripts/python.exe' } else { '.venv312/bin/python' })
if (-not $onWin -and -not (Test-Path $py)) { $py = (Get-Command python3).Source }
foreach ($p in $sqld, $testHost) { if (-not (Test-Path $p)) { Stop-NotRun "$p is missing; run .\build.ps1 -Target x64base_sqld,sqld_test_host" } }
if (-not (Test-Path $CliExe)) { Stop-NotRun "$CliExe is missing; run .\datarun.ps1 once" }
if (-not (Test-Path $py)) { Stop-NotRun "$py is missing; run .\make_venv.ps1" }
$javaHome = @()
if ($env:JAVA_HOME -and (Test-Path (Join-Path $env:JAVA_HOME 'bin'))) { $javaHome = @('--java-home', $env:JAVA_HOME) }
elseif (-not (Get-Command javac -ErrorAction SilentlyContinue)) { Stop-NotRun 'no JDK: set JAVA_HOME or put javac on PATH' }
$mvn = Get-Command mvn -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $mvn) { Stop-NotRun 'no Maven: put mvn on PATH' }
# A server older than its source would be compared as if it were today's.
$newest = Get-ChildItem (Join-Path $root 'src/sqld'), (Join-Path $root 'src/session'), (Join-Path $root 'src/cli/sqlsel_statement.cpp') -Recurse -File -Include *.cpp, *.hpp |
          Sort-Object LastWriteTimeUtc | Select-Object -Last 1
if ((Get-Item $sqld).LastWriteTimeUtc -lt $newest.LastWriteTimeUtc) { Stop-NotRun "x64base_sqld is older than $($newest.Name); run .\build.ps1 -Target x64base_sqld,sqld_test_host" }
if ($onWin) {   # the test server's DLLs, as sqld_smoke finds them
  $env:PATH = (@((Join-Path $BuildDir 'Release'), (Join-Path $BuildDir 'vcpkg_installed/x64-windows/bin'), (Join-Path $root 'dottalkpp/bin')) -join ';') + ';' + $env:PATH
}

Write-Host '==== ODBC driver, fixture tables and ODBC answers ===='
$odbcWork = Join-Path $WorkDir 'odbc'
$reports = Join-Path $WorkDir 'odbc-reports'
if (Test-Path $reports) { Remove-Item -LiteralPath $reports -Recurse -Force }
$a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $inspect 'Invoke-OdbcInspection.ps1'), '-Flavor', 'nolmdb',
       '-Label', 'JDBC comparison', '-ReportDir', $reports, '-SkipCtest', '-WorkDir', $odbcWork, '-BuildDir', $OdbcBuildDir, '-CliExe', $CliExe)
if ($SkipBuild) { $a += '-SkipBuild' }
& $pwsh64 @a
# Exit 1 is a probe that misses its Want. ODBC_DRIVER grades all of them; here only the
# compared ones matter, and jdbc_compare.py fails on each of those it finds in the report.
$report = Get-ChildItem $reports -Filter 'ODBC_INSPECTION_*.json' -ErrorAction SilentlyContinue | Select-Object -Last 1
if ($LASTEXITCODE -gt 1 -or -not $report) { Stop-NotRun "the ODBC inspection did not finish (exit $LASTEXITCODE)" }
$run = (Get-ChildItem $odbcWork -Directory -Filter 'run-*' | Sort-Object Name | Select-Object -Last 1).FullName
$oracle = Join-Path $run 'cascade_oracle.json'
if (-not (Test-Path $oracle)) { Stop-NotRun 'the Cascade bundle or its SQLite carrier is missing' }

$probeJson = Join-Path $WorkDir 'probes.json'
$probes = (Import-PowerShellDataFile -Path (Join-Path $inspect 'probes.psd1') -SkipLimitCheck).Probes
ConvertTo-Json @($probes) -Depth 8 | Set-Content $probeJson -Encoding utf8
$compare = Join-Path $here 'jdbc_compare.py'
& $py $compare plan --work $WorkDir --probes $probeJson --oracle $oracle
if ($LASTEXITCODE -ne 0) { Stop-NotRun 'the question list could not be written' }

Write-Host '==== every Cascade table, whole, over ODBC ===='
$tables = Join-Path $WorkDir 'tables.json'
Remove-Item $tables -ErrorAction SilentlyContinue
& $pwsh64 -NoProfile -ExecutionPolicy Bypass -File (Join-Path $inspect 'OdbcProbeRunner.ps1') -Dll (Resolve-Path $dll).Path -Data (Join-Path $run 'data') `
  -ProbeFile (Join-Path $WorkDir 'tables.psd1') -OutJson $tables -KeepRows 1000000
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $tables)) { Stop-NotRun 'the whole-table read over ODBC failed' }

Write-Host '==== the JDBC write tests, on scratch copies ===='
# A copy of the test project, so its output and its scratch tables stay in this work folder.
$tests = Join-Path $WorkDir 'write-tests'
if (Test-Path $tests) { Remove-Item -LiteralPath $tests -Recurse -Force }
$project = Join-Path $tests 'bindings/jdbc'
$ext = if ($onWin) { '.exe' } else { '' }
$odbcBin = Join-Path $OdbcBuildDir $(if ($onWin) { 'Release' } else { '.' })
New-Item -ItemType Directory -Force (Join-Path $project 'target'), (Join-Path $tests 'tools/odbc_inspect'),
  (Join-Path $tests 'build/Release'), (Join-Path $tests 'build-odbc-inspect/Release') | Out-Null
Copy-Item (Join-Path $root 'bindings/jdbc/pom.xml') $project
Copy-Item (Join-Path $root 'bindings/jdbc/src') $project -Recurse
Copy-Item (Join-Path $inspect 'probes.psd1') (Join-Path $tests 'tools/odbc_inspect')
# The names ScratchHost.java looks for, on every platform.
$programs = [ordered]@{
  $sqld = 'build/Release/x64base_sqld.exe'; $testHost = 'build/Release/sqld_test_host.exe'
  (Join-Path $odbcBin "odbc_inspect_fixture$ext") = 'build-odbc-inspect/Release/odbc_inspect_fixture.exe'
  (Join-Path $odbcBin "jdbc_fixture$ext") = 'bindings/jdbc/target/fixture.exe'
}
foreach ($p in $programs.Keys) {
  if (-not (Test-Path $p)) { Stop-NotRun "$p is missing; run this without -SkipBuild" }
  Copy-Item $p (Join-Path $tests $programs[$p])
}
$oldRoot = $env:X64BASE_JDBC_BUILD_ROOT
$env:X64BASE_JDBC_BUILD_ROOT = (Resolve-Path $tests).Path
try {
  & $mvn.Source '-B' '-ntp' '-f' (Join-Path $project 'pom.xml') 'test' '-Dtest=WriteTest' 2>&1 |
    Out-File (Join-Path $WorkDir 'write-tests.log')
} finally { $env:X64BASE_JDBC_BUILD_ROOT = $oldRoot }
# A failed test is a difference, which jdbc_compare.py reports. No report is no run.
$writes = Join-Path $project 'target/surefire-reports/TEST-org.x64base.jdbc.WriteTest.xml'
if (-not (Test-Path $writes)) { Stop-NotRun "the write tests gave no report; read $(Join-Path $WorkDir 'write-tests.log')" }

Write-Host '==== JDBC and the CLI, then the comparison ===='
& $py $compare run --work $WorkDir --probes $probeJson --run $run --report $report.FullName --sqld $sqld --host $testHost --cli $CliExe --writes $writes --summary $Summary @javaHome
exit $LASTEXITCODE
