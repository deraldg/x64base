# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: ODBC inspection harness orchestrator (build, fixtures, probe matrix, dated report, gate)
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
<#
.SYNOPSIS
  Repeatable inspection of the x64base ODBC driver (bindings/odbc) through the
  Windows ODBC Driver Manager. Builds, runs Codex's ctest suite, generates fresh
  fixtures, runs the probe matrix in probes.psd1, writes a dated report, and
  compares it with the previous one.

.DESCRIPTION
  Builds tools/odbc_inspect (which add_subdirectory()s bindings/odbc AS IT
  STANDS, committed or not) into a separate build directory. It never edits
  bindings/odbc. The driver is registered only inside a child process
  (OdbcProbeRunner.ps1); nothing is installed and no DSN is created.

  Exit code: 0 = gate passed; 1 = a probe FAILED, a fixture file changed, the
  scratch registry key survived, or ctest failed; 2 = harness could not run.

.EXAMPLE
  cd D:\code\ccode
  & 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\odbc_inspect\Invoke-OdbcInspection.ps1 -Label 'ODBC-009'
#>
param(
  [string]$Label = '',
  [string]$BuildDir = '',
  [string]$ReportDir = '',
  [string]$WorkDir = '',
  [string]$Dll = '',
  [string]$FixtureExe = '',
  [string]$Only = '',
  [switch]$SkipBuild,
  [switch]$SkipCtest,
  [switch]$NoReport,
  # AIF-196 step 5: fixture tables with a declared primary key (a last field ROW_KEY),
  # as the SQL server needs for a write. For -Only 'write.*' and 'txn.*'; other groups
  # check exact column lists and fail on the extra field.
  [switch]$Keyed,
  # WM-14: which driver flavor to build and probe. lmdb builds into its own
  # folder with the vcpkg toolchain (VCPKG_ROOT, or the main build's), and its
  # CliSetup / CliCheck probes run the LMDB-mode CLI as another process.
  [ValidateSet('nolmdb','lmdb')][string]$Flavor = 'nolmdb',
  [string]$CliExe = '',
  # 2026-12-07: the Cascade ERP bundle whose dbf/*.dbf are copied into the run
  # (data\cascade) for the cascade.* probes, and whose SQLite carrier is their
  # row-count oracle. Missing bundle or python = those probes SKIP.
  [string]$CascadeDir = '',
  # How many run folders to keep, this one included; a run cited by a manual,
  # a committed report or a proof is kept as well (Remove-OldInspectionRuns.ps1).
  [ValidateRange(1, 1000)][int]$KeepRuns = 2
)
$ErrorActionPreference = 'Stop'
# AIF-203: Windows test that also works in Windows PowerShell 5.1 (no $IsWindows there).
$onWin = [Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT
$pwsh64 = if ($onWin) { 'C:\Program Files\PowerShell\7\pwsh.exe' } else { (Get-Command pwsh).Source }   # AIF-203 L4: Linux runs the same harness

# ---- 64-bit, clean host, or relaunch ----------------------------------------
# Relaunch in 64-bit PowerShell 7 with no profile when this is 32-bit PowerShell,
# or when it was opened from Explorer ("Open with PowerShell 7", a double-click):
# that window closes the moment the script ends, so the relaunching window waits
# for Enter and the result stays on screen. Run-OdbcInspection.cmd does the same.
$fromExplorer = try { (Get-Process -Id $PID).Parent.ProcessName -eq 'explorer' } catch { $false }
if (-not [Environment]::Is64BitProcess -or $fromExplorer) {
  if (-not (Test-Path $pwsh64)) {
    Write-Host "This harness needs 64-bit PowerShell 7 and $pwsh64 was not found."
    if ($fromExplorer) { [void](Read-Host 'Press Enter to close') }
    exit 2
  }
  if (-not [Environment]::Is64BitProcess) { Write-Host "32-bit PowerShell detected; relaunching in $pwsh64" }
  $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath)
  foreach ($k in $PSBoundParameters.Keys) {
    $v = $PSBoundParameters[$k]
    if ($v -is [System.Management.Automation.SwitchParameter]) { if ($v.IsPresent) { $argList += "-$k" } } else { $argList += "-$k"; $argList += "$v" }
  }
  & $pwsh64 @argList
  $rc = $LASTEXITCODE
  if ($fromExplorer) { Write-Host ''; [void](Read-Host "Exit code $rc (0 = gate passed). Press Enter to close") }
  exit $rc
}

