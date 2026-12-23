# Windows check for DQ-0012, DESCRIBE step D4: SYSFUNC (the function catalog)
# carries each function's argument and result types.
# Owner card 2026-12-22 PT ("Start with functions").
# Builds dottalkpp and the function-signature ctest in the existing
# D:\code\ccode build (Release), stages the exe, makes the SYSFUNC index again
# (it is not in git, so it still describes the old 21-column table; the old
# .cdx and .cdx.meta are renamed aside, not deleted), then runs the ctest, which
# compares every SYSFUNC row with the engine, normcheck, the DESCRIBE specs and
# the curated suite. SYSFUNC.dbf itself must not change.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SYSFUNCTYPES-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\sysfunctypes_check_$stamp.log"
$suiteLogRel = "tmp\sysfunctypes_suite_$stamp.log"
$runLog = Join-Path $data "tmp\sysfunctypes_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 7228e05756 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0012 function catalog PR is not merged into development yet (commit 7228e05756 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0012 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp (output in the runs log)...'
    # dottalkpp depends on arctictalk_workbench, and with DOTTALK_STAGE_WORKBENCH
    # ON its post-build step copies the Workbench into dottalkpp\bin. If a
    # Workbench is running from there (another thread's test), that copy fails
    # and the build stops before dottalkpp. The Workbench exe itself is built,
    # so a second build finds it up to date, skips the copy and goes on.
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_function_signature_test', '--config', 'Release')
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

    # The index over the new table. BUILDLMDB alone is not enough: it keeps the
    # .cdx.meta of the old layout and the index is then refused on open.
    $dbf = Join-Path $data 'metadata\SYSFUNC.dbf'
    $dbfBefore = (Get-FileHash -LiteralPath $dbf).Hash
    $cdx = Join-Path $data 'indexes\metadata\SYSFUNC.cdx'
    if (Test-Path $cdx) {
        foreach ($f in $cdx, "$cdx.meta") {
            if (Test-Path $f) { Rename-Item -LiteralPath $f -NewName "$(Split-Path $f -Leaf).old_$stamp" }
        }
        $lines = @('SETPATH DBF metadata', 'SETPATH INDEXES indexes/metadata', 'SETPATH LMDB lmdb/metadata', 'USE SYSFUNC', 'CDX CREATE')
        $lines += 'FUNC_ID', 'CAN_NAME', 'DEF_LOCALE', 'REGION_ID', 'FUNC_CAT', 'IMPL_STAT', 'OWNER', 'SRC_AUTH', 'RES_TYPE' | ForEach-Object { "CDX ADDTAG $_" }
        $lines += 'BUILDLMDB CLEAN SMALL YES', 'SET ORDER TO CAN_NAME', 'SEEK "SHA256"', 'DISPLAY'
        $out = .\datarun.ps1 -CommandLines $lines *>&1
        $out | Out-File -Append -FilePath $runLog
        $built9 = $out | Select-String -Pattern 'BUILDLMDB: done OK=9 of 9' -Quiet
        $found = $out | Select-String -Pattern 'ARG_TYPES = value X' -Quiet
        $verdicts['SYSFUNC index made again'] = if ($built9 -and $found) { 'PASS (9 tags; SEEK finds SHA256)' } else { 'FAIL (see the runs log)' }
    }
    else { $verdicts['SYSFUNC index made again'] = 'SKIPPED (this machine has no SYSFUNC.cdx)' }

    # Every SYSFUNC row against the types the engine declares, then the catalog
    # checks.
    $PSNativeCommandUseErrorActionPreference = $false
    ctest --test-dir build -C Release -R '^dottalkpp_function_signature_test$' --no-tests=error --output-on-failure *>&1 | Out-File -Append -FilePath $runLog
    $verdicts['SYSFUNC equals the engine'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE; see the runs log)" }
    & $py12 .\tools\fullstack_docs\normcheck_v1.py *>&1 | Out-File -Append -FilePath $runLog
    $verdicts['normcheck'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE; see the runs log)" }
    $PSNativeCommandUseErrorActionPreference = $true

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'DESCRIBE', 'DESCRIBE_STORED', 'COMMAND_REGISTRY') {
        $rel = "tmp\sysfunctypes_$($spec.ToLower())_$stamp.log"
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
    $verdicts['SYSFUNC.dbf unchanged'] = if ((Get-FileHash -LiteralPath $dbf).Hash -eq $dbfBefore) { 'PASS' } else { 'FAIL (something wrote the table)' }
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
    Write-Host '==== DQ-0012, SYSFUNC types check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
