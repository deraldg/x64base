# Windows check for the columnar demo stopping point (PR 605, DQ-0205, AIF-209;
# owner 2026-12-20 PT "let's finish columnar to a reasonable stopping point,
# for a demo"). CLI only.
# Builds dottalkpp in the existing D:\code\ccode build (Release; waits for any
# other build first), runs the ODBC driver build + tests, stages the fresh exe,
# then:
#   - the graded column-copy specs (XCOL_SQLSEL_SKIP moved, XCOL_SQLSEL_AGG,
#     XCOL_MERGE, XCOL_DELTA_READ, XCOL_DELTA, XCOL_BUILD, XCOL_FRESHNESS,
#     COUNT_ORDER, INDEX_AGG) and src\tests\test_xcol_cli.py;
#   - the new demo: tools\demos\run_demo.py columnar_tour (CURRENT/DRIFTED);
#   - 1M lone SELECT COUNT(*) WHERE on a scratch copy of the kept table
#     %TEMP%\c0a-bench\C0C1M.dbf: AUTO (column copy) vs OFF, same answer;
#   - TPC-H-derived SF0.01 and SF1 (the bundles already on this machine):
#     the oracle once without column copies, BUILDCOL on the 8 tables, the
#     oracle again, then DROPCOL so the bundles are as they were. Expect the
#     same correctness and about the same time: the copy answers only plain
#     one-table aggregates and WHERE block skipping, and TPC-H's queries are
#     joins, GROUP BY and expressions over unclustered dates.
#   - the curated suite and the ODBC regression.
# This is a LONG run (the two SF1 oracle runs are about 12 minutes each).
# Fallback if anything looks wrong: SET COLUMNAR OFF, or revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-COLDEMO-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\coldemo_check_$stamp.log"
$suiteLogRel = "tmp\coldemo_suite_$stamp.log"
$runLog = Join-Path $data "tmp\coldemo_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
$script:coldemoBuilt = @()

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor c227ab3e9 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'PR 605 is not merged into development yet (commit c227ab3e9 is missing). Merge PR 605 on GitHub, then run this script again.'
    }
    $verdicts['PR 605 present'] = 'PASS'

    Write-Host 'Building dottalkpp (output in the runs log)...'
    # dottalkpp depends on arctictalk_workbench, and with DOTTALK_STAGE_WORKBENCH
    # ON its post-build step copies the Workbench into dottalkpp\bin. If a
    # Workbench is running from there (another thread's test), that copy fails
    # and the build stops before dottalkpp. The Workbench exe itself is built,
    # so a second build finds it up to date, skips the copy and goes on.
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', '--config', 'Release')
    $PSNativeCommandUseErrorActionPreference = $false
    # Another build writing D:\code\ccode\build at the same time (another
    # thread's check, an IDE) makes LINK/LIB fail with LNK1104 on a file it is
    # still writing. Name every compiler/linker/MSBuild process running now,
    # wait (up to 10 min) until none is left, then build once more. An idle
    # MSBuild node kept for reuse (command line has /nodemode:) is not a build:
    # it waits for work and builds nothing, so it is not waited for.
    function Get-OtherBuilds {
        @(Get-CimInstance Win32_Process -Filter "Name='MSBuild.exe' OR Name='cl.exe' OR Name='link.exe' OR Name='lib.exe' OR Name='cmake.exe' OR Name='ninja.exe'" -ErrorAction SilentlyContinue |
            Where-Object { $_.ProcessId -ne $PID -and "$($_.CommandLine)" -notmatch '/nodemode:' })
    }
    function Describe-Builds($procs) {
        ($procs | ForEach-Object {
            $par = Get-CimInstance Win32_Process -Filter "ProcessId=$($_.ParentProcessId)" -ErrorAction SilentlyContinue
            $cmd = "$($_.CommandLine)"; if ($cmd.Length -gt 120) { $cmd = $cmd.Substring(0, 120) + '...' }
            "$($_.Name) PID $($_.ProcessId) (parent $(if ($par) { "$($par.Name) PID $($par.ProcessId)" } else { 'exited' })): $cmd"
        }) -join '; '
    }
    $others = Get-OtherBuilds
    if ($others.Count -gt 0) {
        "Builds already running before this one: $(Describe-Builds $others)" | Out-File -Append -FilePath $runLog
        Write-Host "Another build is running ($($others.Count) process(es)); waiting up to 10 minutes for it to finish..."
        $deadline = (Get-Date).AddMinutes(10)
        while ((Get-OtherBuilds).Count -gt 0 -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 10 }
        $verdicts['Other build before ours'] = "WAITED ($(Describe-Builds $others))"
    }
    $mark = if (Test-Path $runLog) { (Get-Content $runLog).Count } else { 0 }
    cmake @buildArgs *>&1 | Out-File -Append -FilePath $runLog
    $rc = $LASTEXITCODE
    for ($try = 1; $rc -ne 0 -and $try -le 2; $try++) {
        $tailLog = Get-Content $runLog | Select-Object -Skip $mark
        if ($tailLog -match 'StageWorkbench: could not copy') {
            $verdicts['Workbench staging'] = 'WARN (a running Workbench held dottalkpp\bin\arctictalk_workbench.exe; not staged, built again without it)'
        }
        elseif ($tailLog -match 'LNK1104') {
            $held = ($tailLog | Where-Object { $_ -match 'LNK1104' } | Select-Object -First 1).Trim()
            $now = Get-OtherBuilds
            $verdicts["Build retry $try"] = "WARN ($($held.Substring(0, [Math]::Min(160, $held.Length))); other builds then: $(if ($now.Count) { Describe-Builds $now } else { 'none seen' }))"
            $deadline = (Get-Date).AddMinutes(10)
            while ((Get-OtherBuilds).Count -gt 0 -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 10 }
            Start-Sleep -Seconds 5
        }
        else { break }
        $mark = (Get-Content $runLog).Count
        cmake @buildArgs *>&1 | Out-File -Append -FilePath $runLog
        $rc = $LASTEXITCODE
    }
    $PSNativeCommandUseErrorActionPreference = $true
    if ($rc -ne 0) { throw "cmake build failed (exit $rc); see the runs log" }
    $verdicts['Build (Release)'] = 'PASS'

    Write-Host 'Building and running the ODBC driver tests (a few minutes)...'
    $PSNativeCommandUseErrorActionPreference = $false
    ctest --test-dir build -C Release -R '^odbc_driver_build_and_test$' -V *>&1 | Out-File -Append -FilePath $runLog
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $verdicts['odbc_driver_build_and_test'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (ctest exit $rc, see the runs log)" }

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

    # Specs through REGRESSION's own log option; a missing log is a FAIL, an
    # ungraded spec is reported as NOT GRADED (all of these have validators).
    foreach ($spec in 'XCOL_SQLSEL_SKIP', 'XCOL_SQLSEL_AGG', 'XCOL_MERGE', 'XCOL_DELTA_READ', 'XCOL_DELTA', 'XCOL_BUILD', 'XCOL_FRESHNESS', 'XCOL_SKIP', 'COUNT_ORDER', 'INDEX_AGG') {
        $rel = "tmp\coldemo_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (it ran; nothing checked it)' }
            else { "FAIL (see $log)" }
    }

    # Torn / damaged / multi-block column copies through the real CLI.
    $cli = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe'
    $PSNativeCommandUseErrorActionPreference = $false
    $pyOut = & $py12 .\src\tests\test_xcol_cli.py --cli $cli 2>&1 | Out-String
    $PSNativeCommandUseErrorActionPreference = $true
    $pyOut | Out-File -Append -FilePath $runLog
    $sum = [regex]::Match($pyOut, 'XCOLCLI: (\d+)/(\d+) PASS')
    $verdicts['test_xcol_cli.py'] = if ($sum.Success -and $sum.Groups[1].Value -eq $sum.Groups[2].Value) { "PASS ($($sum.Value))" }
        else {
            $f = ($pyOut -split "`n") | Where-Object { $_ -match 'XCOLCLI \w+: FAIL' } | Select-Object -First 2
            "FAIL ($(if ($f) { ($f -join ' / ').Trim() } else { 'see the runs log' }))"
        }

    # The demo, replayed against its golden transcript with the staged exe.
    Write-Host 'Replaying the columnar_tour demo...'
    $PSNativeCommandUseErrorActionPreference = $false
    $demoOut = & $py12 -I .\tools\demos\run_demo.py columnar_tour --exe $rt 2>&1 | Out-String
    $PSNativeCommandUseErrorActionPreference = $true
    $demoOut | Out-File -Append -FilePath $runLog
    $dl = [regex]::Match($demoOut, 'DEMO columnar_tour: (\w+)')
    $verdicts['Demo columnar_tour'] = if ($dl.Success -and $dl.Groups[1].Value -eq 'CURRENT') { 'CURRENT (matches its golden transcript)' }
        elseif ($dl.Success) { "$($dl.Groups[1].Value) (the diff is in the runs log)" }
        else { 'NO VERDICT (see the runs log)' }

    # 1M lone COUNT(*) WHERE: a scratch copy of the kept 1M table, so the kept
    # table is never written. BUILDCOL, then each query run is one datarun call
    # (start-up included): AUTO (column copy) vs OFF. Same answer; the AUTO
    # trace must say the count came from the column copy.
    $kept = Join-Path $env:TEMP 'c0a-bench\C0C1M.dbf'
    $scratch = Join-Path $env:TEMP "coldemo_$stamp"
    if (-not (Test-Path -LiteralPath $kept)) {
        $verdicts['1M COUNT(*) WHERE'] = "SKIPPED ($kept not found; the C0c check builds it)"
    }
    elseif ($scratch -match '\s') {
        $verdicts['1M COUNT(*) WHERE'] = "SKIPPED (temp path has a space: $scratch)"
    }
    else {
        New-Item -ItemType Directory -Path $scratch | Out-Null
        $w = Join-Path $scratch 'R1M.dbf'
        Copy-Item -LiteralPath $kept -Destination $w
        .\datarun.ps1 -CommandLines 'SET TALK OFF', "USE $w", 'BUILDCOL', 'USE' *>&1 | Out-File -Append -FilePath $runLog
        $bad = @()
        $rows = @()
        foreach ($q in 'SELECT COUNT(*) FROM R1M WHERE C > 50', 'SELECT COUNT(*) FROM R1M WHERE A >= 500000 AND A < 500100') {
            $res = @{}
            foreach ($mode in 'AUTO', 'OFF') {
                $sw = [Diagnostics.Stopwatch]::StartNew()
                $out = .\datarun.ps1 -CommandLines 'SET TALK OFF', "USE $w", 'BUILDCOL TRACE ON', "SET COLUMNAR $mode", "SQLSEL $q", 'USE' *>&1 | Out-String
                $sw.Stop()
                "---- SQLSEL $q ($mode) ----" | Out-File -Append -FilePath $runLog
                $out | Out-File -Append -FilePath $runLog
                $n = [regex]::Match($out, '(?m)^\s*COUNT\(\*\)\s*\r?\n\s*(\d+)')
                $res[$mode] = @{ s = [Math]::Round($sw.Elapsed.TotalSeconds, 2); n = $(if ($n.Success) { $n.Groups[1].Value } else { '?' }); copy = ($out -match 'XCOL: SQLSEL COUNT\(\*\) read from the column copy') }
            }
            if ($res['AUTO'].n -eq '?' -or $res['AUTO'].n -ne $res['OFF'].n) { $bad += "$q ($($res['AUTO'].n) vs $($res['OFF'].n))" }
            if (-not $res['AUTO'].copy) { $bad += "$q (AUTO did not read the column copy)" }
            $rows += "$($q -replace '^SELECT COUNT\(\*\) FROM R1M ', ''): AUTO $($res['AUTO'].s) s / OFF $($res['OFF'].s) s (count $($res['OFF'].n))"
        }
        $verdicts['1M COUNT(*) WHERE'] = if ($bad.Count -eq 0) { 'PASS (same counts AUTO and OFF; AUTO read the column copy)' } else { "FAIL ($($bad -join ', '))" }
        $i = 1
        foreach ($r in $rows) { $verdicts["  1M run $i"] = $r; $i++ }
        $links = @(Get-ChildItem -LiteralPath $scratch -Recurse -Force | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint })
        if ($links.Count -eq 0) {
            $size = [Math]::Round(((Get-ChildItem -LiteralPath $scratch -Recurse -File | Measure-Object Length -Sum).Sum) / 1MB, 1)
            Remove-Item -LiteralPath $scratch -Recurse -Force
            $verdicts['Scratch removed'] = "$scratch ($size MB)"
        }
        else { $verdicts['Scratch removed'] = "NO (a link inside $scratch; left in place)" }
    }

    # TPC-H-derived: the oracle without and then with column copies on the
    # bundles already built on this machine. The copies are DROPCOL'ed in the
    # finally block below, so the bundles end as they began.
    $duck = $env:X64BASE_DUCKDB
    if (-not $duck) { $c = Get-Command duckdb -ErrorAction SilentlyContinue; if ($c) { $duck = $c.Source } }
    if (-not $duck -and $env:LOCALAPPDATA) {
        $c = Get-ChildItem -Path (Join-Path $env:LOCALAPPDATA 'duckdb\cli') -Recurse -Filter duckdb.exe -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($c) { $duck = $c.FullName }
    }
    $bundle = 'dottalkpp\data\systems\tpch_derived'
    $tables = 'region', 'nation', 'part', 'supplier', 'partsupp', 'customer', 'orders', 'lineitem'
    foreach ($sf in '0.01', '1') {
        $tag = 'sf' + $sf.Replace('.', '_')
        $rel = "systems/tpch_derived/$tag"
        $key = "TPC-H SF$sf"
        if (-not $duck) { $verdicts[$key] = 'SKIPPED (DuckDB CLI not found: X64BASE_DUCKDB, PATH, %LOCALAPPDATA%\duckdb\cli)'; continue }
        if (-not (Test-Path (Join-Path $bundle "$tag\dbf\lineitem.dbf"))) { $verdicts[$key] = "SKIPPED (no $bundle\$tag\dbf\lineitem.dbf; build it with run_tpch.ps1 -SF $sf)"; continue }
        $paths = @('SET TALK OFF', "SET PATH DBF $rel/dbf", "SET PATH INDEXES $rel/indexes", "SET PATH LMDB $rel/lmdb")
        $runs = @{}
        foreach ($phase in 'without', 'with') {
            if ($phase -eq 'with') {
                Write-Host "TPC-H SF${sf}: BUILDCOL on the 8 tables..."
                $bl = @()
                foreach ($t in $tables) { $bl += @("USE $t", 'BUILDCOL', 'USE') }
                $sw = [Diagnostics.Stopwatch]::StartNew()
                $bo = .\datarun.ps1 -CommandLines ($paths + $bl) *>&1 | Out-String
                $sw.Stop()
                $bo | Out-File -Append -FilePath $runLog
                $built = ([regex]::Matches($bo, 'BUILDCOL: \d+ rows')).Count
                $script:coldemoBuilt += @(, @($rel, $paths))
                $verdicts["  $key BUILDCOL"] = "$built of 8 tables in $([Math]::Round($sw.Elapsed.TotalSeconds, 1)) s"
            }
            Write-Host "TPC-H SF${sf}: oracle $phase column copies (SF1 takes about 12 minutes)..."
            $PSNativeCommandUseErrorActionPreference = $false
            $oo = & $py12 -I (Join-Path $bundle 'scripts\tpch_bundle.py') oracle --sf $sf --duckdb $duck --engine $rt --duckdb-threads default 2>&1 | Out-String
            $PSNativeCommandUseErrorActionPreference = $true
            "---- TPC-H SF$sf oracle $phase copies ----" | Out-File -Append -FilePath $runLog
            $oo | Out-File -Append -FilePath $runLog
            $tot = [regex]::Match($oo, 'TOTAL (\d+) pass, (\d+) fail, (\d+) gap of (\d+)[^;]*; correctness (\w+); engine run \(open \+ \d+ queries\) ([\d.]+) s')
            $ins = [regex]::Match($oo, 'answered queries \((\d+)\): engine ([\d.]+) s')
            $runs[$phase] = @{ ok = $tot.Success; pass = $tot.Groups[1].Value; fail = $tot.Groups[2].Value; gap = $tot.Groups[3].Value; of = $tot.Groups[4].Value; corr = $tot.Groups[5].Value; s = $tot.Groups[6].Value; q = $(if ($ins.Success) { $ins.Groups[2].Value } else { '?' }) }
            $verdicts["  $key $phase copies"] = if ($tot.Success) { "$($tot.Groups[1].Value) pass / $($tot.Groups[2].Value) fail / $($tot.Groups[3].Value) gap of $($tot.Groups[4].Value); engine run $($tot.Groups[6].Value) s (queries in session $($runs[$phase].q) s)" } else { 'NO TOTAL LINE (see the runs log)' }
        }
        $verdicts[$key] = if ($runs['without'].ok -and $runs['with'].ok -and $runs['with'].corr -eq 'PASS' -and $runs['with'].pass -eq $runs['without'].pass) { "PASS (same correctness with and without copies; queries in session $($runs['without'].q) s -> $($runs['with'].q) s)" }
            else { 'FAIL (see the two lines below and the runs log)' }
    }

    Write-Host 'Running the curated suite...'
    .\datarun.ps1 -CommandLines "REGRESSION CURATED SUITE QUIET LOG $suiteLogRel" *>&1 | Out-File -Append -FilePath $runLog
    $suiteLog = Join-Path $data $suiteLogRel
    if (-not (Test-Path $suiteLog)) { throw "the curated suite wrote no log; see the runs log" }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }
    Write-Host 'Running the ODBC driver regression, both flavors (the longest step; output in the runs log)...'
    $odbcSummary = Join-Path $data "tmp\coldemo_odbc_summary_$stamp.txt"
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
            $verdicts["ODBC regression $fl"] = if (-not $fline) { 'FAIL (no line in the summary)' }
                else { $t = ($fline.Line -replace "^FLAVOR ${fl}: ", '') -creplace '\bFAIL 0\b', 'fail 0'; $t.Substring(0, [Math]::Min(110, $t.Length)) }
        }
        $verdicts['ODBC driver regression'] = if (Select-String -Path $odbcSummary -SimpleMatch 'ODBC_REGRESSION_VERDICT: PASS' -Quiet) { 'PASS' } else { "FAIL (see $odbcSummary)" }
    }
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
    # Put the TPC-H bundles back as they were: drop the copies this run built.
    foreach ($b in @($script:coldemoBuilt)) {
        if (-not $b) { continue }
        $dl = @()
        foreach ($t in 'region', 'nation', 'part', 'supplier', 'partsupp', 'customer', 'orders', 'lineitem') { $dl += @("USE $t", 'DROPCOL', 'USE') }
        try {
            $do = .\datarun.ps1 -CommandLines ($b[1] + $dl) *>&1 | Out-String
            $do | Out-File -Append -FilePath $runLog
            $verdicts["Copies dropped ($($b[0]))"] = "$(([regex]::Matches($do, 'DROPCOL: removed ')).Count) of 8 copies removed"
        }
        catch { $verdicts["Copies dropped ($($b[0]))"] = "FAILED ($($_.Exception.Message)); run DROPCOL on its tables" }
    }
    Write-Host ''
    Write-Host '==== Columnar demo check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-30} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