$here = $PSScriptRoot
$root = (& git -C $here rev-parse --show-toplevel).Trim()
if ($onWin) { $root = $root -replace '/', '\' }
if (-not $BuildDir)  { $BuildDir  = Join-Path $root $(if ($Flavor -eq 'lmdb') { 'build-odbc-inspect-lmdb' } else { 'build-odbc-inspect' }) }
if (-not $CliExe)    { $CliExe    = if ($onWin) { Join-Path $root 'dottalkpp\bin\dottalkpp.exe' } else { Join-Path $root 'dottalkpp/bin-linux/dottalkpp' } }
# The tracked folder is lower case (git: dottalkpp/data/systems/cascade_erp);
# Windows does not care, Linux does.
if (-not $CascadeDir) { $CascadeDir = Join-Path $root 'dottalkpp/data/systems/cascade_erp' }
if (-not $ReportDir) { $ReportDir = Join-Path $here 'reports' }
if (-not $WorkDir)   { $WorkDir   = Join-Path $BuildDir 'inspection-work' }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$run = Join-Path $WorkDir "run-$stamp"
New-Item -ItemType Directory -Force $run | Out-Null
$log = Join-Path $run 'harness.log'
function Say([string]$m) { Write-Host $m; Add-Content -Path $log -Value $m }
function ShortHash([string]$p) { (Get-FileHash $p -Algorithm SHA256).Hash.Substring(0, 16).ToLowerInvariant() }

Say "ODBC inspection $stamp  label='$Label'"
Say "  repo     $root"
Say "  build    $BuildDir  (flavor $Flavor)"

# ---- old runs --------------------------------------------------------------
# First, so the space is free before this run needs it, and so a run that stops
# early still cleans up. A problem here is a warning, never a failed gate.
Set-Content -LiteralPath (Join-Path $run 'auto-cleanup.txt') -Value 'A later ODBC inspection removes this run folder. Delete this file to keep it.'
& (Join-Path $here 'Remove-OldInspectionRuns.ps1') -WorkDir $WorkDir -Root $root -Keep $KeepRuns | ForEach-Object { Say "  $_" }

# ---- build -----------------------------------------------------------------
$build = @{ Ran = $false; Ok = $true; Seconds = 0 }
if (-not $SkipBuild) {
  $t = Get-Date
  Say '  building (cmake configure + Release build) ...'
  $cfg = if ($onWin) { @('-S', $here, '-B', $BuildDir, '-G', 'Visual Studio 17 2022', '-A', 'x64', "-DX64BASE_ODBC_FLAVOR=$Flavor") }
         else { @('-S', $here, '-B', $BuildDir, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', "-DX64BASE_ODBC_FLAVOR=$Flavor") }
  if ($Flavor -eq 'lmdb') {
    $vcpkg = $env:VCPKG_ROOT
    if (-not $vcpkg) {
      $cache = Join-Path $root 'build\CMakeCache.txt'
      if (Test-Path $cache) { $vcpkg = ((Select-String -Path $cache -Pattern '^VCPKG_ROOT:PATH=(.*)$' | Select-Object -First 1).Matches.Groups[1].Value) }
    }
    if (-not $vcpkg) { Say '  the lmdb flavor needs vcpkg: set VCPKG_ROOT'; exit 2 }
    $cfg += "-DCMAKE_TOOLCHAIN_FILE=$vcpkg/scripts/buildsystems/vcpkg.cmake"
  }
  & cmake @cfg *> (Join-Path $run 'cmake-configure.log')
  if ($LASTEXITCODE -ne 0) { Say "  CONFIGURE FAILED; see $run\cmake-configure.log"; exit 2 }
  & cmake --build $BuildDir --config Release --parallel 8 *> (Join-Path $run 'cmake-build.log')
  $build.Ran = $true; $build.Ok = ($LASTEXITCODE -eq 0); $build.Seconds = [int]((Get-Date) - $t).TotalSeconds
  if (-not $build.Ok) {
    Say "  BUILD FAILED; see $run\cmake-build.log"
    Get-Content (Join-Path $run 'cmake-build.log') | Select-String -Pattern 'error' | Select-Object -First 15 | ForEach-Object { Say "    $_" }
    exit 2
  }
  Say "  build ok ($($build.Seconds)s)"
}
if ($onWin) {
  if (-not $Dll)        { $Dll        = Join-Path $BuildDir $(if ($Flavor -eq 'lmdb') { 'odbc\Release\x64base_odbc_lmdb.dll' } else { 'odbc\Release\x64base_odbc.dll' }) }
  if (-not $FixtureExe) { $FixtureExe = Join-Path $BuildDir 'Release\odbc_inspect_fixture.exe' }
} else {
  if (-not $Dll)        { $Dll        = Join-Path $BuildDir $(if ($Flavor -eq 'lmdb') { 'odbc/libx64base_odbc_lmdb.so' } else { 'odbc/libx64base_odbc.so' }) }
  if (-not $FixtureExe) { $FixtureExe = Join-Path $BuildDir 'odbc_inspect_fixture' }
}
foreach ($p in $Dll, $FixtureExe) { if (-not (Test-Path $p)) { Say "  missing $p (build first, or drop -SkipBuild)"; exit 2 } }
$Dll = (Resolve-Path $Dll).Path

# ---- Codex's ctest suite ----------------------------------------------------
$ctest = @{ Ran = $false; Ok = $true; Lines = @() }
if (-not $SkipCtest) {
  Say '  ctest (bindings/odbc suite) ...'
  $out = & ctest --test-dir $BuildDir -C Release -E odbc_inspection_matrix --output-on-failure 2>&1
  $out | Set-Content (Join-Path $run 'ctest.log')
  $ctest.Ran = $true; $ctest.Ok = ($LASTEXITCODE -eq 0)
  $ctest.Lines = @($out | Where-Object { $_ -match 'Test\s+#\d+:|tests passed|tests failed' } | ForEach-Object { "$_".Trim() })
  $ctest.Lines | ForEach-Object { Say "    $_" }
}

# ---- source fingerprint -----------------------------------------------------
$git = @{
  Head   = (& git -C $root rev-parse --short HEAD).Trim()
  Branch = (& git -C $root rev-parse --abbrev-ref HEAD).Trim()
  Subject = (& git -C $root log -1 --format=%s).Trim()
  Dirty  = @()
}
$porcelain = & git -C $root --no-optional-locks status --porcelain -uall -- bindings/odbc tools/odbc_inspect src/cli/sqlsel_statement.cpp src/cli/tuple_builder.cpp src/cli/expr src/xbase src/memo include
foreach ($line in $porcelain) {
  $rel = $line.Substring(3).Trim('"'); $full = Join-Path $root $rel
  $h = if (Test-Path $full -PathType Leaf) { ShortHash $full } else { '-' }
  $git.Dirty += @{ Status = $line.Substring(0, 2).Trim(); Path = $rel; Sha = $h }
}
$dllHash = ShortHash $Dll
Say "  source   $($git.Branch) @ $($git.Head), $($git.Dirty.Count) uncommitted file(s) in the driver's sources"
Say "  driver   $Dll  sha256:$dllHash"

# ---- fixtures ---------------------------------------------------------------
$data = Join-Path $run 'data'
$fx = & $FixtureExe $data @(if ($Keyed) { '--keyed' }) 2>&1
if ($LASTEXITCODE -ne 0) { Say "  fixture generator failed: $fx"; exit 2 }
$fixtures = @($fx | ForEach-Object { "$_" })
$fixtureSkips = @($fixtures | Where-Object { $_ -like 'SKIP*' })
Say "  fixtures $(@($fixtures | Where-Object { $_ -like 'OK*' }).Count) created, $($fixtureSkips.Count) skipped"

# Cascade ERP copy + oracle (2026-12-07). A COPY, so the bundle in the tree is
# never opened by the driver; the byte guard below covers the copy as well.
$cascadeOracle = ''
$cascadeSrc = Join-Path $CascadeDir 'dbf'
$cascadeDb  = Join-Path (Join-Path $CascadeDir 'sqlite') 'cascade_precision_mfg_erp.sqlite'
$py = if ($onWin) { Join-Path $root '.venv312\Scripts\python.exe' } else { Join-Path $root '.venv312/bin/python' }
if (-not $onWin -and -not (Test-Path $py)) { $p3 = Get-Command python3 -ErrorAction SilentlyContinue; if ($p3) { $py = $p3.Source } }
if ((Test-Path $cascadeSrc) -and (Test-Path $cascadeDb) -and (Test-Path $py)) {
  $cascadeData = Join-Path $data 'cascade'
  New-Item -ItemType Directory -Force $cascadeData | Out-Null
  Copy-Item (Join-Path $cascadeSrc 'CASCADE_*.dbf') $cascadeData
  $cascadeOracle = Join-Path $run 'cascade_oracle.json'
  $o = & $py (Join-Path $here 'cascade_oracle.py') $cascadeDb $cascadeSrc $cascadeOracle 2>&1
  if ($LASTEXITCODE -ne 0) { Say "  cascade oracle failed: $o"; $cascadeOracle = '' } else { Say "  $o" }
} else { Say "  cascade  bundle, SQLite carrier or $py missing; cascade.* probes will SKIP" }

# Every file under the run's data, keyed by its path relative to it.
function Get-DataHashes { $h = @{}; Get-ChildItem $data -File -Recurse | ForEach-Object { $h[[IO.Path]::GetRelativePath($data, $_.FullName)] = ShortHash $_.FullName }; $h }
$hashBefore = Get-DataHashes

# ---- probe matrix (child process owns the registry view) --------------------
$probeFile = Join-Path $here 'probes.psd1'
$rawJson = Join-Path $run 'raw.json'
Say '  running probe matrix ...'
$childArgs = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $here 'OdbcProbeRunner.ps1'),
  '-Dll', $Dll, '-Data', $data, '-ProbeFile', $probeFile, '-OutJson', $rawJson, '-FixtureExe', $FixtureExe, '-Flavor', $Flavor, '-CliExe', $CliExe, '-CascadeOracle', $cascadeOracle)
if ($Only) { $childArgs += @('-Only', $Only) }
$childOut = & $pwsh64 @childArgs 2>&1
$childOut | Set-Content (Join-Path $run 'runner.log')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $rawJson)) {
  Say "  PROBE RUNNER FAILED (exit $LASTEXITCODE); see $run\runner.log"; $childOut | Select-Object -Last 15 | ForEach-Object { Say "    $_" }; exit 2
}
$raw = Get-Content $rawJson -Raw | ConvertFrom-Json -AsHashtable

