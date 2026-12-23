# Windows check for DQ-0235 step 1: exact decimal + - *, ROUND, CAST and
# comparisons in SQLSEL and FOR. Owner "approved" 2026-12-22 PT; plan and rules
# in docs/maintenance/X64BASE_EXACT_DECIMAL_PLAN_V1.md.
# Keeps a copy of the staged exe as it was, then builds dottalkpp and the
# exact-decimal unit test in D:\code\ccode\build (Release; waits for other
# builds) and stages the fresh exe. Runs the unit test, the new
# SQLSEL_EXACT_DECIMAL spec and the specs that share the evaluator, times
# TPC-H-derived Q01 and Q06 by rows with the old and the new exe, asks the
# Northwind questions, then runs the curated suite and the ODBC driver
# regression (the driver uses the same SQLSEL code).
# STOP RULE (owner): Q01 or Q06 more than 10% slower is a FAIL here, and the
# work goes back to the owner. Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-EXACTDEC-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\exactdec_check_$stamp.log"
$suiteLogRel = "tmp\exactdec_suite_$stamp.log"
$runLog = Join-Path $data "tmp\exactdec_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
$beforeExe = $null
$script = $null

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor e325eff7b2 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0235 step 1 PR is not merged into development yet (commit e325eff7b2 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0235 step 1 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp and the unit test (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_exact_decimal_test', '--config', 'Release')
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts

    # Two checks never run engine specs in dottalkpp\data at once (CheckWait.ps1).
    Enter-CheckData -Verdicts $verdicts

    # The exe as it was, beside its DLLs, for the timing below. Deleted at the end.
    $staged = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe'
    if (Test-Path $staged) {
        $beforeExe = Join-Path (Get-Location) "dottalkpp\bin\dottalkpp_before_$stamp.exe"
        Copy-Item -LiteralPath $staged -Destination $beforeExe -Force
    }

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

    # The unit test: cases answered by Python's decimal module, and random algebra.
    $ut = Get-ChildItem -Path build -Recurse -Filter 'dottalkpp_exact_decimal_test.exe' -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\Release\\' } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $ut) { $verdicts['Unit test exact_decimal'] = 'FAIL (exe not found under build)' }
    else {
        $PSNativeCommandUseErrorActionPreference = $false
        & $ut.FullName *>&1 | Out-File -Append -FilePath $runLog
        $urc = $LASTEXITCODE
        $PSNativeCommandUseErrorActionPreference = $true
        $verdicts['Unit test exact_decimal'] = if ($urc -eq 0) { 'PASS' } else { "FAIL (exit $urc; see the runs log)" }
    }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'SQLSEL_EXACT_DECIMAL', 'SQLSEL_LONG_DIGITS', 'SQLSEL_CASCADE', 'SQLSEL_STANDARD_SQL', 'SQLSEL_DS_ROUND2',
                      'SQLSEL_PREDICATES', 'SQLSEL_NULL_CASE', 'SQLSEL_DERIVED', 'SQLSEL_WINDOW', 'SQLSEL_DATE_ARITH', 'SQLSEL_DML',
                      'FOR_ROW_TEST', 'FOR_NULL', 'AGGS_SELECTOR', 'SCAN_BOUND_EVAL', 'XCOL_SQLSEL_AGG') {
        $rel = "tmp\exactdec_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # TPC-H-derived Q01 and Q06 by rows, old exe against new, turn about. The
    # fastest of each is compared: other work on the machine only ever adds time.
    # A slow result is timed twice more before it counts, for the same reason.
    $bundleTag = 'sf0_1', 'sf1' | Where-Object { Test-Path (Join-Path $data "systems\tpch_derived\$_\dbf\lineitem.dbf") } | Select-Object -First 1
    $setup = @('SET TALK OFF', "SET PATH DBF systems/tpch_derived/$bundleTag/dbf", "SET PATH INDEXES systems/tpch_derived/$bundleTag/indexes", "SET PATH LMDB systems/tpch_derived/$bundleTag/lmdb", 'USE lineitem', 'SET COLUMNAR OFF', 'SET TIMER ON')
    $queries = [ordered]@{
        'Q01' = "SQLSEL l_returnflag, l_linestatus, SUM(l_quantity) AS sum_qty, SUM(l_extendedprice) AS sum_base_price, SUM(l_extendedprice * (1 - l_discount)) AS sum_disc_price, SUM(l_extendedprice * (1 - l_discount) * (1 + l_tax)) AS sum_charge, AVG(l_quantity) AS avg_qty, AVG(l_extendedprice) AS avg_price, AVG(l_discount) AS avg_disc, COUNT(*) AS count_order FROM lineitem WHERE l_shipdate <= DATE '1998-12-01' - INTERVAL 90 DAY GROUP BY l_returnflag, l_linestatus ORDER BY l_returnflag, l_linestatus"
        'Q06' = "SQLSEL SUM(l_extendedprice * l_discount) AS revenue FROM lineitem WHERE l_shipdate >= DATE '1994-01-01' AND l_shipdate < DATE '1994-01-01' + INTERVAL 1 YEAR AND l_discount BETWEEN 0.06 - 0.01 AND 0.06 + 0.01 AND l_quantity < 24"
    }
    $script = Join-Path $data "tmp\exactdec_time_$stamp.dts"
    function Invoke-EngineScript([string]$Exe, [string[]]$Lines) {
        # The engine finds its data from the working folder, as datarun does.
        Set-Content -LiteralPath $script -Value $Lines -Encoding ascii
        Push-Location $data
        try { $text = (& $Exe --script $script 2>&1 | Out-String) } finally { Pop-Location }
        $text | Out-File -Append -FilePath $runLog
        $text
    }
    if (-not $bundleTag) {
        $verdicts['Q01 and Q06 timing'] = 'SKIPPED (no lineitem table in systems\tpch_derived\sf0_1 or sf1; build one with run_tpch.ps1)'
    }
    elseif (-not $beforeExe) { $verdicts['Q01 and Q06 timing'] = 'SKIPPED (there was no staged exe to compare with)' }
    elseif ((Invoke-EngineScript $beforeExe ($setup + 'SQLSEL COUNT(*) AS N FROM lineitem WHERE ROUND(1.005, 2) = 1.01 AND l_orderkey = 1')) -notmatch '(?m)^[ .]*0\s*$') {
        $verdicts['Q01 and Q06 timing'] = 'SKIPPED (the staged exe already had this change, or did not answer; nothing to compare with)'
    }
    else {
        $turns = if ($bundleTag -eq 'sf0_1') { 6 } else { 3 }
        Write-Host "Timing Q01 and Q06 on $bundleTag, old and new exe, $turns to $(3 * $turns) turns each..."
        foreach ($k in $queries.Keys) {
            $best = @{ before = [double]::MaxValue; after = [double]::MaxValue }
            $rows = @{}
            foreach ($turn in 1..(3 * $turns)) {
                if ($turn -gt $turns -and ($turn - 1) % $turns -eq 0 -and $best.after -le 1.1 * $best.before) { break }
                foreach ($side in $(if ($turn % 2) { 'before', 'after' } else { 'after', 'before' })) {
                    $out = Invoke-EngineScript $(if ($side -eq 'before') { $beforeExe } else { $rt }) ($setup + $queries[$k])
                    $times = @([regex]::Matches($out, 'ELAPSED\s*:\s*([0-9.]+)\s*s') | ForEach-Object { [double]$_.Groups[1].Value })
                    if ($times.Count) { $best[$side] = [Math]::Min($best[$side], ($times | Measure-Object -Maximum).Maximum) }
                    $rows[$side] = @([regex]::Matches($out, '(?m)^[ .]*([^\r\n]* \| [^\r\n]*|-?[0-9][0-9.]*)\s*$') | ForEach-Object { $_.Groups[1].Value.Trim() }) -join ' / '
                }
            }
            $verdicts["$k by rows, $bundleTag"] = if ($best.before -ge 1e9 -or $best.after -ge 1e9 -or -not $rows.after) { 'FAIL (no answer or no time; see the runs log)' }
                elseif ($rows.before -ne $rows.after) { 'FAIL (old and new answers differ; see the runs log)' }
                else {
                    $change = 100 * ($best.after / $best.before - 1)
                    "{0} (before {1:N2} s, after {2:N2} s, {3:+0;-0;0}%)" -f $(if ($change -gt 10) { 'FAIL: SLOWER BY MORE THAN 10%, STOP' } else { 'PASS' }), $best.before, $best.after, $change
                }
        }
    }

    Write-Host 'Asking the Northwind questions...'
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $report = Join-Path $data "tmp\exactdec_northwind_$stamp.md"
    $PSNativeCommandUseErrorActionPreference = $false
    & $py12 'tools\recipes\run_recipe.py' run RCP.NORTHWIND.SQLSEL *>&1 | Out-File -Append -FilePath $runLog
    & $py12 'dottalkpp\data\systems\northwind\conformance\northwind_conformance.py' --engines x64base --report $report *>&1 | Out-File -Append -FilePath $runLog
    $nrc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $n27 = (Test-Path $report) -and (Select-String -Path $report -Pattern '^\| N27 .*\| MATCH \|' -Quiet)
    $verdicts['Northwind questions (x64base)'] = if ($nrc -eq 0 -and $n27) { 'PASS (N27, exact decimals, now matches)' } else { "FAIL (exit $nrc, N27 matches: $n27; see $report)" }

    Write-Host 'Running the curated suite...'
    .\datarun.ps1 -CommandLines "REGRESSION CURATED SUITE QUIET LOG $suiteLogRel" *>&1 | Out-File -Append -FilePath $runLog
    $suiteLog = Join-Path $data $suiteLogRel
    if (-not (Test-Path $suiteLog)) { throw 'the curated suite wrote no log; see the runs log' }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }

    Write-Host 'Running the ODBC driver regression, both flavors (the longest step; output in the runs log)...'
    $odbcSummary = Join-Path $data "tmp\exactdec_odbc_summary_$stamp.txt"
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
    foreach ($f in $beforeExe, $script) { if ($f -and (Test-Path -LiteralPath $f)) { Remove-Item -LiteralPath $f -Force -ErrorAction SilentlyContinue } }
    Write-Host ''
    Write-Host '==== DQ-0235 step 1, exact decimal check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
