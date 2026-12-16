# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: ODBC driver regression entry point (both flavors, one verdict)
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# invoked_by: dottalkpp/data/scripts/odbc_driver_regression.dts (REGRESSION RUN ODBC_DRIVER)

<#
.SYNOPSIS
  The ODBC driver regression: Invoke-OdbcInspection.ps1 once per flavor
  (nolmdb, then lmdb), one combined verdict, one summary file.
.DESCRIPTION
  Each flavor run builds its driver from the working tree, runs the
  bindings/odbc ctest suite, generates fresh fixtures plus a copy of the
  Cascade ERP tables, runs the probe matrix (probes.psd1) through the Windows
  Driver Manager and writes a dated report. Nothing is installed, no DSN is
  created and the installed drivers in C:\ProgramData\x64base\odbc are not
  touched.

  The summary file is deleted first and written last (through a temporary
  name), so a summary on disk always belongs to a run that finished. Its last
  line is ODBC_REGRESSION_VERDICT: PASS or FAIL. REGRESSION RUN ODBC_DRIVER
  grades that file.

  Exit code: 0 = every flavor's gate passed; 1 = a flavor failed; 2 = the
  harness could not run.

  Reports go to build-odbc-regression\reports\<flavor> (gitignored, so a
  regression run never dirties the tree). Pass -ReportDir to write elsewhere,
  for example tools\odbc_inspect\reports when a step's report is committed.
.EXAMPLE
  cd D:\code\ccode
  & 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\odbc_inspect\Invoke-OdbcRegression.ps1
#>
param(
  [string]$Summary = '',
  [string]$ReportDir = '',
  [string[]]$Flavors = @('nolmdb', 'lmdb'),
  [switch]$SkipBuild,
  [string]$CliExe = ''   # AIF-203 L4: the CLI the CliSetup probes run (Linux has no staged dottalkpp\bin copy)
)
$ErrorActionPreference = 'Stop'
# AIF-203: Windows test that also works in Windows PowerShell 5.1 (no $IsWindows there).
$onWin = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
$pwsh64 = if ($onWin) { 'C:\Program Files\PowerShell\7\pwsh.exe' } else { (Get-Command pwsh).Source }

# 64-bit PowerShell 7 or relaunch: REGRESSION's `!` starts Windows PowerShell,
# and the Grimwood default pwsh is 32-bit; neither can load an x64 driver.
if (-not [Environment]::Is64BitProcess -or $PSVersionTable.PSVersion.Major -lt 7) {
  if (-not (Test-Path $pwsh64)) { Write-Host "ODBC regression needs 64-bit PowerShell 7; $pwsh64 was not found."; exit 2 }
  $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath)
  foreach ($k in $PSBoundParameters.Keys) {
    $v = $PSBoundParameters[$k]
    if ($v -is [System.Management.Automation.SwitchParameter]) { if ($v.IsPresent) { $argList += "-$k" } }
    elseif ($v -is [array]) { $argList += "-$k"; $argList += ($v -join ',') }
    else { $argList += "-$k"; $argList += "$v" }
  }
  & $pwsh64 @argList
  exit $LASTEXITCODE
}
$Flavors = @($Flavors | ForEach-Object { $_ -split ',' } | Where-Object { $_ })

$here = $PSScriptRoot
$root = (& git -C $here rev-parse --show-toplevel).Trim()
if ($onWin) { $root = $root -replace '/', '\' }
$work = Join-Path $root 'build-odbc-regression'
# REGRESSION RUN ODBC_DRIVER names the file it will grade (the engine's TMP
# slot) in X64BASE_ODBC_REGRESSION_SUMMARY before the shell-out.
if (-not $Summary -and $env:X64BASE_ODBC_REGRESSION_SUMMARY) { $Summary = $env:X64BASE_ODBC_REGRESSION_SUMMARY }
if (-not $Summary)   { $Summary   = Join-Path $work 'ODBC_REGRESSION_SUMMARY.txt' }
if (-not $ReportDir) { $ReportDir = Join-Path $work 'reports' }
if (-not [IO.Path]::IsPathRooted($Summary)) { $Summary = Join-Path (Get-Location) $Summary }
New-Item -ItemType Directory -Force (Split-Path $Summary) | Out-Null
Remove-Item -LiteralPath $Summary -Force -ErrorAction SilentlyContinue
if (Test-Path -LiteralPath $Summary) { Write-Host "ODBC regression: cannot remove the old summary $Summary"; exit 2 }

$lines = [System.Collections.Generic.List[string]]::new()
$lines.Add('ODBC_REGRESSION v1')
$lines.Add("STARTED $(Get-Date -Format o) on $(if ($onWin) { $env:COMPUTERNAME } else { [Environment]::MachineName })")
$lines.Add("SOURCE $((& git -C $root rev-parse --abbrev-ref HEAD).Trim()) @ $((& git -C $root rev-parse --short HEAD).Trim())")
$allPass = $true
foreach ($f in $Flavors) {
  $dir = Join-Path $ReportDir $f
  New-Item -ItemType Directory -Force $dir | Out-Null
  $before = @(Get-ChildItem $dir -Filter 'ODBC_INSPECTION_*.md' -ErrorAction SilentlyContinue | ForEach-Object FullName)
  Write-Host "==== ODBC regression: flavor $f ===="
  $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $here 'Invoke-OdbcInspection.ps1'),
         '-Flavor', $f, '-Label', "ODBC regression $f", '-ReportDir', $dir)
  if ($SkipBuild) { $a += '-SkipBuild' }
  if ($CliExe) { $a += @('-CliExe', $CliExe) }
  & $pwsh64 @a
  $rc = $LASTEXITCODE
  $report = Get-ChildItem $dir -Filter 'ODBC_INSPECTION_*.md' -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -notin $before } | Sort-Object Name | Select-Object -Last 1
  $gate = if ($report) { (Get-Content $report.FullName | Where-Object { $_ -match '^\*\*gate ' } | Select-Object -First 1) -replace '\*', '' } else { '' }
  $ok = ($rc -eq 0) -and $report -and ($gate -like 'gate PASS*')
  if (-not $ok) { $allPass = $false }
  $why = if ($ok) { '' } elseif (-not $report) { ' (no new report written)' } elseif ($rc -ne 0) { " (exit $rc)" } else { ' (gate line is not PASS)' }
  $lines.Add("FLAVOR ${f}: $(if ($ok) { 'PASS' } else { 'FAIL' })$why exit=$rc $gate")
  $lines.Add("REPORT ${f}: $(if ($report) { $report.FullName } else { '-' })")
}
$lines.Add("FINISHED $(Get-Date -Format o)")
$lines.Add("ODBC_REGRESSION_VERDICT: $(if ($allPass) { 'PASS' } else { 'FAIL' })")
$tmp = "$Summary.partial"
$lines | Set-Content -LiteralPath $tmp -Encoding utf8
Move-Item -LiteralPath $tmp -Destination $Summary -Force
Write-Host ''
$lines | ForEach-Object { Write-Host $_ }
exit $(if ($allPass) { 0 } else { 1 })