$hashAfter = Get-DataHashes
$changedFiles = @($hashBefore.Keys + $hashAfter.Keys | Sort-Object -Unique | Where-Object { $hashBefore[$_] -ne $hashAfter[$_] })

# ---- verdicts ----------------------------------------------------------------
function Test-Want($w, $r, $p) {
  $why = [System.Collections.Generic.List[string]]::new()
  $states = @($r.Diags | ForEach-Object { $_.State })
  $cells = @($r.Rows | ForEach-Object { $_ } | ForEach-Object { "$_".Trim() })
  if ($w['Rc']) {
    $okRc = if ($w['Rc'] -eq 'OK') { $r.Rc -in 'SQL_SUCCESS', 'SQL_SUCCESS_WITH_INFO' } else { $r.Rc -eq $w['Rc'] }
    if (-not $okRc) { $why.Add("rc $($r.Rc), wanted $($w['Rc'])") }
  }
  if ($w['State'] -and $w['State'] -notin $states) { $why.Add("SQLSTATE $($w['State']) absent (saw: $((@($states | Sort-Object -Unique) -join ',')))") }
  if ($w['NoState'] -and $w['NoState'] -in $states) { $why.Add("SQLSTATE $($w['NoState']) present") }
  if ($null -ne $w['Rows'] -and $r.RowCount -ne $w['Rows']) { $why.Add("rows $($r.RowCount), wanted $($w['Rows'])") }
  # 2026-12-07: ColumnNames = the ordered result-set column names only (types
  # and sizes not judged); NoCell = no kept cell may equal this text.
  if ($w['ColumnNames']) {
    $actual = @($r.Columns | ForEach-Object { ("$_" -split ' ')[0] })
    if (($actual -join '|') -cne (@($w['ColumnNames']) -join '|')) { $why.Add("column names [$($actual -join ', ')], wanted [$(@($w['ColumnNames']) -join ', ')]") }
  }
  if ($w['NoCell'] -and ($cells | Where-Object { $_ -eq $w['NoCell'] })) { $why.Add("a cell equals '$($w['NoCell'])'") }
  if ($w['Columns']) {
    $actual = @($r.Columns)
    $wanted = @($w['Columns'])
    if ($actual.Count -ne $wanted.Count -or ($actual -join '|') -cne ($wanted -join '|')) {
      $why.Add("columns [$($actual -join ', ')], wanted [$($wanted -join ', ')]")
    }
  }
  if ($w['First']) {
    $first = @(if ($r.Rows -and $r.Rows.Count) { $r.Rows[0] | ForEach-Object { "$_".Trim() } })
    for ($i = 0; $i -lt $w['First'].Count; $i++) {
      $got = if ($i -lt $first.Count) { $first[$i] } else { '<none>' }
      if ($got -ne $w['First'][$i]) { $why.Add("first row col $($i+1) '$got', wanted '$($w['First'][$i])'") }
    }
  }
  if ($w['Contains'] -and -not ($cells | Where-Object { $_ -eq $w['Contains'] })) { $why.Add("no cell equal to '$($w['Contains'])'") }
  if ($w['Like'] -and -not ($cells | Where-Object { $_ -like $w['Like'] })) { $why.Add("no cell like '$($w['Like'])'") }
  if ($w['NoFetchError'] -and ($r.FetchRc -or ($cells | Where-Object { $_ -like '<SQL_*>' }))) { $why.Add("fetch/getdata error ($($r.FetchRc))") }
  if ($w['SameEachRun']) {
    $counts = @($r.ExecutionRowCounts)
    if ($counts.Count -ne [int]$p.Repeat -or @($counts | Sort-Object -Unique).Count -ne 1) { $why.Add("per-execution rows [$($counts -join ',')], wanted $($p.Repeat) equal runs") }
  }
  if ($null -ne $w['CheckRows'] -and $r.CheckRowCount -ne $w['CheckRows']) { $why.Add("check rows $($r.CheckRowCount), wanted $($w['CheckRows'])") }
  if ($w['TableBytes'] -and $r.TableBytes -ne $w['TableBytes']) { $why.Add("table files $($r.TableBytes), wanted $($w['TableBytes'])") }
  if ($w['IndexOrder'] -and $r.IndexOrder -ne $w['IndexOrder']) { $why.Add("index order '$($r.IndexOrder)', wanted '$($w['IndexOrder'])'") }
  if ($null -ne $w['ChildExit'] -and $r.ChildExit -ne $w['ChildExit']) { $why.Add("crash child exit $($r.ChildExit), wanted $($w['ChildExit'])") }
  if ($w['Cow'] -and $r.Cow -ne $w['Cow']) { $why.Add("memo census '$($r.Cow)', wanted '$($w['Cow'])'") }
  if ($w['PlantedLock'] -and $r.PlantedLock -ne $w['PlantedLock']) { $why.Add("planted lock '$($r.PlantedLock)', wanted '$($w['PlantedLock'])'") }
  # WM-14: every CliTrue name printed .T. by the CLI's check, in another process.
  foreach ($n in @($w['CliTrue'] | Where-Object { $_ })) {
    if ("|$($r.Cli)|" -notlike "*|$n=.T.|*") { $why.Add("CLI $n not .T. (CLI saw: $($r.Cli))") }
  }
  if ($w['CliLike'] -and "$($r.CliText)" -notlike $w['CliLike']) { $why.Add("CLI output not like '$($w['CliLike'])'") }
  foreach ($n in @($w['CliFalse'] | Where-Object { $_ })) {
    if ("|$($r.Cli)|" -notlike "*|$n=.F.|*") { $why.Add("CLI $n not .F. (CLI saw: $($r.Cli))") }
  }
  if ($w['CallsLike'] -and ($r.Calls -join ' / ') -notlike $w['CallsLike']) { $why.Add("calls do not match '$($w['CallsLike'])'") }
  if ($r.Note) { $why.Add($r.Note) }
  if ($w['ReadBack'] -and ((@($r.Rows)[0] | Select-Object -First 1) -ne $w['ReadBack'])) { $why.Add("readback '$(@($r.Rows)[0] | Select-Object -First 1)', wanted '$($w['ReadBack'])'") }
  return $why.ToArray()
}
function Format-Want($w) {
  $parts = foreach ($k in 'Rc','State','NoState','Rows','Columns','ColumnNames','NoCell','First','Contains','Like','NoFetchError','SameEachRun','ReadBack','CheckRows','TableBytes','IndexOrder','ChildExit','Cow','CallsLike','PlantedLock','CliTrue','CliFalse','CliLike') {
    if ($w.ContainsKey($k)) { $v = $w[$k]; if ($v -is [array]) { $v = ($v -join ' | ') }; "$k=$v" }
  }
  $parts -join '; '
}
function Format-Observed($r) {
  if ($r.Skipped) { return $r.Skipped }
  $s = @($r.Diags | ForEach-Object { $_.State } | Where-Object { $_ } | Sort-Object -Unique)
  $o = "$($r.Rc)"
  if ($s.Count) { $o += " [$($s -join ',')]" }
  if ($r.RowCount -ge 0 -and $r.Rc -ne 'SQL_ERROR') { $o += "; rows=$($r.RowCount)" }
  if ($r.Rows -and $r.Rows.Count -and $r.Rc -ne 'SQL_ERROR') { $o += "; first=" + ((@($r.Rows[0]) | ForEach-Object { "$_".Trim() }) -join ' | ') }
  if ($r.FetchRc) { $o += "; fetch $($r.FetchRc)" }
  if ($r.TableBytes) { $o += "; check=$($r.CheckRowCount); files $($r.TableBytes)" }
  if ($r.IndexOrder) { $o += "; index $($r.IndexOrder)" }
  if ($null -ne $r.ChildExit -and $r.ChildExit -ge 0) { $o += "; child exit $($r.ChildExit)" }
  if ($r.Cow) { $o += "; memo census $($r.Cow)" }
  if ($r.Cli) { $o += "; CLI $($r.Cli)" }
  $o
}

