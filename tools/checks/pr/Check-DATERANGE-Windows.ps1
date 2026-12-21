# Windows check for index-assisted selection DQ-0210: a SQLSEL date range
# seeks both bounds in one tag walk. No answer should change; the access path
# line now names both bounds. Builds dottalkpp in the existing D:\code\ccode
# build (Release), stages the fresh exe, runs the SQLSEL seek specs and the
# index/RelTalk seek specs, builds and runs the ODBC driver tests (the driver
# compiles the helper with SQLSEL_CORE_ONLY), runs the ODBC driver regression
# for both flavors, then the curated suite. Fallback if anything looks wrong:
# revert the PR (it only moves code).
# Technique credit: Rushmore (Fox Software, FoxPro 2.0; later Microsoft).
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-DATERANGE-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\daterange_check_$stamp.log"
$suiteLogRel = "tmp\daterange_suite_$stamp.log"
$runLog = Join-Path $data "tmp\daterange_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor f0517c03a HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0210 PR is not merged into development yet (commit f0517c03a is missing). Merge PRs 619 and 620 and then the DQ-0210 PR on GitHub, then run this script again.'
    }
    $verdicts['DQ-0210 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp (output in the runs log)...'
    # dottalkpp depends on arctictalk_workbench, and with DOTTALK_STAGE_WORKBENCH
    # ON its post-build step copies the Workbench into dottalkpp\bin. If a
    # Workbench is running from there (another thread's test), that copy fails
    # and the build stops before dottalkpp. The Workbench exe itself is built,
    # so a second build finds it up to date, skips the copy and goes on.
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', '--config', 'Release')
    $PSNativeCommandUseErrorActionPreference = $false
    # Another build writing D:\code\ccode\build at the same time (another
    # thread's check, an IDE) makes LINK/LIB fail with LNK1104 on a file it is
    # still writing. Name every compiler/linker/MSBuild process running now,
    # wait (up to 10 min) until none is left, then build once more.
    function Get-OtherBuilds {
        @(Get-CimInstance Win32_Process -Filter "Name='MSBuild.exe' OR Name='cl.exe' OR Name='link.exe' OR Name='lib.exe' OR Name='cmake.exe' OR Name='ninja.exe'" -ErrorAction SilentlyContinue |
            Where-Object { $_.ProcessId -ne $PID })
    }
    function Describe-Builds($procs) {
        ($procs | ForEach-Object {
            $par = Get-CimInstance Win32_Process -Filter "ProcessId=$($_.ParentProcessId)" -ErrorAction SilentlyContinue
            $cmd = "$($_.CommandLine)"; if ($cmd.Length -gt 120) { $cmd = $cmd.Substring(0, 120) + '...' }
            "$($_.Name) PID $($_.ProcessId) (parent $(if ($par) { "$($par.Name) PID $($par.ProcessId)" } else { 'exited' })): $cmd"
        }) -join '; '
    }
    $others = Get-OtherBuilds
    if ($others.Count -gt 0) {
        "Builds already running before this one: $(Describe-Builds $others)" | Out-File -Append -FilePath $runLog
        Write-Host "Another build is running ($($others.Count) process(es)); waiting up to 10 minutes for it to finish..."
        $deadline = (Get-Date).AddMinutes(10)
        while ((Get-OtherBuilds).Count -gt 0 -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 10 }
        $verdicts['Other build before ours'] = "WAITED ($(Describe-Builds $others))"
    }
    $mark = if (Test-Path $runLog) { (Get-Content $runLog).Count } else { 0 }
    cmake @buildArgs *>&1 | Out-File -Append -FilePath $runLog
    $rc = $LASTEXITCODE
    for ($try = 1; $rc -ne 0 -and $try -le 2; $try++) {
        $tailLog = Get-Content $runLog | Select-Object -Skip $mark
        if ($tailLog -match 'StageWorkbench: could not copy') {
            $verdicts['Workbench staging'] = 'WARN (a running Workbench held dottalkpp\bin\arctictalk_workbench.exe; not staged, built again without it)'
        }
        elseif ($tailLog -match 'LNK1104') {
            $held = ($tailLog | Where-Object { $_ -match 'LNK1104' } | Select-Object -First 1).Trim()
            $now = Get-OtherBuilds
            $verdicts["Build retry $try"] = "WARN ($($held.Substring(0, [Math]::Min(160, $held.Length))); other builds then: $(if ($now.Count) { Describe-Builds $now } else { 'none seen' }))"
            $deadline = (Get-Date).AddMinutes(10)
            while ((Get-OtherBuilds).Count -gt 0 -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 10 }
            Start-Sleep -Seconds 5
        }
        else { break }
        $mark = (Get-Content $runLog).Count
        cmake @buildArgs *>&1 | Out-File -Append -FilePath $runLog
        $rc = $LASTEXITCODE
    }
    $PSNativeCommandUseErrorActionPreference = $true
    if ($rc -ne 0) { throw "cmake build failed (exit $rc); see the runs log" }
    $verdicts['Build (Release)'] = 'PASS'

    # Stage the fresh build into the runtime bin before any datarun call.
    $built = Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'
    $rt = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe'
    if (-not (Test-Path $rt) -or (Get-Item $rt).LastWriteTime -lt (Get-Item $built).LastWriteTime) {
        try {
            Copy-Item -LiteralPath $built -Destination $rt -Force
            $verdicts['Runtime exe staged'] = 'PASS'
        }
        catch {
            $holders = @(Get-CimInstance Win32_Process -Filter "Name='dottalkpp.exe'" |
                Where-Object { $_.ExecutablePath -eq $rt })
            $who = foreach ($h in $holders) {
                $parent = Get-CimInstance Win32_Process -Filter "ProcessId=$($h.ParentProcessId)" -ErrorAction SilentlyContinue
                "PID $($h.ProcessId) (started by $(if ($parent) { "$($parent.Name) PID $($parent.ProcessId)" } else { 'an exited process' }))"
            }
            $aside = "$rt.held_$stamp"
            Rename-Item -LiteralPath $rt -NewName (Split-Path $aside -Leaf)
            Copy-Item -LiteralPath $built -Destination $rt -Force
            $verdicts['Runtime exe staged'] = "PASS (it was held by $($who -join ', '); that copy was renamed to $(Split-Path $aside -Leaf) and keeps running)"
        }
    }
    else {
        $verdicts['Runtime exe staged'] = 'PASS (already current)'
    }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'SQLSEL_DATE_RANGE_SEEK', 'SQLSEL_WHERE_SEEK', 'SQLSEL_RANGE_SEEK', 'SQLSEL_TEXT_SEEK', 'SQLSEL_JOIN_KEYREAD',
                      'SQLSEL_SELECT_V1', 'SQLSEL_DML', 'INDEX_AGG', 'INDEX_RIDE_ANY', 'NULL_INDEX',
                      'RELSEEK', 'RELSEEKINX', 'XCOL_SQLSEL_SKIP') {
        $rel = "tmp\daterange_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    Write-Host 'Building and running the ODBC driver tests (a few minutes)...'
    $PSNativeCommandUseErrorActionPreference = $false
    ctest --test-dir build -C Release -R '^odbc_driver_build_and_test$' -V *>&1 | Out-File -Append -FilePath $runLog
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $verdicts['odbc_driver_build_and_test'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (ctest exit $rc, see the runs log)" }

    Write-Host 'Running the ODBC driver regression, both flavors (the longest step; output in the runs log)...'
    $odbcSummary = Join-Path $data "tmp\daterange_odbc_summary_$stamp.txt"
    $PSNativeCommandUseErrorActionPreference = $false
    & 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -ExecutionPolicy Bypass -File (Join-Path (Get-Location) 'tools\odbc_inspect\Invoke-OdbcRegression.ps1') -Summary $odbcSummary *>&1 | Out-File -Append -FilePath $runLog
    $orc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not (Test-Path $odbcSummary)) {
        $verdicts['ODBC driver regression'] = "FAIL (no summary written, exit $orc; see the runs log)"
    }
    else {
        foreach ($fl in 'nolmdb', 'lmdb') {
            $fline = Select-String -Path $odbcSummary -Pattern "^FLAVOR ${fl}: " | Select-Object -Last 1
            $verdicts["ODBC regression $fl"] = if (-not $fline) { 'FAIL (no line in the summary)' }
                else { $t = ($fline.Line -replace "^FLAVOR ${fl}: ", ''); $t.Substring(0, [Math]::Min(110, $t.Length)) }
        }
        $verdicts['ODBC driver regression'] = if (Select-String -Path $odbcSummary -SimpleMatch 'ODBC_REGRESSION_VERDICT: PASS' -Quiet) { 'PASS' } else { "FAIL (see $odbcSummary)" }
    }

    Write-Host 'Running the curated suite...'
    .\datarun.ps1 -CommandLines "REGRESSION CURATED SUITE QUIET LOG $suiteLogRel" *>&1 | Out-File -Append -FilePath $runLog
    $suiteLog = Join-Path $data $suiteLogRel
    if (-not (Test-Path $suiteLog)) { throw "the curated suite wrote no log; see the runs log" }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }
}
catch {
    $verdicts['Script stopped'] = $_.Exception.Message
    # Only real compiler/linker error lines, cut short (spec descriptions also say "error").
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    Write-Host ''
    Write-Host '==== Index-assisted selection DQ-0210 check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
