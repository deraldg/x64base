# Windows check for DQ-0097: the long-name DATA_DICTIONARY_* set is the dictionary.
# Builds dottalkpp, ddict_export and the dictionary reader test in the existing
# D:\code\ccode build (Release), stages the fresh exe, rebuilds the LMDB copies of the
# eleven dictionary tables (gitignored, so the merge cannot bring them), compares every
# moved row and cell, checks the older DD* files are unchanged, runs the feed tests and
# the dictionary specs, then the curated suite.
# No timing is taken. Fallback: revert the PR, then run BUILDLMDB on the six older
# DATA_DICTIONARY_* tables.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-DDICTLONG-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\ddictlong_check_$stamp.log"
$suiteLogRel = "tmp\ddictlong_suite_$stamp.log"
$runLog = Join-Path $data "tmp\ddictlong_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor e5edc429b829 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0097 PR is not merged into development yet (commit e5edc429b829 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0097 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp and the dictionary tools (output in the runs log)...'
    # dottalkpp depends on arctictalk_workbench, and with DOTTALK_STAGE_WORKBENCH
    # ON its post-build step copies the Workbench into dottalkpp\bin. If a
    # Workbench is running from there (another thread's test), that copy fails
    # and the build stops before dottalkpp. The Workbench exe itself is built,
    # so a second build finds it up to date, skips the copy and goes on.
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'ddict_export', 'dottalkpp_ddict_catalog_view_test', '--config', 'Release')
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

    # LMDB copies hold the rows from before the move until they are rebuilt.
    $dd = Join-Path $data 'datadict'
    $tables = @(Get-ChildItem -LiteralPath $dd -Filter 'DATA_DICTIONARY_*.dbf' | ForEach-Object { $_.BaseName })
    $lines = @("SETPATH DBF $dd", "SETPATH INDEXES $(Join-Path $data 'indexes\datadict')", "SETPATH LMDB $(Join-Path $data 'lmdb\datadict')")
    foreach ($t in $tables) { $lines += "USE $t"; $lines += 'BUILDLMDB CLEAN YES' }
    $lines += 'USE DATA_DICTIONARY_OBJECTS', 'SET ORDER TO CATALOG_OBJECT_ID', 'SEEK OBJ_A05DB9F99A7AD6B36069', '? "MOVED:" + CATALOG_OBJECT_NAME', 'USE'
    $out = .\datarun.ps1 -CommandLines $lines *>&1 | Out-String
    $out | Out-File -Append -FilePath $runLog
    if ($out -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
    $built11 = ([regex]::Matches($out, 'BUILDLMDB: done OK=(\d+) of \1 tags rebuilt')).Count
    $verdicts['LMDB copies rebuilt'] = if ($built11 -eq 11 -and $tables.Count -eq 11) { 'PASS (11 tables)' } else { "FAIL ($built11 of $($tables.Count) tables, see the runs log)" }
    $verdicts['A moved row is found by index'] = if ($out -match 'MOVED:DDRUN') { 'PASS' } else { 'FAIL (see the runs log)' }

    $exporter = Join-Path (Get-Location) 'build\src\Release\ddict_export.exe'
    $viewTest = Join-Path (Get-Location) 'build\src\tests\Release\dottalkpp_ddict_catalog_view_test.exe'
    $steps = [ordered]@{
        'Every moved row and cell'      = { & $py12 tools\datadict\catalog\legacy_move.py check --exporter $exporter }
        'Older DD* files unchanged'     = { & $py12 tools\datadict\catalog\legacy_move.py frozen }
        'Dictionary reader test'        = { & $viewTest }
        'Guard tests'                   = { & $py12 -m unittest tools.fullstack_docs.tests.test_ddict_legacy_move }
        'Dictionary feed tests'         = { & $py12 -m unittest tools.datadict.tests.test_ddict_feed -k native_long_names -k missing_memo -k reference_collision -k exporter_input_list -k committed_feed }
    }
    foreach ($name in $steps.Keys) {
        $PSNativeCommandUseErrorActionPreference = $false
        $out = & $steps[$name] *>&1; $rc = $LASTEXITCODE
        $PSNativeCommandUseErrorActionPreference = $true
        "---- $name (exit $rc)" | Out-File -Append -FilePath $runLog
        $out | Out-File -Append -FilePath $runLog
        $verdicts[$name] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc, see the runs log)" }
    }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'DDICT_FROM', 'DDICT_DIFF', 'METADATA_REPORTS_GOLDEN') {
        $rel = "tmp\ddictlong_$($spec.ToLower())_$stamp.log"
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
    Write-Host '==== Long-name data dictionary (DQ-0097) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
