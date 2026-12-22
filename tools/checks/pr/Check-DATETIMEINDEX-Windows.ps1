# Windows check for DQ-0250 step 2: an index on a datetime (T) field orders and
# seeks by time. Owner "Approve all, start step 2" 2026-12-22 PT (ruling MS-e).
# Builds dottalkpp and the datetime-key unit test in the existing
# D:\code\ccode build (Release; waits for other builds), stages the fresh exe,
# runs the unit test, the key format test, the new DATETIME_INDEX spec and the
# index specs, then the curated suite and the ODBC driver regression (the lmdb
# driver writes the same keys). Lists nothing to rebuild: an old T index is
# refused with the rebuild command when it is opened.
# Fallback: revert the PR, then BUILDLMDB / REINDEX any T index built since.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-DATETIMEINDEX-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\datetimeindex_check_$stamp.log"
$suiteLogRel = "tmp\datetimeindex_suite_$stamp.log"
$runLog = Join-Path $data "tmp\datetimeindex_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor a944eaf2d2 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0250 step 2 PR is not merged into development yet (commit a944eaf2d2 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0250 step 2 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp and the unit test (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_datetime_key_test', '--config', 'Release')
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

    # The unit test: byte order of the key is time order.
    $ut = Get-ChildItem -Path build -Recurse -Filter 'dottalkpp_datetime_key_test.exe' -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\Release\\' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $ut) { $verdicts['Unit test datetime_key'] = 'FAIL (exe not found under build)' }
    else {
        $PSNativeCommandUseErrorActionPreference = $false
        & $ut.FullName *>&1 | Out-File -Append -FilePath $runLog
        $urc = $LASTEXITCODE
        $PSNativeCommandUseErrorActionPreference = $true
        $verdicts['Unit test datetime_key'] = if ($urc -eq 0) { 'PASS' } else { "FAIL (exit $urc; see the runs log)" }
    }

    # The key format test: stamps, refusals and the rebuild (CMake script).
    $PSNativeCommandUseErrorActionPreference = $false
    cmake "-DDOTTALKPP=$built" "-DWORK=$(Join-Path $data "tmp\datetimeindex_keyfmt_$stamp")" -P src\tests\lmdb_key_format_test.cmake *>&1 | Out-File -Append -FilePath $runLog
    $krc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $verdicts['LMDB key format test'] = if ($krc -eq 0) { 'PASS' } else { "FAIL (exit $krc; see the runs log)" }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'DATETIME_INDEX', 'INXNUMKEY', 'NULL_INX', 'NULL_INDEX', 'CDXSEEK', 'CNX_SEEK', 'CNXLIVE', 'CNX_TREEWALK',
                      'IDXORACLE', 'INDEX_X64', 'INDEX_X64_CNX', 'INDEX_UPKEEP', 'BUILDLMDB_BULK', 'IMPORTSQL_ISO', 'SQLSEL_DATE_RANGE_SEEK') {
        $rel = "tmp\datetimeindex_$($spec.ToLower())_$stamp.log"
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
    if (-not (Test-Path $suiteLog)) { throw 'the curated suite wrote no log; see the runs log' }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }

    Write-Host 'Running the ODBC driver regression, both flavors (the longest step; output in the runs log)...'
    $odbcSummary = Join-Path $data "tmp\datetimeindex_odbc_summary_$stamp.txt"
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
            $verdicts["  ODBC $fl"] = if (-not $fline) { 'FAIL (no line in the summary)' }
                else { $t = ($fline.Line -replace "^FLAVOR ${fl}: ", '') -creplace '\bFAIL 0\b', 'fail 0'; $t.Substring(0, [Math]::Min(110, $t.Length)) }
        }
        $verdicts['ODBC driver regression'] = if (Select-String -Path $odbcSummary -SimpleMatch 'ODBC_REGRESSION_VERDICT: PASS' -Quiet) { 'PASS' } else { "FAIL (see $odbcSummary and build-odbc-regression\reports)" }
    }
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
    Write-Host '==== DQ-0250 step 2, datetime index check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
