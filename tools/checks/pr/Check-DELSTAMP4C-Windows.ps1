# Windows check for DQ-0213 step 4c: the deleted-rows stamp (owner card
# "Simple stamp line", 2026-12-21 PT). A full BUILDLMDB and a brand-new LMDB
# container write DELETED_ROWS_KEYED=1 into <table>.cdx.meta (every row keyed,
# deleted rows too, ruling D1); the key format stays 3. Under SET OPTIMIZE ON,
# index narrowing then also works with SET DELETED OFF on a stamped index; an
# unstamped one declines, as before. Every row is still tested in full.
# Builds dottalkpp in the existing D:\code\ccode build (Release), stages the
# fresh exe, runs the index and selection specs, the LMDB key-format test (it
# grades the stamp and narrowing with deleted rows), the ODBC driver tests and
# the ODBC driver regression (both flavors; the driver shares the sidecar
# code), a 1M-row run under SET DELETED OFF on a COPY of
# %TEMP%\c0a-bench\C0C1M.dbf in this script's own scratch folder (one row in
# seven deleted there; OFF vs ON vs unstamped, same answers; compare ON with
# OFF from the same run only), then the curated suite.
# Fallback: SET OPTIMIZE OFF (default), DOTTALK_NARROW_DELETED_OFF=0 keeps the
# step 4a rule, or revert the PR.
# Technique credit: Rushmore (the Fox Software development team and
# Dr. David Fulton, FoxPro 2.0; later Microsoft).
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-DELSTAMP4C-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\delstamp4c_check_$stamp.log"
$suiteLogRel = "tmp\delstamp4c_suite_$stamp.log"
$runLog = Join-Path $data "tmp\delstamp4c_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 8cae2d2c HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The step 4c deleted-rows stamp PR is not merged into development yet (commit 8cae2d2c is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['Step 4c PR present'] = 'PASS'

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
    foreach ($spec in 'OPTIMIZE_REPORT', 'NULLASSERT', 'X64NULLASSERT', 'AGGS_SELECTOR', 'FOR_ROW_TEST', 'FOR_NULL',
                      'FOR_FIELD_CALL', 'SCAN_BOUND_EVAL', 'XCOL_SKIP', 'SORT_ROW_RULES',
                      'SQLSEL_WHERE_SEEK', 'SQLSEL_RANGE_SEEK', 'SQLSEL_DATE_RANGE_SEEK', 'INDEX_AGG', 'INDEX_RIDE_ANY',
                      'INDEX_CONTRACT', 'INDEX_UPKEEP', 'BUILDLMDB_BULK', 'LMDB_MAP_GROWTH', 'INDEX_SHORT_TAGS') {
        $rel = "tmp\delstamp4c_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    Write-Host 'Running the LMDB key-format test (stamp, narrowing with deleted rows)...'
    $PSNativeCommandUseErrorActionPreference = $false
    $kf = ctest --test-dir build -C Release -R '^dottalkpp_lmdb_key_format_test$' -V *>&1 | Out-String
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $kf | Out-File -Append -FilePath $runLog
    $verdicts['LMDB key-format test'] = if ($kf -match 'No tests were found') { 'NOT RUN (not registered in this build; see the runs log)' }
        elseif ($rc -eq 0 -and $kf -match 'LMDB KEY FORMAT: PASS') { 'PASS' }
        else { "FAIL (ctest exit $rc, see the runs log)" }

    Write-Host 'Building and running the ODBC driver tests (a few minutes)...'
    $PSNativeCommandUseErrorActionPreference = $false
    ctest --test-dir build -C Release -R '^odbc_driver_build_and_test$' -V *>&1 | Out-File -Append -FilePath $runLog
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $verdicts['odbc_driver_build_and_test'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (ctest exit $rc, see the runs log)" }

    Write-Host 'Running the ODBC driver regression, both flavors (the longest step; output in the runs log)...'
    $odbcSummary = Join-Path $data "tmp\delstamp4c_odbc_summary_$stamp.txt"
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

    # 1M rows under SET DELETED OFF. The kept table from the C0c check
    # (A = RECNO() - 1, C = MOD(A, 10000) / 100, D a date from 1992) is COPIED
    # into this script's own scratch folder, and one row in seven is deleted in
    # the copy only. Tags A, C and D are built there (SET PATH INDEXES / LMDB)
    # and BUILDLMDB stamps them. SET COLUMNAR OFF keeps a column copy out of
    # it. Four runs: SET OPTIMIZE OFF, ON, ON with SET OPTIMIZE REPORT (all six
    # commands narrow), and REPORT again after the stamp line is taken out of
    # the scratch sidecar (none narrow). Answers must match in all four.
    $own = Join-Path $env:TEMP 'c0a-bench\C0C1M.dbf'
    $scratch = Join-Path $env:TEMP "delstamp4c_$stamp"
    if (-not (Test-Path -LiteralPath $own)) {
        $verdicts['1M SET DELETED OFF'] = "SKIPPED ($own not found; the C0c check builds it)"
    }
    elseif ($own -match '\s' -or $scratch -match '\s') {
        $verdicts['1M SET DELETED OFF'] = "SKIPPED (temp path has a space: $own)"
    }
    else {
        New-Item -ItemType Directory -Path $scratch | Out-Null
        $copy = Join-Path $scratch 'C0C1M.dbf'
        $paths = @('SET TALK OFF', "SET PATH INDEXES $scratch", "SET PATH LMDB $scratch", 'SET COLUMNAR OFF', 'SET INDEXTXN ON')
        .\datarun.ps1 -CommandLines ($paths + @('SET DELETED ON', "USE $own", "COPY TO $copy", 'USE', "USE $copy", 'DELETE FOR MOD(A, 7) = 0',
            'INDEX ON A TAG A', 'INDEX ON C TAG C', 'INDEX ON D TAG D', 'BUILDLMDB YES', 'SET ORDER TO 0', 'USE')) *>&1 | Out-File -Append -FilePath $runLog
        $meta = Join-Path $scratch 'C0C1M.cdx.meta'
        $stamped = (Test-Path -LiteralPath $meta) -and (Select-String -LiteralPath $meta -SimpleMatch 'DELETED_ROWS_KEYED=1' -Quiet)
        # One command per entry. SET TIMER prints one ELAPSED line per command,
        # so entry i's time is ELAPSED line i. A = 7000 is a deleted row.
        $cmds = [ordered]@{
            'COUNT FOR A = 7000'                                                 = 'COUNT A = key (a deleted row)'
            'COUNT FOR A >= 1000 AND A < 1500'                                   = 'COUNT A range (500 rows)'
            'SUM C FOR A >= 1000 AND A < 1500'                                   = 'SUM C, A range'
            'COUNT FOR C = 50'                                                   = 'COUNT C = 50 (100 rows)'
            "COUNT FOR D >= CTOD('1995-03-01') AND D <= CTOD('1995-03-31')"     = 'COUNT D one month'
            'COUNT FOR A = 7000 OR A = 7001'                                     = 'COUNT two-key OR'
        }
        $res = @{}
        foreach ($mode in 'OFF', 'ON', 'REPORT', 'UNSTAMPED') {
            if ($mode -eq 'UNSTAMPED' -and (Test-Path -LiteralPath $meta)) {
                $kept = @(Get-Content -LiteralPath $meta | Where-Object { $_ -ne 'DELETED_ROWS_KEYED=1' })
                Set-Content -LiteralPath $meta -Value $kept
            }
            $lines = @('SET DELETED OFF', "USE $copy", 'SET ORDER TO 0')
            $lines += $(if ($mode -eq 'OFF') { 'SET OPTIMIZE OFF' } else { 'SET OPTIMIZE ON' })
            if ($mode -eq 'REPORT' -or $mode -eq 'UNSTAMPED') { $lines += 'SET OPTIMIZE REPORT ON' } else { $lines += 'SET TIMER ON' }
            $lines += @($cmds.Keys) + @('SET TIMER OFF', 'USE', 'SET DELETED ON')
            $out = .\datarun.ps1 -CommandLines ($paths + $lines) *>&1 | Out-String
            "---- 1M SET DELETED OFF run $mode ----" | Out-File -Append -FilePath $runLog
            $out | Out-File -Append -FilePath $runLog
            $vals = @([regex]::Matches($out, '(?m)^\s*(-?[0-9]+(\.[0-9]+)?)\s*$') | ForEach-Object { $_.Groups[1].Value })
            $times = @([regex]::Matches($out, 'ELAPSED\s*:\s*([0-9.]+)\s*s') | ForEach-Object { [double]$_.Groups[1].Value })
            $narrowed = ([regex]::Matches($out, 'index narrowed to')).Count
            $nostamp = ([regex]::Matches($out, 'no deleted-rows stamp')).Count
            $res[$mode] = @{ vals = $vals; times = $times; narrowed = $narrowed; nostamp = $nostamp }
        }
        $n = $cmds.Count
        $ref = $res['OFF'].vals -join '|'
        $same = ($res['OFF'].vals.Count -eq $n) -and (@('ON', 'REPORT', 'UNSTAMPED' | Where-Object { ($res[$_].vals -join '|') -ne $ref }).Count -eq 0)
        $verdicts['1M SET DELETED OFF'] = if (-not $stamped) { "FAIL (BUILDLMDB did not write DELETED_ROWS_KEYED=1 into $meta; see the runs log)" }
            elseif (-not $same) { "FAIL (answers differ or missing: OFF $ref / ON $($res['ON'].vals -join '|') / unstamped $($res['UNSTAMPED'].vals -join '|'); see the runs log)" }
            elseif ($res['REPORT'].narrowed -ne $n -or $res['UNSTAMPED'].narrowed -ne 0 -or $res['UNSTAMPED'].nostamp -ne $n) { "FAIL (same answers, but $($res['REPORT'].narrowed) of $n narrowed when stamped and $($res['UNSTAMPED'].narrowed) when unstamped (want $n and 0); see the runs log)" }
            else { "PASS (same answers; all $n narrowed with the stamp, none without it)" }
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
    Write-Host '==== Index-assisted selection step 4c deleted-rows stamp check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