# The expanded constant probe matrix exceeds the default AST node limit.
# Skip only that size limit; retain the data-file safe evaluator.
$probes = (Import-PowerShellDataFile -Path $probeFile -SkipLimitCheck).Probes
if ($Only) { $probes = @($probes | Where-Object { $_.Id -like $Only }) }
$probes = @($probes | Where-Object { -not $_.Flavor -or $_.Flavor -eq $Flavor })   # WM-14
# AIF-203 L4: a probe's Linux = @{ ... } replaces those keys (Want, ExpectedRed,
# Known, GapNote, Why) when the matrix runs on Linux: a documented platform row,
# never a silent pass. The Windows row is untouched.
if (-not $onWin) {
  $probes = @(foreach ($p in $probes) {
    if ($p.Linux) { $q = $p.Clone(); foreach ($k in $p.Linux.Keys) { $q[$k] = $p.Linux[$k] }; $q.Remove('Linux'); $q } else { $p }
  })
}
$byId = @{}; foreach ($r in $raw.Results) { $byId[$r.Id] = $r }
$rows = [System.Collections.Generic.List[object]]::new()
foreach ($p in $probes) {
  $r = $byId[$p.Id]
  $gap = ($p.Known -eq 'gap')
  if (-not $r) { $verdict = 'FAIL'; $reasons = @('probe produced no result') ; $r = @{} }
  elseif ($r.Skipped) { $verdict = 'SKIP'; $reasons = @($r.Skipped) }
  else {
    $reasons = @(Test-Want $p.Want $r $p)
    $meets = ($reasons.Count -eq 0)
    $verdict = if ($meets -and $p.ExpectedRed) { 'EXPECTED-RED' } elseif ($meets -and $gap) { 'GAP-CLOSED' } elseif ($meets) { 'PASS' } elseif ($gap) { 'KNOWN-GAP' } else { 'FAIL' }
  }
  $rows.Add([ordered]@{ Id = $p.Id; Group = $p.Group; Verdict = $verdict; Meets = ($verdict -in 'PASS','GAP-CLOSED')
    Want = (Format-Want $p.Want); Observed = (Format-Observed $r); Reasons = $reasons; Why = $p.Why; GapNote = $p.GapNote
    Sql = $p.Sql; Raw = $r })
}
# Synthetic guards from the harness itself.
$rows.Add([ordered]@{ Id = 'guard.fixture-bytes-unchanged'; Group = 'guard'; Verdict = $(if ($changedFiles.Count) { 'FAIL' } else { 'PASS' }); Meets = (-not $changedFiles.Count)
  Want = "all $($hashBefore.Count) fixture files byte-identical after the run"; Observed = $(if ($changedFiles.Count) { "changed: $($changedFiles -join ', ')" } else { "$($hashAfter.Count) files identical" })
  Reasons = @($changedFiles); Why = 'A read-only driver must not change a byte of the tables it read.'; Sql = $null; Raw = $null })
