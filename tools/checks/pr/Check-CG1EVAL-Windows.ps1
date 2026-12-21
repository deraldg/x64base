# Windows check for columnar step 2, CG-1 (DQ-0245): the shared batch
# evaluator, and SUM / AVG of + - * / over N/F fields read from the column
# copy (TPC-H Q06). Owner "Accept all, start CG-1" 2026-12-21 PT (rulings
# CG-a..CG-f). Answers must not change: every value is rounded as the row
# path rounds it (ruling CG-c).
# Builds dottalkpp and the rounding unit test in the existing D:\code\ccode
# build (Release; waits for other builds), stages the fresh exe, runs the
# rounding test (13M values against std::to_string / std::stod), the column
# copy specs (XCOL_SQLSEL_AGG gains block G13), then TPC-H-derived Q06 and a
# two-expression aggregate on the SF1 bundle's lineitem with the copy (AUTO)
# and without it (OFF): answers must be the same, times are information. If
# lineitem had no column copy before, the script builds one and drops it
# again; one that was there is kept (and rebuilt if stale). Then the curated
# suite and the ODBC driver regression (the driver build shares the changed
# file; its path is untouched).
# Fallback: SET COLUMNAR OFF, or revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-CG1EVAL-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\cg1eval_check_$stamp.log"
$suiteLogRel = "tmp\cg1eval_suite_$stamp.log"
$runLog = Join-Path $data "tmp\cg1eval_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
$dropLineitemCopy = $false
$bundleRel = 'systems/tpch_derived/sf1'
$bundle = Join-Path $data 'systems\tpch_derived\sf1'

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor cbcc0e8635 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The CG-1 PR is not merged into development yet (commit cbcc0e8635 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['CG-1 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp and the rounding test (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_text_round_test', '--config', 'Release')
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts

    $roundT = Get-ChildItem -LiteralPath (Join-Path (Get-Location) 'build') -Recurse -Filter 'dottalkpp_text_round_test.exe' |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $roundT) { throw 'dottalkpp_text_round_test.exe was not found under build\ (see the runs log)' }
    $PSNativeCommandUseErrorActionPreference = $false
    $out = & $roundT.FullName 2>&1
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $out | Out-File -Append -FilePath $runLog
    $line = ($out | Select-String -Pattern '^text_round: ' | Select-Object -Last 1)
    $verdicts['Rounding test (13M values)'] = if ($rc -eq 0 -and $line -and $line.Line -match ' 0 differ') { "PASS ($($line.Line.Trim()))" }
        else { "FAIL (exit $rc; $(if ($line) { $line.Line.Trim() } else { 'no summary line' }))" }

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

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'XCOL_SQLSEL_AGG', 'XCOL_SQLSEL_SKIP', 'XCOL_SKIP', 'XCOL_DELTA_READ', 'XCOL_MERGE', 'INDEX_AGG', 'SCAN_BOUND_EVAL') {
        $rel = "tmp\cg1eval_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # TPC-H-derived SF1 lineitem: Q06 and a two-expression aggregate, with the
    # column copy (AUTO) and without (OFF). Same answers required.
    if (-not (Test-Path (Join-Path $bundle 'dbf\lineitem.dbf'))) {
        $verdicts['TPC-H SF1 Q06'] = "SKIPPED (no $bundle\dbf\lineitem.dbf; build it with run_tpch.ps1 -SF 1)"
    }
    else {
        $paths = @('SET TALK OFF', "SET PATH DBF $bundleRel/dbf", "SET PATH INDEXES $bundleRel/indexes", "SET PATH LMDB $bundleRel/lmdb")
        $hadCopy = Test-Path (Join-Path $bundle 'dbf\lineitem.xcol')
        $dropLineitemCopy = -not $hadCopy
        Write-Host "TPC-H SF1: BUILDCOL on lineitem ($(if ($hadCopy) { 'a copy was there; rebuilt, kept' } else { 'no copy before; dropped at the end' }))..."
        $sw = [Diagnostics.Stopwatch]::StartNew()
        $bo = .\datarun.ps1 -CommandLines ($paths + @('USE lineitem', 'BUILDCOL', 'USE')) *>&1 | Out-String
        $sw.Stop()
        $bo | Out-File -Append -FilePath $runLog
        $verdicts['  BUILDCOL lineitem'] = if ($bo -match 'BUILDCOL: (\d+) rows') { "$($Matches[1]) rows in $([Math]::Round($sw.Elapsed.TotalSeconds, 1)) s" } else { 'FAIL (no BUILDCOL line; see the runs log)' }
        $q = [ordered]@{
            'Q06' = "SQLSEL SUM(l_extendedprice * l_discount) AS revenue FROM lineitem WHERE l_shipdate >= DATE '1994-01-01' AND l_shipdate < DATE '1994-01-01' + INTERVAL 1 YEAR AND l_discount BETWEEN 0.06 - 0.01 AND 0.06 + 0.01 AND l_quantity < 24"
            'Two expression sums' = "SQLSEL SUM(l_extendedprice * (1 - l_discount)), AVG(l_extendedprice * (1 - l_discount) * (1 + l_tax)), COUNT(*) FROM lineitem WHERE l_shipdate <= DATE '1998-12-01' - INTERVAL 90 DAY"
        }
        foreach ($k in $q.Keys) {
            $res = @{}
            foreach ($mode in 'AUTO', 'OFF') {
                $out = .\datarun.ps1 -CommandLines ($paths + @('USE lineitem', 'BUILDCOL TRACE ON', "SET COLUMNAR $mode", 'SET TIMER ON', $q[$k], 'SET TIMER OFF', 'USE')) *>&1 | Out-String
                "---- $k SET COLUMNAR $mode ----" | Out-File -Append -FilePath $runLog
                $out | Out-File -Append -FilePath $runLog
                $vals = @([regex]::Matches($out, '(?m)^[ .]*(-?[0-9][0-9.]*( \| -?[0-9][0-9.]*)*)\s*$') | ForEach-Object { $_.Groups[1].Value })
                $times = @([regex]::Matches($out, 'ELAPSED\s*:\s*([0-9.]+)\s*s') | ForEach-Object { [double]$_.Groups[1].Value })
                $res[$mode] = @{ vals = ($vals -join ' / '); time = $(if ($times.Count) { ($times | Measure-Object -Maximum).Maximum } else { -1 }); copy = ($out -match 'XCOL: SQLSEL aggregate read from the column copy') }
            }
            $same = $res['AUTO'].vals -and ($res['AUTO'].vals -eq $res['OFF'].vals)
            $verdicts["TPC-H SF1 $k"] = if (-not $same) { "FAIL (AUTO '$($res['AUTO'].vals)' vs OFF '$($res['OFF'].vals)'; see the runs log)" }
                elseif (-not $res['AUTO'].copy) { "FAIL (same answer, but the copy did not answer under AUTO; see the runs log)" }
                else { "PASS ($($res['AUTO'].vals); copy {0:N2} s, rows {1:N2} s)" -f $res['AUTO'].time, $res['OFF'].time }
        }
    }

    Write-Host 'Running the curated suite...'
    .\datarun.ps1 -CommandLines "REGRESSION CURATED SUITE QUIET LOG $suiteLogRel" *>&1 | Out-File -Append -FilePath $runLog
    $suiteLog = Join-Path $data $suiteLogRel
    if (-not (Test-Path $suiteLog)) { throw 'the curated suite wrote no log; see the runs log' }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }

    Write-Host 'Running the ODBC driver regression, both flavors (the longest step; output in the runs log)...'
    $odbcSummary = Join-Path $data "tmp\cg1eval_odbc_summary_$stamp.txt"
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
    if ($dropLineitemCopy) {
        try {
            $do = .\datarun.ps1 -CommandLines @('SET TALK OFF', "SET PATH DBF $bundleRel/dbf", "SET PATH INDEXES $bundleRel/indexes", "SET PATH LMDB $bundleRel/lmdb", 'USE lineitem', 'DROPCOL', 'USE') *>&1 | Out-String
            $do | Out-File -Append -FilePath $runLog
            $verdicts['lineitem copy dropped'] = if ($do -match 'DROPCOL: removed ') { 'PASS (as before the check)' } else { 'WARN (no DROPCOL line; run DROPCOL on sf1 lineitem)' }
        }
        catch { $verdicts['lineitem copy dropped'] = "WARN ($($_.Exception.Message)); run DROPCOL on sf1 lineitem" }
    }
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Columnar CG-1 batch evaluator check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
