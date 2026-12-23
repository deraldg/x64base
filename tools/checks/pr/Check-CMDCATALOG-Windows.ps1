# Windows check for DQ-0096: the command catalog (SYSCMD) rebuilt from the
# engine's own command list (owner card 2026-12-22 PT "Rebuild and add a check").
# Builds dottalkpp in the existing D:\code\ccode build (Release), stages it,
# rebuilds the SYSCMD index over the 258-row table that git delivers (the index
# is not in git, so it still describes the old 212 rows), then runs the spec
# COMMAND_REGISTRY, the two Python checks, and the curated suite.
# Writes only the SYSCMD index files; SYSCMD.dbf itself must not change.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-CMDCATALOG-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\cmdcatalog_check_$stamp.log"
$suiteLogRel = "tmp\cmdcatalog_suite_$stamp.log"
$runLog = Join-Path $data "tmp\cmdcatalog_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 399b69ee1 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0096 BUILDLMDB layout fix is not merged into development yet (commit 399b69ee1 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0096 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp (output in the runs log)...'
    # dottalkpp depends on arctictalk_workbench, and with DOTTALK_STAGE_WORKBENCH
    # ON its post-build step copies the Workbench into dottalkpp\bin. If a
    # Workbench is running from there (another thread's test), that copy fails
    # and the build stops before dottalkpp. The Workbench exe itself is built,
    # so a second build finds it up to date, skips the copy and goes on.
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', '--config', 'Release')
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

    # Grimwood's older container also lists a HELP tag that is not a field, so
    # BUILDLMDB reports 5 of 6 there and 5 of 5 on a fresh one.
    # The index over the new table. Reads SYSCMD.dbf, writes only the index.
    $dbf = Join-Path $data 'metadata\SYSCMD.dbf'
    $dbfBefore = (Get-FileHash -LiteralPath $dbf).Hash
    if (Test-Path (Join-Path $data 'indexes\metadata\SYSCMD.cdx')) {
        $out = .\datarun.ps1 -CommandLines 'SETPATH DBF metadata', 'SETPATH INDEXES indexes/metadata', 'SETPATH LMDB lmdb/metadata', 'USE SYSCMD', 'BUILDLMDB CLEAN SMALL YES', 'CLOSE ALL', 'USE SYSCMD', 'SET ORDER TAG CAN_NAME', 'SEEK "ZAP"', '? "INDEX_FINDS_ZAP:" + FOUND()' *>&1
        $out | Out-File -Append -FilePath $runLog
        $verdicts['SYSCMD index rebuilt'] = if (($out | Select-String -Pattern 'BUILDLMDB: done OK=5 of [56]' -Quiet) -and ($out | Select-String -Pattern 'INDEX_FINDS_ZAP:\.T\.' -Quiet)) { 'PASS (5 tags; SEEK finds a new command)' } else { 'FAIL (see the runs log)' }
    }
    else { $verdicts['SYSCMD index rebuilt'] = 'SKIPPED (this machine has no SYSCMD.cdx)' }

    # Python checks: every command has a row, and the table equals what the
    # generator would write from this engine and this source.
    $PSNativeCommandUseErrorActionPreference = $false
    & $py12 .\tools\fullstack_docs\normcheck_v1.py *>&1 | Out-File -Append -FilePath $runLog
    $verdicts['normcheck'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE; see the runs log)" }
    & $py12 .\tools\fullstack_docs\generate_syscmd.py --engine $rt --check *>&1 | Out-File -Append -FilePath $runLog
    $verdicts['Table equals the generator'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE; see the runs log)" }
    $PSNativeCommandUseErrorActionPreference = $true

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'COMMAND_REGISTRY', 'INDEX_UPKEEP', 'BUILDLMDB_BULK') {
        $rel = "tmp\cmdcatalog_$($spec.ToLower())_$stamp.log"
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
    $verdicts['SYSCMD.dbf unchanged'] = if ((Get-FileHash -LiteralPath $dbf).Hash -eq $dbfBefore) { 'PASS' } else { 'FAIL (something wrote the table)' }
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
    # Only real compiler/linker error lines, cut short (spec descriptions also say "error").
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Command catalog DQ-0096 check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