$rows.Add([ordered]@{ Id = 'guard.registry-view-removed'; Group = 'guard'; Verdict = $(if ($raw.ScratchKeyRemoved) { 'PASS' } else { 'FAIL' }); Meets = [bool]$raw.ScratchKeyRemoved
  Want = $(if ($onWin) { 'process-local scratch registry key removed' } else { 'scratch ODBCSYSINI directory removed' })
  Observed = $(if ($raw.ScratchKeyRemoved) { 'removed' } elseif ($onWin) { 'STILL PRESENT under HKCU\Software\x64base\ODBCInspection' } else { 'STILL PRESENT under the temp folder (x64base-odbc-inspection-*)' })
  Reasons = @(); Why = 'The harness installs nothing.'; Sql = $null; Raw = $null })
if ($ctest.Ran) {
  $rows.Add([ordered]@{ Id = 'ctest.bindings-odbc'; Group = 'ctest'; Verdict = $(if ($ctest.Ok) { 'PASS' } else { 'FAIL' }); Meets = $ctest.Ok
    Want = 'every bindings/odbc ctest passes'; Observed = (($ctest.Lines | Select-Object -Last 1) -join ''); Reasons = @($ctest.Lines); Why = "Codex's own suite, built in this build directory."; Sql = $null; Raw = $null })
}

