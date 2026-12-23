# Windows check for DQ-0235 steps 2 and 3: exact SUM and AVG by rows, in HAVING,
# in windows and from the column copy. Plan and rules (owner "approved"
# 2026-12-22 PT): docs/maintenance/X64BASE_EXACT_DECIMAL_PLAN_V1.md.
# Builds dottalkpp and the exact-decimal unit test in D:\code\ccode\build
# (Release; waits for other builds) and stages the fresh exe. Runs the unit
# test, SQLSEL_EXACT_DECIMAL and the specs that share the code, then
# TPC-H-derived Q01 and Q06 on SF1: the answers must equal the exact ones, and
# the times are compared with the engine from before step 1 (by rows, and from
# the column copy where SF1 has a fresh one; this script builds none). Then the
# Northwind questions, the curated suite and the ODBC driver regression.
# STOP RULE (owner): Q01 or Q06 more than 10% slower is a FAIL here, and the
# work goes back to the owner. Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-EXACTSUM-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\exactsum_check_$stamp.log"
$suiteLogRel = "tmp\exactsum_suite_$stamp.log"
$runLog = Join-Path $data "tmp\exactsum_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
$beforeExe = $null
$script = $null

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 1917eddb86 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0235 steps 2 and 3 PR is not merged into development yet (commit 1917eddb86 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0235 steps 2 and 3 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp and the unit test (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_exact_decimal_test', '--config', 'Release')
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts

    # Two checks never run engine specs in dottalkpp\data at once (CheckWait.ps1).
    Enter-CheckData -Verdicts $verdicts

    # The engine to time against, beside its DLLs. The copy an earlier check set
    # aside 15 minutes before step 1 merged; failing that, the staged exe,
    # which may already have step 1. Our copy is deleted at the end.
    $held = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe.held_20261222_171222'
    $staged = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe'
    $baseName = if (Test-Path $held) { 'before step 1' } else { 'the staged exe' }
    $baseFrom = if (Test-Path $held) { $held } else { $staged }
    if (Test-Path $baseFrom) {
        $beforeExe = Join-Path (Get-Location) "dottalkpp\bin\dottalkpp_before_$stamp.exe"
        Copy-Item -LiteralPath $baseFrom -Destination $beforeExe -Force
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
                      'FOR_ROW_TEST', 'FOR_NULL', 'AGGS_SELECTOR', 'SCAN_BOUND_EVAL', 'XCOL_SQLSEL_AGG', 'SQLSEL_JOIN_SUBQUERY') {
        $rel = "tmp\exactsum_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # TPC-H-derived Q01 and Q06 on SF1. The answers are graded first: the exact
    # totals as DuckDB's DECIMAL gives them, which the doubles missed from the
    # 14th digit on. Then old exe against new, turn about; the fastest of each
    # is compared, since other work on the machine only ever adds time, and a
    # slow result is timed once more before it counts.
    $setup = @('SET TALK OFF', 'SET PATH DBF systems/tpch_derived/sf1/dbf', 'SET PATH INDEXES systems/tpch_derived/sf1/indexes', 'SET PATH LMDB systems/tpch_derived/sf1/lmdb', 'USE lineitem', 'SET TIMER ON')
    $queries = [ordered]@{
        'Q01' = "SQLSEL l_returnflag, l_linestatus, SUM(l_quantity) AS sum_qty, SUM(l_extendedprice) AS sum_base_price, SUM(l_extendedprice * (1 - l_discount)) AS sum_disc_price, SUM(l_extendedprice * (1 - l_discount) * (1 + l_tax)) AS sum_charge, AVG(l_quantity) AS avg_qty, AVG(l_extendedprice) AS avg_price, AVG(l_discount) AS avg_disc, COUNT(*) AS count_order FROM lineitem WHERE l_shipdate <= DATE '1998-12-01' - INTERVAL 90 DAY GROUP BY l_returnflag, l_linestatus ORDER BY l_returnflag, l_linestatus"
        'Q06' = "SQLSEL SUM(l_extendedprice * l_discount) AS revenue FROM lineitem WHERE l_shipdate >= DATE '1994-01-01' AND l_shipdate < DATE '1994-01-01' + INTERVAL 1 YEAR AND l_discount BETWEEN 0.06 - 0.01 AND 0.06 + 0.01 AND l_quantity < 24"
    }
    $exact = @{
        'Q01' = '53758257134.870000 \| 55909065222.827692 ', '1413082168.054100 \| 1469649223.194375 ', '106118230307.605600 \| 110367043872.497010 ', '53741292684.604000 \| 55889619119.831932 '
        'Q06' = , '^[ .]*123141078.228300\s*$'
    }
    $script = Join-Path $data "tmp\exactsum_time_$stamp.dts"
    function Invoke-EngineScript([string]$Exe, [string[]]$Lines) {
        # The engine finds its data from the working folder, as datarun does.
        Set-Content -LiteralPath $script -Value $Lines -Encoding ascii
        Push-Location $data
        try { $text = (& $Exe --script $script 2>&1 | Out-String) } finally { Pop-Location }
        $text | Out-File -Append -FilePath $runLog
        $text
    }
    if (-not (Test-Path (Join-Path $data 'systems\tpch_derived\sf1\dbf\lineitem.dbf'))) {
        $verdicts['Q01 and Q06'] = 'SKIPPED (no SF1 lineitem table; build one with run_tpch.ps1)'
    }
    else {
        foreach ($mode in 'by rows', 'column copy') {
            $on = if ($mode -eq 'by rows') { @('SET COLUMNAR OFF') } else { @('BUILDCOL TRACE ON') }
            foreach ($k in $queries.Keys) {
                Write-Host "$k, $mode..."
                $out = Invoke-EngineScript $rt ($setup + $on + $queries[$k])
                if ($mode -eq 'column copy' -and $out -notmatch 'SQLSEL aggregate read from the column copy') {
                    $verdicts["$k, $mode"] = 'NOT MEASURED (SF1 has no fresh column copy, and this check builds none)'
                    continue
                }
                $missing = @($exact[$k] | Where-Object { $out -notmatch "(?m)$_" })
                $verdicts["$k exact answer, $mode"] = if ($missing.Count) { "FAIL ($($missing.Count) of $(@($exact[$k]).Count) rows not found; see the runs log)" } else { 'PASS' }
                if (-not $beforeExe) { $verdicts["$k time, $mode"] = 'SKIPPED (no older exe to compare with)'; continue }
                $best = @{ before = [double]::MaxValue; after = [double]::MaxValue }
                foreach ($turn in 1..8) {
                    if ($turn -gt 4 -and $best.after -le 1.1 * $best.before) { break }
                    foreach ($side in $(if ($turn % 2) { 'before', 'after' } else { 'after', 'before' })) {
                        $out = Invoke-EngineScript $(if ($side -eq 'before') { $beforeExe } else { $rt }) ($setup + $on + $queries[$k])
                        $times = @([regex]::Matches($out, 'ELAPSED\s*:\s*([0-9.]+)\s*s') | ForEach-Object { [double]$_.Groups[1].Value })
                        if ($times.Count) { $best[$side] = [Math]::Min($best[$side], ($times | Measure-Object -Maximum).Maximum) }
                    }
                }
                $verdicts["$k time, $mode"] = if ($best.before -ge 1e9 -or $best.after -ge 1e9) { 'FAIL (no time; see the runs log)' }
                    else {
                        $change = 100 * ($best.after / $best.before - 1)
                        "{0} ({1} {2:N2} s, now {3:N2} s, {4:+0.0;-0.0;0}%)" -f $(if ($change -gt 10) { 'FAIL: SLOWER BY MORE THAN 10%, STOP' } else { 'PASS' }), $baseName, $best.before, $best.after, $change
                    }
            }
        }
    }

    Write-Host 'Asking the Northwind questions...'
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $report = Join-Path $data "tmp\exactsum_northwind_$stamp.md"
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
    $odbcSummary = Join-Path $data "tmp\exactsum_odbc_summary_$stamp.txt"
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
    Write-Host '==== DQ-0235 steps 2 and 3, exact SUM and AVG check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
