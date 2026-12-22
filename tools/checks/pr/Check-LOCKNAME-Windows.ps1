# Windows check for DQ-0198 and DQ-0197: a staged row's lock names the member,
# and the two-app test still passes. Builds dottalkpp, x64base_sqld and the lock
# tests in the existing D:\code\ccode build (Release), stages the fresh exe, runs
# the tests and the row-lock spec, then the curated suite. NOT RUN HERE: the
# crash scenario C1, which needs a server built with the test hooks (Linux,
# 102 of 102 on 2026-12-22 PT).
# No timing is taken. Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-LOCKNAME-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\lockname_check_$stamp.log"
$suiteLogRel = "tmp\lockname_suite_$stamp.log"
$runLog = Join-Path $data "tmp\lockname_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 9d41f87c8a69 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0197 PR is not merged into development yet (commit 9d41f87c8a69 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0197 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp, x64base_sqld and the two lock tests (output in the runs log)...'
    # dottalkpp depends on arctictalk_workbench, and with DOTTALK_STAGE_WORKBENCH
    # ON its post-build step copies the Workbench into dottalkpp\bin. If a
    # Workbench is running from there (another thread's test), that copy fails
    # and the build stops before dottalkpp. The Workbench exe itself is built,
    # so a second build finds it up to date, skips the copy and goes on.
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'x64base_sqld', 'uidef_two_client_test', 'dottalkpp_lock_protocol_test', '--config', 'Release')
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
    # Two checks never run engine specs in dottalkpp\data at once (CheckWait.ps1).
    Enter-CheckData -Verdicts $verdicts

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

    # The two-app test over the SQL server, on its own copy of the data. S9 reads
    # the row-lock files and checks that each names the member who staged the row.
    function Find-Built($name) {
        $f = Get-ChildItem -LiteralPath (Join-Path (Get-Location) 'build') -Recurse -Filter $name | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if (-not $f) { throw "$name was not found under build\ (see the runs log)" }
        $f.FullName
    }
    $two = Find-Built 'uidef_two_client_test.exe'
    $sqld = Find-Built 'x64base_sqld.exe'
    $lockT = Find-Built 'dottalkpp_lock_protocol_test.exe'
    $PSNativeCommandUseErrorActionPreference = $false
    $out = & $lockT *>&1; $rc = $LASTEXITCODE
    $out | Out-File -Append -FilePath $runLog
    $verdicts['Lock protocol test'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc, see the runs log)" }
    $out = & $two $sqld $rt '--row-locks' *>&1; $rc = $LASTEXITCODE
    $out | Out-File -Append -FilePath $runLog
    $PSNativeCommandUseErrorActionPreference = $true
    # The test prints only failed checks, so a clean exit with no S9 line is the pass.
    $bad = @($out | Where-Object { "$_" -match "FAIL S9 each staged row's lock names the member" })
    $verdicts['Row locks name the member'] = if ($rc -eq 0 -and $bad.Count -eq 0) { 'PASS' } else { 'FAIL (see the runs log)' }
    $verdicts['Two apps, row locks'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc, see the runs log)" }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'LOCK_ESCALATE') {
        $rel = "tmp\lockname_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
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
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Lock names and crash message (DQ-0197) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
