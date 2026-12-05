# WM-9 (AIF-177): a driver write crashed after its decision, then the CLI opens the table.
# Needs the inspection harness build (build-odbc-inspect) and a CLI build.
param([string]$Tag = 'run', [string]$CrashAt = 'decision')
Set-Location D:\code\ccode
$src = Get-ChildItem build-odbc-inspect\inspection-work -Directory | Sort-Object Name | Select-Object -Last 1
$src = Join-Path $src.FullName 'data'
$d = Join-Path $env:TEMP "wm9cli_$Tag"
Remove-Item $d -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $d | Out-Null
Copy-Item "$src\t_ix.*" $d
$fx = 'D:\code\ccode\build-odbc-inspect\Release\odbc_inspect_fixture.exe'
$env:X64BASE_ODBC_TEST_CRASH_AT = $CrashAt
& $fx --crash-write $d "UPDATE t_ix SET NAME = 'zulu' WHERE ID >= 2"
"crash child exit $LASTEXITCODE (at $CrashAt)"
Remove-Item Env:X64BASE_ODBC_TEST_CRASH_AT
"files after crash: " + ((Get-ChildItem $d -File).Name -join ', ')
$dd = $d -replace '\\', '/'
$lines = @('SET ECHO OFF', 'STOP_ON_ERROR OFF', "USE $dd/t_ix", "SET INDEX TO $dd/t_ix.cnx", 'SET ORDER TAG NAME',
  'GO TOP', '? "CLI_after_crash_name_top: " + ALLTRIM(NAME)', 'LIST', 'CLOSE ALL')
./datarun.ps1 -CommandLines $lines 2>&1 | Where-Object { $_ -match '^\.|^ +\d|USE:|CNX|ORDER|CLI_after|record' }
"files after CLI: " + ((Get-ChildItem $d -File).Name -join ', ')
