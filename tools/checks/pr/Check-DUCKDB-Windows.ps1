# Windows check for the optional DuckDB add-on (owner 2026-12-22 PT: "bundle it
# like sqlite and lmdb", "it can be build optional"). Builds dottalkpp and the
# DuckDB adapter test in the existing D:\code\ccode build (Release; waits for
# other builds), stages the fresh exe, rebuilds the SYSCMD index over the table
# git delivers, runs the DUCKDB_CMD spec without the DuckDB library, fetches
# the library (20 MB, SHA-256 checked) into a scratch folder under %TEMP%, runs
# the test and the spec again with it, then the curated suite.
# It does NOT install DuckDB: the scratch folder is removed at the end. To
# install it, run tools\duckdb\Get-DuckDB.ps1.
# The merge-check runner (task "x64base Merge Checks") runs this by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-DUCKDB-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\duckdb_check_$stamp.log"
$suiteLogRel = "tmp\duckdb_suite_$stamp.log"
$runLog = Join-Path $data "tmp\duckdb_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
$scratch = Join-Path ([IO.Path]::GetTempPath()) "x64base-duckdb-check-$stamp"
$libBefore = $env:DOTTALK_DUCKDB_LIB

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 084f8cd8f HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DuckDB add-on PR is not merged into development yet (commit 084f8cd8f is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DuckDB PR present'] = 'PASS'

    Write-Host 'Building dottalkpp and the unit test (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_duckdb_adapter_test', '--config', 'Release')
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

    # The index over the SYSCMD table git delivers (it has a DUCKDB row now).
    # An older container also lists a HELP tag that is not a field: 5 of 6 there.
    if (Test-Path (Join-Path $data 'indexes\metadata\SYSCMD.cdx')) {
        $out = .\datarun.ps1 -CommandLines 'SETPATH DBF metadata', 'SETPATH INDEXES indexes/metadata', 'SETPATH LMDB lmdb/metadata', 'USE SYSCMD', 'BUILDLMDB CLEAN SMALL YES' *>&1
        $out | Out-File -Append -FilePath $runLog
        $verdicts['SYSCMD index rebuilt'] = if ($out | Select-String -Pattern 'BUILDLMDB: done OK=5 of [56]' -Quiet) { 'PASS (5 tags)' } else { 'FAIL (see the runs log)' }
    }
    else { $verdicts['SYSCMD index rebuilt'] = 'SKIPPED (this machine has no SYSCMD.cdx)' }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    function Invoke-CheckSpec([string]$Spec, [string]$Label, [string]$MustSay) {
        $rel = "tmp\duckdb_$(($Label -replace '\W+', '_').ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $Spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        if (-not (Test-Path $log)) { return 'FAIL (no spec log written; see the runs log)' }
        if (Select-String -Path $log -Pattern "${Spec}: PASS.*$MustSay" -Quiet) { return 'PASS' }
        return "FAIL (see $log)"
    }

    $env:DOTTALK_DUCKDB_LIB = $null
    if (Test-Path (Join-Path $data '..\bin\duckdb.dll')) {
        $verdicts['Spec DUCKDB_CMD, no library'] = 'SKIPPED (DuckDB is already installed here)'
    }
    else {
        $verdicts['Spec DUCKDB_CMD, no library'] = Invoke-CheckSpec 'DUCKDB_CMD' 'DUCKDB_CMD without' 'not installed here'
    }

    Write-Host 'Fetching DuckDB into a scratch folder (20 MB)...'
    & (Join-Path (Get-Location) 'tools\duckdb\Get-DuckDB.ps1') -OutDir $scratch *>&1 | Out-File -Append -FilePath $runLog
    $dll = Join-Path $scratch 'duckdb.dll'
    $verdicts['Fetch script'] = if ((Test-Path $dll) -and (Test-Path (Join-Path $scratch 'DUCKDB_LICENSE.txt'))) { "PASS ($([math]::Round((Get-Item $dll).Length / 1MB)) MB, licence beside it)" } else { 'FAIL (see the runs log)' }

    $env:DOTTALK_DUCKDB_LIB = $dll
    $ut = Get-ChildItem -Path build -Recurse -Filter 'dottalkpp_duckdb_adapter_test.exe' -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\Release\\' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $ut) { $verdicts['Unit test duckdb_adapter'] = 'FAIL (exe not found under build)' }
    else {
        $PSNativeCommandUseErrorActionPreference = $false
        & $ut.FullName *>&1 | Out-File -Append -FilePath $runLog
        $urc = $LASTEXITCODE
        $PSNativeCommandUseErrorActionPreference = $true
        $verdicts['Unit test duckdb_adapter'] = if ($urc -eq 0) { 'PASS' } else { "FAIL (exit $urc; see the runs log)" }
    }
    $verdicts['Spec DUCKDB_CMD, with the library'] = Invoke-CheckSpec 'DUCKDB_CMD' 'DUCKDB_CMD with' 'library installed'
    $env:DOTTALK_DUCKDB_LIB = $libBefore
    $verdicts['Spec COMMAND_REGISTRY'] = Invoke-CheckSpec 'COMMAND_REGISTRY' 'COMMAND_REGISTRY' ''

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
    $env:DOTTALK_DUCKDB_LIB = $libBefore
    if (Test-Path -LiteralPath $scratch) { Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue }
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Optional DuckDB add-on check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