# ---- previous report ------------------------------------------------------------
$prev = $null; $prevName = ''
if (Test-Path $ReportDir) {
  $pf = Get-ChildItem $ReportDir -Filter 'ODBC_INSPECTION_*.json' | Sort-Object Name | Select-Object -Last 1
  if ($pf) { $prev = Get-Content $pf.FullName -Raw | ConvertFrom-Json -AsHashtable; $prevName = $pf.BaseName }
}
$prevVerdict = @{}; if ($prev) { foreach ($x in $prev.Probes) { $prevVerdict[$x.Id] = $x.Verdict } }
foreach ($x in $rows) {
  $x.Change = if (-not $prev) { '' } elseif (-not $prevVerdict.ContainsKey($x.Id)) { 'new probe' } elseif ($prevVerdict[$x.Id] -ne $x.Verdict) { "$($prevVerdict[$x.Id]) -> $($x.Verdict)" } else { '' }
}
$regressions = @($rows | Where-Object { $prevVerdict[$_.Id] -in 'PASS','GAP-CLOSED' -and -not $_.Meets })

$count = @{}; foreach ($v in 'PASS','EXPECTED-RED','KNOWN-GAP','GAP-CLOSED','FAIL','SKIP') { $count[$v] = @($rows | Where-Object Verdict -eq $v).Count }
$gatePass = ($count['FAIL'] -eq 0)
$gateText = if ($gatePass) { 'PASS' } else { 'FAIL' }

