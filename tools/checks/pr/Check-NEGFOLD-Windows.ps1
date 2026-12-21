# Windows check for index-assisted selection DQ-0211 item 2: a negative number
# literal (C > -1) is folded to one number when the condition is parsed, so it
# binds once instead of subtracting on every row. No answer should change.
# Builds dottalkpp in the existing D:\code\ccode build (Release), stages the
# fresh exe, runs the FOR, SQLSEL and index specs, then the curated suite and a
# timing of COUNT FOR C > -1 on 1M rows when the bench table is there.
# Fallback: revert the PR.
# Technique credit: Rushmore (Fox Software, FoxPro 2.0; later Microsoft).
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-NEGFOLD-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\negfold_check_$stamp.log"
$suiteLogRel = "tmp\negfold_suite_$stamp.log"
$runLog = Join-Path $data "tmp\negfold_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 43594a942 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0211 item 2 PR is not merged into development yet (commit 43594a942 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0211 item 2 PR present'] = 'PASS'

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
    foreach ($spec in 'SCAN_BOUND_EVAL', 'FOR_NULL', 'EXPR_UNKNOWN_NAME', 'COUNT_EVAL_REFUSE', 'AGGS_SELECTOR',
                      'FOR_ROW_TEST', 'XCOL_SKIP', 'SQLSEL_WHERE_SEEK', 'SQLSEL_RANGE_SEEK', 'SQLSEL_TEXT_SEEK',
                      'SQLSEL_DATE_RANGE_SEEK', 'SQLSEL_DATE_ARITH', 'SQLSEL_CASCADE', 'SQLSEL_STANDARD_SQL',
                      'SQLSEL_DML', 'INDEX_AGG', 'INDEX_RIDE_ANY', 'NULLASSERT', 'X64NULLASSERT') {
        $rel = "tmp\negfold_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # Timing (information only): COUNT FOR C > -1 on the 1M bench table, if present.
    $bench = Join-Path $env:TEMP 'c0a-bench\C0C1M.dbf'
    if (Test-Path $bench) {
        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        .\datarun.ps1 -CommandLines "USE $bench NOINDEX", 'COUNT FOR C > -1', 'USE' *>&1 | Out-File -Append -FilePath $runLog
        $sw.Stop()
        $verdicts['1M COUNT FOR C > -1 (info)'] = ('{0:N2} s including start-up' -f $sw.Elapsed.TotalSeconds)
    }
    else {
        $verdicts['1M COUNT FOR C > -1 (info)'] = "skipped (no $bench)"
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
    Write-Host '==== Index-assisted selection DQ-0211 item 2 check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
