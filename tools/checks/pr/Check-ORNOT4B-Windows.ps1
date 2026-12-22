# Windows check for DQ-0213 step 4b: OR and NOT in index narrowing. Under SET
# OPTIMIZE ON the FOR commands and LOCATE union an OR whose every side has an
# index set and subtract an exact equality key under NOT or <>; SQLSEL's WHERE
# seek unions an OR whose every side seeks (always on; DOTTALK_SQLSEL_OR_SEEK=0
# keeps the old rule). Every row is still tested in full. Builds dottalkpp in
# the existing D:\code\ccode build (Release), stages the fresh exe, runs the
# report and seek specs, the ODBC driver tests and the ODBC driver regression
# (both flavors; the driver shares the WHERE seek), a 1M-row OFF vs ON run on
# %TEMP%\c0a-bench\C0C1M.dbf (same answers; compare ON with OFF from the same
# run only), then the curated suite.
# Fallback: SET OPTIMIZE OFF (default) for the FOR commands,
# DOTTALK_SQLSEL_OR_SEEK=0 for SQLSEL, or revert the PR.
# Technique credit: Rushmore (the Fox Software development team and
# Dr. David Fulton, FoxPro 2.0; later Microsoft).
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-ORNOT4B-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\ornot4b_check_$stamp.log"
$suiteLogRel = "tmp\ornot4b_suite_$stamp.log"
$runLog = Join-Path $data "tmp\ornot4b_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor c32864cd HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The step 4b OR/NOT PR is not merged into development yet (commit c32864cd is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['Step 4b PR present'] = 'PASS'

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

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'OPTIMIZE_REPORT', 'SQLSEL_TEXT_SEEK', 'SQLSEL_JOIN_KEYREAD', 'SQLSEL_PREDICATES', 'SQLSEL_DML_NULL',
                      'NULLASSERT', 'X64NULLASSERT', 'AGGS_SELECTOR', 'FOR_ROW_TEST', 'FOR_NULL', 'FOR_FIELD_CALL', 'FOR_BANG_NOT',
                      'SCAN_BLOCK_READ', 'SCAN_BOUND_EVAL', 'XCOL_SKIP', 'COUNT_EVAL_REFUSE', 'SORT_ROW_RULES',
                      'SQLSEL_WHERE_SEEK', 'SQLSEL_RANGE_SEEK', 'SQLSEL_DATE_RANGE_SEEK', 'INDEX_AGG', 'INDEX_RIDE_ANY') {
        $rel = "tmp\ornot4b_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    Write-Host 'Building and running the ODBC driver tests (a few minutes)...'
    $PSNativeCommandUseErrorActionPreference = $false
    ctest --test-dir build -C Release -R '^odbc_driver_build_and_test$' -V *>&1 | Out-File -Append -FilePath $runLog
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $verdicts['odbc_driver_build_and_test'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (ctest exit $rc, see the runs log)" }

    Write-Host 'Running the ODBC driver regression, both flavors (the longest step; output in the runs log)...'
    $odbcSummary = Join-Path $data "tmp\ornot4b_odbc_summary_$stamp.txt"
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
                else { $t = ($fline.Line -replace "^FLAVOR ${fl}: ", ''); $t.Substring(0, [Math]::Min(110, $t.Length)) }
        }
        $verdicts['ODBC driver regression'] = if (Select-String -Path $odbcSummary -SimpleMatch 'ODBC_REGRESSION_VERDICT: PASS' -Quiet) { 'PASS' } else { "FAIL (see $odbcSummary)" }
    }

    # 1M rows, OR/NOT with SET OPTIMIZE OFF vs ON, on the kept table from the C0c check
    # (A = RECNO() - 1, C = MOD(A, 10000) / 100, D a date from 1992). Tags A,
    # C and D are built in this script's own scratch folder (SET PATH INDEXES /
    # LMDB), so nothing is written beside the table. SET COLUMNAR OFF keeps a
    # column copy out of it. Answers must match OFF (old SQLSEL rule too) and ON; a
    # third run with SET OPTIMIZE REPORT ON counts the narrowed commands.
    $own = Join-Path $env:TEMP 'c0a-bench\C0C1M.dbf'
    $scratch = Join-Path $env:TEMP "ornot4b_$stamp"
    if (-not (Test-Path -LiteralPath $own)) {
        $verdicts['1M OR/NOT OFF vs ON'] = "SKIPPED ($own not found; the C0c check builds it)"
    }
    elseif ($own -match '\s' -or $scratch -match '\s') {
        $verdicts['1M OR/NOT OFF vs ON'] = "SKIPPED (temp path has a space: $own)"
    }
    else {
        New-Item -ItemType Directory -Path $scratch | Out-Null
        $paths = @('SET TALK OFF', "SET PATH INDEXES $scratch", "SET PATH LMDB $scratch", 'SET COLUMNAR OFF', 'SET DELETED ON', 'SET INDEXTXN ON')
        .\datarun.ps1 -CommandLines ($paths + @("USE $own", 'INDEX ON A TAG A', 'INDEX ON C TAG C', 'INDEX ON D TAG D', 'SET ORDER TO 0', 'USE')) *>&1 | Out-File -Append -FilePath $runLog
        # One command per entry. SET TIMER prints one ELAPSED line per command,
        # so entry i's time is ELAPSED line i. OFF also sets
        # DOTTALK_SQLSEL_OR_SEEK=0, so the SQLSEL lines compare the old rule.
        $cmds = [ordered]@{
            'COUNT FOR A = 1000 OR A = 2000 OR A = 3000'                              = 'COUNT three-key OR'
            'SUM C FOR A = 1000 OR (A >= 5000 AND A < 5400)'                          = 'SUM key OR range'
            'COUNT FOR A >= 1000 AND A < 1500 AND NOT A = 1200'                       = 'COUNT range minus a key'
            'COUNT FOR C = 50 OR C = 60'                                              = 'COUNT C = 50 OR C = 60'
            'SQLSEL SELECT COUNT(*) FROM C0C1M WHERE A = 1000 OR A = 2000 OR A = 3000' = 'SQLSEL three-key OR'
            'SQLSEL SELECT SUM(C) FROM C0C1M WHERE C = 50 OR C = 60'                  = 'SQLSEL SUM, C OR'
            'COUNT FOR A = 1000 OR B = "K000000001"'                                   = 'COUNT OR with an untagged side (declined)'
        }
        $res = @{}
        $savedOr = $env:DOTTALK_SQLSEL_OR_SEEK
        try {
            foreach ($mode in 'OFF', 'ON', 'REPORT') {
                if ($mode -eq 'OFF') { $env:DOTTALK_SQLSEL_OR_SEEK = '0' } else { Remove-Item Env:DOTTALK_SQLSEL_OR_SEEK -ErrorAction SilentlyContinue }
                $lines = @("USE $own", 'SET ORDER TO 0')
                $lines += $(if ($mode -eq 'OFF') { 'SET OPTIMIZE OFF' } else { 'SET OPTIMIZE ON' })
                if ($mode -eq 'REPORT') { $lines += 'SET OPTIMIZE REPORT ON' } else { $lines += 'SET TIMER ON' }
                $lines += @($cmds.Keys) + @('SET TIMER OFF', 'USE')
                $out = .\datarun.ps1 -CommandLines ($paths + $lines) *>&1 | Out-String
                "---- 1M OR/NOT run $mode ----" | Out-File -Append -FilePath $runLog
                $out | Out-File -Append -FilePath $runLog
                # Bare numbers (COUNT, SUM) and SQLSEL's one-cell result rows.
                $vals = @([regex]::Matches($out, '(?m)^[\s|]*(-?[0-9]+(\.[0-9]+)?)[\s|]*$') | ForEach-Object { $_.Groups[1].Value })
                $times = @([regex]::Matches($out, 'ELAPSED\s*:\s*([0-9.]+)\s*s') | ForEach-Object { [double]$_.Groups[1].Value })
                $narrowed = ([regex]::Matches($out, 'index narrowed to')).Count
                $orSeeks = ([regex]::Matches($out, 'CDX seek \(\(')).Count
                $res[$mode] = @{ vals = $vals; times = $times; narrowed = $narrowed; orSeeks = $orSeeks }
            }
        }
        finally {
            if ($null -eq $savedOr) { Remove-Item Env:DOTTALK_SQLSEL_OR_SEEK -ErrorAction SilentlyContinue } else { $env:DOTTALK_SQLSEL_OR_SEEK = $savedOr }
        }
        $n = $cmds.Count
        $same = ($res['OFF'].vals.Count -ge $n) -and
                (($res['OFF'].vals -join '|') -eq ($res['ON'].vals -join '|')) -and (($res['ON'].vals -join '|') -eq ($res['REPORT'].vals -join '|'))
        $verdicts['1M OR/NOT OFF vs ON'] = if (-not $same) { "FAIL (answers differ or missing: OFF $($res['OFF'].vals -join ', ') / ON $($res['ON'].vals -join ', '); see the runs log)" }
            elseif ($res['REPORT'].narrowed -ne 4 -or $res['REPORT'].orSeeks -ne 2 -or $res['OFF'].orSeeks -ne 0) { "FAIL (same answers, but $($res['REPORT'].narrowed) of 4 FOR commands narrowed and $($res['REPORT'].orSeeks) of 2 SQLSEL OR seeks (OFF run: $($res['OFF'].orSeeks), want 0); see the runs log)" }
            else { 'PASS (same answers; 4 FOR commands narrowed, 2 SQLSEL ORs seeked, the untagged OR declined)' }
        $i = 0
        foreach ($k in $cmds.Keys) {
            $off = if ($i -lt $res['OFF'].times.Count) { '{0:N3} s' -f $res['OFF'].times[$i] } else { '?' }
            $on = if ($i -lt $res['ON'].times.Count) { '{0:N3} s' -f $res['ON'].times[$i] } else { '?' }
            $verdicts["  $($cmds[$k])"] = "OFF $off, ON $on"
            $i++
        }
        # The scratch folder is this script's own: remove it if it holds no
        # links (a reparse point inside it would mean something else is there).
        $links = @(Get-ChildItem -LiteralPath $scratch -Recurse -Force | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint })
        if ($links.Count -eq 0) {
            $size = [Math]::Round(((Get-ChildItem -LiteralPath $scratch -Recurse -File -Force | Measure-Object Length -Sum).Sum) / 1MB, 1)
            Remove-Item -LiteralPath $scratch -Recurse -Force
            $verdicts['Scratch removed'] = "$scratch ($size MB)"
        }
        else { $verdicts['Scratch removed'] = "NO (links inside, left as is: $scratch)" }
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
    Write-Host '==== Index-assisted selection step 4b OR/NOT check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