# ---- report ---------------------------------------------------------------------
$machine = if ($onWin) { "$env:COMPUTERNAME, Windows $([Environment]::OSVersion.Version), PowerShell $($PSVersionTable.PSVersion) 64-bit" }
           else { "$([Environment]::MachineName), $([Runtime.InteropServices.RuntimeInformation]::OSDescription), unixODBC $((& odbcinst --version 2>$null) -replace '^unixODBC\s*',''), PowerShell $($PSVersionTable.PSVersion) 64-bit" }
$summary = "gate $gateText -- PASS $($count['PASS']), EXPECTED-RED $($count['EXPECTED-RED']), KNOWN-GAP $($count['KNOWN-GAP']), GAP-CLOSED $($count['GAP-CLOSED']), FAIL $($count['FAIL']), SKIP $($count['SKIP'])"
if (-not $NoReport) {
  New-Item -ItemType Directory -Force $ReportDir | Out-Null
  $base = Join-Path $ReportDir "ODBC_INSPECTION_$stamp"
  $md = [System.Text.StringBuilder]::new()
  function L([string]$s = '') { [void]$md.AppendLine($s) }
  function Cell([string]$s) { ($s -replace '\|', '\|' -replace "`r?`n", ' ') }
  L "# ODBC inspection report $stamp$(if ($Label) { " -- $Label" })"
  L
  L "**$summary**"
  L
  L '| | |'
  L '|---|---|'
  L "| Run | $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz') on $machine |"
  L "| Source | ``$($git.Branch)`` @ ``$($git.Head)`` $(Cell $git.Subject) |"
  L "| Uncommitted driver sources | $($git.Dirty.Count) file(s), fingerprinted below |"
  L "| Driver DLL | ``$Dll`` sha256 ``$dllHash`` |"
  L "| Build | $(if ($build.Ran) { "rebuilt in $($build.Seconds)s" } else { 'skipped (existing build used)' }) |"
  L "| Codex ctest | $(if ($ctest.Ran) { Cell (($ctest.Lines | Select-Object -Last 1) -join '') } else { 'skipped' }) |"
  L "| Fixtures | $($hashBefore.Count) files generated fresh in ``$data``; $($fixtureSkips.Count) table(s) skipped |"
  L "| Compared with | $(if ($prev) { $prevName } else { 'no previous report (this is the baseline)' }) |"
  L "| Harness | tools/odbc_inspect, probes.psd1 sha256 ``$(ShortHash $probeFile)`` |"
  L
  if ($regressions.Count) { L "## REGRESSIONS since $prevName"; L; $regressions | ForEach-Object { L "- **$($_.Id)**: $($_.Change). $(Cell (($_.Reasons) -join '; '))" }; L }
  $changes = @($rows | Where-Object { $_.Change })
  if ($prev) { L "## Changes since $prevName"; L; if ($changes.Count) { $changes | ForEach-Object { L "- $($_.Id): $($_.Change)" } } else { L 'No verdict changed.' }; L }
  L '## Probe matrix'
  L
  L '| Verdict | Probe | Want | Observed | Change |'
  L '|---|---|---|---|---|'
  foreach ($x in $rows) { L "| $($x.Verdict) | ``$($x.Id)`` | $(Cell $x.Want) | $(Cell $x.Observed) | $(Cell $x.Change) |" }
  L
  $gaps = @($rows | Where-Object { $_.Verdict -in 'KNOWN-GAP','GAP-CLOSED' })
  if ($gaps.Count) {
    L '## Known gaps'
    L
    foreach ($x in $gaps) { L "- ``$($x.Id)`` ($($x.Verdict)): $(Cell $x.GapNote)$(if ($x.Verdict -eq 'GAP-CLOSED') { ' **Now meets Want: remove its Known line in probes.psd1.**' })" }
    L
  }
  if ($fixtureSkips.Count) { L '## Fixture tables not created'; L; $fixtureSkips | ForEach-Object { L "- $_" }; L }
  L '## Probe details'
  L
  foreach ($x in $rows) {
    L "### $($x.Verdict) ``$($x.Id)``"
    L
    L "$(Cell $x.Why)"
    L
    if ($x.Sql) { L '```sql'; L $x.Sql; L '```' }
    if ($x.Reasons.Count -and -not $x.Meets) { L "Misses Want because: $(Cell (($x.Reasons) -join '; '))"; L }
    $r = $x.Raw
    if ($r -and -not $r.Skipped) {
      if ($r.Calls) { L "Calls: $(Cell (($r.Calls | Select-Object -First 8) -join '; '))$(if ($r.Calls.Count -gt 8) { "; ... ($($r.Calls.Count) calls)" })"; L }
      if ($r.Columns) { L "Columns: $(Cell (($r.Columns) -join ', '))"; L }
      if ($r.Rows -and $r.Rows.Count) {
        L '```text'
        $r.Rows | Select-Object -First 6 | ForEach-Object { L ((@($_) | ForEach-Object { "$_".Trim() }) -join ' | ') }
        if ($r.RowCount -gt 6) { L "... ($($r.RowCount) rows)" }
        L '```'
      }
      foreach ($d in ($r.Diags | Select-Object -First 6)) { L "- $($d.Phase): ``$($d.State)`` $(Cell $d.Message)" }
      L
    }
  }
  if ($git.Dirty.Count) {
    L '## Uncommitted driver-source fingerprint'
    L
    L '| Status | Path | sha256 (16) |'
    L '|---|---|---|'
    $git.Dirty | ForEach-Object { L "| $($_.Status) | ``$($_.Path)`` | ``$($_.Sha)`` |" }
    L
  }
  # The house-style gate refuses non-ASCII in committed Markdown, and a probe
  # value can carry it (cli.memo-accented-then-odbc reads "cafe" with an acute
  # e). Write every non-ASCII character as an HTML numeric reference, as the
  # committed 2026-12-06 reports already show it (caf&#xE9;).
  $mdText = [regex]::Replace($md.ToString(), '[^\x00-\x7F]', { param($m) '&#x{0:X};' -f [int][char]$m.Value })
  Set-Content -Path "$base.md" -Value $mdText -Encoding utf8
  [ordered]@{ Stamp = $stamp; Label = $Label; Gate = $gateText; Counts = $count; Machine = $machine; Git = $git
    Dll = @{ Path = $Dll; Sha = $dllHash }; Build = $build; Ctest = $ctest; ComparedWith = $prevName
    Fixtures = $fixtures; FixtureHashes = $hashBefore
    Probes = @($rows | ForEach-Object { [ordered]@{ Id = $_.Id; Group = $_.Group; Verdict = $_.Verdict; Want = $_.Want; Observed = $_.Observed; Change = $_.Change; Reasons = $_.Reasons } })
    Measurements = @($rows | Where-Object Group -eq mw0 | ForEach-Object { [ordered]@{ Id = $_.Id; Raw = $_.Raw } })
  } | ConvertTo-Json -Depth 12 | Set-Content -Path "$base.json" -Encoding utf8
  Say "  report   $base.md"
}

# ---- console summary ---------------------------------------------------------------
Say ''
foreach ($x in $rows) {
  $mark = '{0,-10}' -f $x.Verdict
  Say "  $mark $($x.Id)$(if ($x.Change) { "   ($($x.Change))" })"
}
Say ''
Say "  $summary"
if ($regressions.Count) { Say "  REGRESSIONS: $(@($regressions | ForEach-Object Id) -join ', ')" }
Say "  work dir $run"
exit $(if ($gatePass) { 0 } else { 1 })
