# Windows check for faster joins step J-1 (DQ-0249): SQLSEL join order by
# estimated stage size, with equal-key classes. Owner card "Accept all, start
# J-1" 2026-12-21 PT (plan "Faster joins from the column copy: plan", rulings
# JN-a..JN-f: answers byte-identical, no engine-core change).
# Builds dottalkpp in the existing D:\code\ccode build (Release; waits for
# other builds), stages the fresh exe, runs the SQLSEL join specs (new:
# SQLSEL_JOIN_ORDER), then TPC-H-derived Q05, Q09 and Q21 on the SF1 bundle
# with the new rule and with DOTTALK_JOIN_ORDER=SIZE (the rule before J-1):
# the result rows must be the same, times are information. Then the curated
# suite and the ODBC driver regression.
# Fallback: DOTTALK_JOIN_ORDER=SIZE, or revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-JOINORDER-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\joinorder_check_$stamp.log"
$suiteLogRel = "tmp\joinorder_suite_$stamp.log"
$runLog = Join-Path $data "tmp\joinorder_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
$bundleRel = 'systems/tpch_derived/sf1'
$bundle = Join-Path $data 'systems\tpch_derived\sf1'

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 15c78a2b6e HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The J-1 PR is not merged into development yet (commit 15c78a2b6e is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['J-1 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp (output in the runs log)...'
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
    foreach ($spec in 'SQLSEL_JOIN_ORDER', 'SQLSEL_JOIN_KEYREAD', 'SQLSEL_JOIN_FAMILY', 'SQLSEL_JOIN_EDGES', 'SQLSEL_LEFT_JOIN', 'SQLSEL_JOIN_SUBQUERY', 'SQLSEL_JOIN_STREAM', 'SQLSEL_INNER_JOIN') {
        $rel = "tmp\joinorder_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # TPC-H-derived SF1: three join queries with the new rule (NEW) and with
    # DOTTALK_JOIN_ORDER=SIZE (OLD). Same answers required.
    if (-not (Test-Path (Join-Path $bundle 'scripts\open.dts'))) {
        $verdicts['TPC-H SF1'] = "SKIPPED (no $bundle\scripts\open.dts; build it with run_tpch.ps1 -SF 1)"
    }
    else {
        $q = [ordered]@{
            'Q05' = "SQLSEL n.n_name, SUM(l.l_extendedprice * (1 - l.l_discount)) AS revenue FROM customer AS c JOIN orders AS o ON c.c_custkey = o.o_custkey JOIN lineitem AS l ON l.l_orderkey = o.o_orderkey JOIN supplier AS s ON l.l_suppkey = s.s_suppkey JOIN nation AS n ON s.s_nationkey = n.n_nationkey JOIN region AS r ON n.n_regionkey = r.r_regionkey WHERE c.c_nationkey = s.s_nationkey AND r.r_name = 'ASIA' AND o.o_orderdate >= DATE '1994-01-01' AND o.o_orderdate < DATE '1994-01-01' + INTERVAL 1 YEAR GROUP BY n.n_name ORDER BY revenue DESC"
            'Q09' = "SQLSEL nation, o_year, SUM(amount) AS sum_profit FROM (SELECT n.n_name AS nation, EXTRACT(YEAR FROM o.o_orderdate) AS o_year, l.l_extendedprice * (1 - l.l_discount) - ps.ps_supplycost * l.l_quantity AS amount FROM part AS p JOIN lineitem AS l ON p.p_partkey = l.l_partkey JOIN supplier AS s ON s.s_suppkey = l.l_suppkey JOIN partsupp AS ps ON ps.ps_suppkey = l.l_suppkey AND ps.ps_partkey = l.l_partkey JOIN orders AS o ON o.o_orderkey = l.l_orderkey JOIN nation AS n ON s.s_nationkey = n.n_nationkey WHERE p.p_name LIKE '%green%') AS profit GROUP BY nation, o_year ORDER BY nation, o_year DESC"
            'Q21' = "SQLSEL s.s_name, COUNT(*) AS numwait FROM supplier AS s JOIN lineitem AS l1 ON s.s_suppkey = l1.l_suppkey JOIN orders AS o ON o.o_orderkey = l1.l_orderkey JOIN nation AS n ON s.s_nationkey = n.n_nationkey WHERE o.o_orderstatus = 'F' AND l1.l_receiptdate > l1.l_commitdate AND EXISTS (SELECT l2.l_orderkey FROM lineitem AS l2 WHERE l2.l_orderkey = l1.l_orderkey AND l2.l_suppkey <> l1.l_suppkey) AND NOT EXISTS (SELECT l3.l_orderkey FROM lineitem AS l3 WHERE l3.l_orderkey = l1.l_orderkey AND l3.l_suppkey <> l1.l_suppkey AND l3.l_receiptdate > l3.l_commitdate) AND n.n_name = 'SAUDI ARABIA' GROUP BY s.s_name ORDER BY numwait DESC, s.s_name LIMIT 100"
        }
        foreach ($k in $q.Keys) {
            $res = @{}
            foreach ($mode in 'NEW', 'OLD') {
                if ($mode -eq 'OLD') { $env:DOTTALK_JOIN_ORDER = 'SIZE' } else { Remove-Item Env:DOTTALK_JOIN_ORDER -ErrorAction SilentlyContinue }
                try {
                    $out = .\datarun.ps1 -CommandLines @("DOTSCRIPT $bundleRel/scripts/open.dts", 'SET TIMER ON', $q[$k], 'SET TIMER OFF', 'CLOSE ALL') *>&1 | Out-String
                }
                finally { Remove-Item Env:DOTTALK_JOIN_ORDER -ErrorAction SilentlyContinue }
                "---- $k $mode ----" | Out-File -Append -FilePath $runLog
                $out | Out-File -Append -FilePath $runLog
                # The result: value rows ('a | b'); SQLSEL trace lines are not rows.
                $rows = @([regex]::Matches($out, '(?m)^[ .]*([^\r\n]* \| [^\r\n]*)\s*$') | ForEach-Object { $_.Groups[1].Value.Trim() } | Where-Object { $_ -notmatch '^SQLSEL' })
                $times = @([regex]::Matches($out, 'ELAPSED\s*:\s*([0-9.]+)\s*s') | ForEach-Object { [double]$_.Groups[1].Value })
                $res[$mode] = @{ rows = ($rows -join ' / '); n = $rows.Count; time = $(if ($times.Count) { ($times | Measure-Object -Maximum).Maximum } else { -1 }); planned = ($out -match 'join order planned by estimated stage size') }
            }
            $same = $res['NEW'].n -gt 0 -and ($res['NEW'].rows -eq $res['OLD'].rows)
            $verdicts["TPC-H SF1 $k"] = if (-not $same) { "FAIL (NEW and OLD results differ or are missing; see the runs log)" }
                elseif (-not $res['NEW'].planned) { "FAIL (same answer, but no 'estimated stage size' plan line under NEW; see the runs log)" }
                else { "PASS ({0} result line(s) the same; new {1:N1} s, old {2:N1} s)" -f $res['NEW'].n, $res['NEW'].time, $res['OLD'].time }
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
    $odbcSummary = Join-Path $data "tmp\joinorder_odbc_summary_$stamp.txt"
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
    Write-Host '==== Faster joins J-1 join order check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
