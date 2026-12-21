# Windows check for the Snowflake trial test kit (DQ-0227, AIF-211).
# No build and no engine change: the kit is scripts and a runbook.
# With no switch it asks "is everything ready before the trial clock starts?":
#   the Snowflake and SQLite ODBC drivers, the house TPC-H-derived bundles (SF 0.01 and SF 1),
#   the kit's own self-test, and the engine's ODBC client. It writes the rehearsal script and the
#   live script when they are not there yet, and grades a rehearsal or live run you have done.
# It never contacts Snowflake, never reads or prints a password, and creates no DSN.
# The two runs it grades need your own login, so you start them by hand (see the runbook:
# docs\maintenance\lanes\snowflake\SNOWFLAKE_TRIAL_RUNBOOK_V1.md).
# The merge-check runner (task "x64base Merge Checks") runs it by itself after the merge and posts
# the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SNOWFLAKEKIT-Windows.ps1
#   ... -GradeOnly   grade the runs only: no sync, no engine start
#   ... -Remake      write fresh rehearsal and live scripts (the old transcripts no longer count)
param([switch]$GradeOnly, [switch]$Remake)
$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
$env:PYTHONIOENCODING = 'utf-8'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\snowflakekit_check_$stamp.log"
$runLog = Join-Path $data "tmp\snowflakekit_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
$kit = Join-Path (Get-Location) 'tools\odbc\snowflake\snowflake_kit.py'
$work = Join-Path (Get-Location) 'tmp\snowflake_kit'
$tpch = Join-Path $data 'systems\tpch_derived'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

function Add-KitGrades([string]$mode) {
    # One verdict row per line the grader prints; "not run" is a state, not a failure.
    # The grader answers with its exit code (1 a FAIL, 3 not run). The git helper that CheckWait.ps1
    # loads turns a nonzero exit into a stop, so switch that off here.
    $PSNativeCommandUseErrorActionPreference = $false
    $out = @(& $py12 $kit grade --mode $mode *>&1 | ForEach-Object { "$_" })
    $code = $LASTEXITCODE
    $out | Out-File -Append -FilePath $runLog
    if ($code -eq 3) {
        $verdicts["$mode run"] = 'NOT RUN YET (runbook: ' + $(if ($mode -eq 'live') { 'part 2, after the trial starts)' } else { 'part 1)' })
        return
    }
    $graded = @($out | Where-Object { $_ -match '^(PASS|FAIL|RECORDED)  ' })
    if ($graded.Count -eq 0) { $verdicts["$mode run"] = "FAIL (the grader stopped, exit $code; see the runs log)"; return }
    foreach ($line in $graded) {
        if ($line -match '^(PASS|FAIL|RECORDED)  ([^:]+): (.*)$') { $verdicts["$mode $($Matches[2])"] = "$($Matches[1])  $($Matches[3])" }
    }
}

try {
    if (-not $GradeOnly) { & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1') }
    if (-not (Test-Path $kit)) {
        throw 'The Snowflake kit PR is not merged into development yet. Merge it on GitHub, then run this script again.'
    }

    if (-not $GradeOnly) {
        $verdicts['Kit present'] = 'PASS'
        & $py12 $kit selftest *>&1 | Out-File -Append -FilePath $runLog
        $verdicts['Kit self-test'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { 'FAIL (see the runs log)' }

        foreach ($d in 'Snowflake ODBC', 'SQLite3 ODBC Driver') {
            $drv = Get-OdbcDriver -Name $d -Platform 64-bit -ErrorAction SilentlyContinue
            $dll = if ($drv) { $drv.Attribute['Driver'] } else { '' }
            # A 32-bit PowerShell sees SysWOW64 under the name system32; the 64-bit folder is Sysnative.
            if ([Environment]::Is64BitOperatingSystem -and -not [Environment]::Is64BitProcess) { $dll = $dll -ireplace '\\system32\\', '\Sysnative\' }
            $verdicts["Driver $d"] = if ($dll -and (Test-Path -LiteralPath $dll)) { "PASS ($((Get-Item -LiteralPath $dll).VersionInfo.FileVersion))" } else { 'FAIL (not installed, 64-bit)' }
        }

        foreach ($sf in 'sf0_01', 'sf1') {
            $lost = @('region', 'nation', 'supplier', 'customer', 'part', 'partsupp', 'orders', 'lineitem' | Where-Object {
                    -not (Test-Path (Join-Path $tpch "$sf\feed\$_.psv")) -or -not (Test-Path (Join-Path $tpch "$sf\schemas\$_.schema.json")) })
            $verdicts["House data $sf"] = if ($lost.Count -eq 0) { 'PASS (8 tables)' } else { "FAIL (missing: $($lost -join ', '))" }
        }

        foreach ($mode in 'rehearse', 'live') {
            if ($Remake -or -not (Test-Path (Join-Path $work "$mode.dts"))) {
                & $py12 $kit make --mode $mode *>&1 | Out-File -Append -FilePath $runLog
                $verdicts["Script $mode.dts"] = if ($LASTEXITCODE -eq 0) { 'PASS (written)' } else { 'FAIL (see the runs log)' }
            }
            else { $verdicts["Script $mode.dts"] = 'PASS (already there, kept)' }
        }

        # STATUS and CRED LIST need no login and no switch; CRED LIST prints target names only.
        . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
        Enter-CheckData -Verdicts $verdicts
        $eng = @(& .\datarun.ps1 -CommandLines 'ODBC STATUS', 'ODBC CRED LIST' *>&1 | ForEach-Object { "$_" })
        $eng | Out-File -Append -FilePath $runLog
        $verdicts['Engine ODBC client'] = if ($eng -match 'driver manager : Windows ODBC') { 'PASS' } else { 'FAIL (see the runs log)' }

        # Made during the runbook; missing now is expected.
        $dsn = Get-OdbcDsn -Name 'x64base_snowflake' -DsnType User -Platform 64-bit -ErrorAction SilentlyContinue
        $verdicts['DSN x64base_snowflake'] = if ($dsn) { "present ($($dsn.Attribute['Server']))" } else { 'not made yet (runbook part 2)' }
        $verdicts['Stored token'] = if ($eng -match '^\s+snowflake\s*$') { 'present' } else { 'not stored yet (runbook part 2)' }
    }

    Add-KitGrades 'rehearse'
    Add-KitGrades 'live'
}
catch {
    $verdicts['Script stopped'] = "FAIL: $($_.Exception.Message)"
}
finally {
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Snowflake kit check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-34} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Runs log: $runLog"
    Stop-Transcript | Out-Null
}
