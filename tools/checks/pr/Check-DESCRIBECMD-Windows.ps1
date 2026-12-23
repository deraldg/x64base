# Windows check for DQ-0069 step 1: DESCRIBE COMMAND. Owner go 2026-12-22 PT
# ("Approve and start step 1"). Builds dottalkpp and the usage-line unit test
# in the existing D:\code\ccode build (Release; waits for other builds), stages
# the fresh exe, runs the unit test, the new spec and its neighbours, asks
# about one command in the published HELP store, then the curated suite.
# Fallback: revert the PR. It writes no table and changes no file format; the
# spec builds a private HELP store under data\tmp and leaves the published one
# alone.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-DESCRIBECMD-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\describecmd_check_$stamp.log"
$suiteLogRel = "tmp\describecmd_suite_$stamp.log"
$runLog = Join-Path $data "tmp\describecmd_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor b366576a9 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0069 DESCRIBE COMMAND PR is not merged into development yet (commit b366576a9 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0069 DESCRIBE COMMAND PR present'] = 'PASS'

    Write-Host 'Building dottalkpp and the unit test (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_usage_line_test', '--config', 'Release')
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
            $aside = "$rt.held_$stamp"
            Rename-Item -LiteralPath $rt -NewName (Split-Path $aside -Leaf)
            Copy-Item -LiteralPath $built -Destination $rt -Force
            $verdicts['Runtime exe staged'] = "PASS (the old copy was held; renamed to $(Split-Path $aside -Leaf))"
        }
    }
    else {
        $verdicts['Runtime exe staged'] = 'PASS (already current)'
    }

    # The unit test: a usage line reads completely or is refused with a reason.
    foreach ($name in 'usage_line') {
        $ut = Get-ChildItem -Path build -Recurse -Filter "dottalkpp_${name}_test.exe" -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\Release\\' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if (-not $ut) { $verdicts["Unit test $name"] = 'FAIL (exe not found under build)'; continue }
        $PSNativeCommandUseErrorActionPreference = $false
        & $ut.FullName *>&1 | Out-File -Append -FilePath $runLog
        $urc = $LASTEXITCODE
        $PSNativeCommandUseErrorActionPreference = $true
        $verdicts["Unit test $name"] = if ($urc -eq 0) { 'PASS' } else { "FAIL (exit $urc; see the runs log)" }
    }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'DESCRIBE_COMMAND', 'DESCRIBE', 'DESCRIBE_STORED', 'DESCRIBE_DATABASE', 'TUPTALK') {
        $rel = "tmp\describecmd_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # The published HELP store, whatever its age: TUPTALK LIST is in every one.
    $PSNativeCommandUseErrorActionPreference = $false
    $cmdOut = (.\datarun.ps1 -CommandLines 'DESCRIBE COMMAND TUPTALK' *>&1 | Out-String)
    $PSNativeCommandUseErrorActionPreference = $true
    $cmdOut | Out-File -Append -FilePath $runLog
    $verdicts['DESCRIBE COMMAND, published HELP store'] = if ($cmdOut -match 'kind: command' -and $cmdOut -match '\d+\s+TUPTALK LIST') { 'PASS' } else { 'FAIL (no TUPTALK LIST form; see the runs log)' }

    Write-Host 'Running the curated suite...'
    .\datarun.ps1 -CommandLines "REGRESSION CURATED SUITE QUIET LOG $suiteLogRel" *>&1 | Out-File -Append -FilePath $runLog
    $suiteLog = Join-Path $data $suiteLogRel
    if (-not (Test-Path $suiteLog)) { throw 'the curated suite wrote no log; see the runs log' }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== DQ-0069 step 1, DESCRIBE COMMAND check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
