# Windows check for DQ-0213 step 4a, LOCATE: under SET OPTIMIZE ON, in
# physical order, LOCATE FOR tests only the rows a self-maintaining tag
# proposes (same rules as COUNT FOR), in record order, so it stops on the same
# row. CONTINUE keeps its walk. Builds dottalkpp in the existing D:\code\ccode
# build (Release), stages the fresh exe, runs OPTIMIZE_REPORT (OPR-6 and
# OPR-8 grade LOCATE) and the selection and LOCATE specs, then a 1M-row
# LOCATE ON vs OFF run on %TEMP%\c0a-bench\C0C1M.dbf (same RECNO() answers;
# compare ON with OFF from the same run only), then the curated suite.
# Fallback: SET OPTIMIZE OFF (the default), or revert the PR.
# Technique credit: Rushmore (the Fox Software development team and
# Dr. David Fulton, FoxPro 2.0; later Microsoft).
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-LOCNARROW-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\locnarrow_check_$stamp.log"
$suiteLogRel = "tmp\locnarrow_suite_$stamp.log"
$runLog = Join-Path $data "tmp\locnarrow_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor eaccf9e3 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The LOCATE narrowing PR is not merged into development yet (commit eaccf9e3 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['LOCATE PR present'] = 'PASS'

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
    foreach ($spec in 'OPTIMIZE_REPORT', 'NULLASSERT', 'X64NULLASSERT', 'AGGS_SELECTOR', 'FOR_ROW_TEST', 'FOR_NULL', 'FOR_FIELD_CALL', 'FOR_BANG_NOT',
                      'SCAN_BLOCK_READ', 'SCAN_BOUND_EVAL', 'XCOL_SKIP', 'COUNT_EVAL_REFUSE', 'SORT_ROW_RULES',
                      'SQLSEL_WHERE_SEEK', 'SQLSEL_RANGE_SEEK', 'SQLSEL_DATE_RANGE_SEEK', 'INDEX_AGG', 'INDEX_RIDE_ANY') {
        $rel = "tmp\locnarrow_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # 1M rows, LOCATE with SET OPTIMIZE OFF vs ON, on the kept table from the C0c check
    # (A = RECNO() - 1, C = MOD(A, 10000) / 100, D a date from 1992). Tags A,
    # C and D are built in this script's own scratch folder (SET PATH INDEXES /
    # LMDB), so nothing is written beside the table. SET COLUMNAR OFF keeps a
    # column copy out of it. LOCATE must stop on the same row ON and OFF; a
    # third run with SET OPTIMIZE REPORT ON counts the narrowed LOCATEs.
    $own = Join-Path $env:TEMP 'c0a-bench\C0C1M.dbf'
    $scratch = Join-Path $env:TEMP "locnarrow_$stamp"
    if (-not (Test-Path -LiteralPath $own)) {
        $verdicts['1M LOCATE ON vs OFF'] = "SKIPPED ($own not found; the C0c check builds it)"
    }
    elseif ($own -match '\s' -or $scratch -match '\s') {
        $verdicts['1M LOCATE ON vs OFF'] = "SKIPPED (temp path has a space: $own)"
    }
    else {
        New-Item -ItemType Directory -Path $scratch | Out-Null
        $paths = @('SET TALK OFF', "SET PATH INDEXES $scratch", "SET PATH LMDB $scratch", 'SET COLUMNAR OFF', 'SET DELETED ON', 'SET INDEXTXN ON')
        .\datarun.ps1 -CommandLines ($paths + @("USE $own", 'INDEX ON A TAG A', 'INDEX ON C TAG C', 'INDEX ON D TAG D', 'SET ORDER TO 0', 'USE')) *>&1 | Out-File -Append -FilePath $runLog
        # Each LOCATE is followed by ? RECNO(); SET TIMER prints one ELAPSED
        # line per command, so the LOCATE times are lines 0, 2 and 4.
        $locs = [ordered]@{
            'LOCATE FOR A = 999990'                                               = 'LOCATE A = key near the end'
            "LOCATE FOR D >= CTOD('1998-12-01') AND D <= CTOD('1998-12-31')"     = 'LOCATE D one month (last month)'
            'LOCATE FOR A > 500000'                                               = 'LOCATE A > 500000 (declined)'
        }
        $res = @{}
        foreach ($mode in 'OFF', 'ON', 'REPORT') {
            $lines = @("USE $own", 'SET ORDER TO 0')
            $lines += $(if ($mode -eq 'OFF') { 'SET OPTIMIZE OFF' } else { 'SET OPTIMIZE ON' })
            if ($mode -eq 'REPORT') { $lines += 'SET OPTIMIZE REPORT ON' } else { $lines += 'SET TIMER ON' }
            foreach ($k in $locs.Keys) { $lines += @('GO TOP', $k, '? RECNO()') }
            $lines += @('SET TIMER OFF', 'USE')
            $out = .\datarun.ps1 -CommandLines ($paths + $lines) *>&1 | Out-String
            "---- 1M LOCATE run SET OPTIMIZE $mode ----" | Out-File -Append -FilePath $runLog
            $out | Out-File -Append -FilePath $runLog
            $vals = @([regex]::Matches($out, '(?m)^\s*(-?[0-9]+(\.[0-9]+)?)\s*$') | ForEach-Object { $_.Groups[1].Value })
            $times = @([regex]::Matches($out, 'ELAPSED\s*:\s*([0-9.]+)\s*s') | ForEach-Object { [double]$_.Groups[1].Value })
            $narrowed = ([regex]::Matches($out, 'LOCATE FOR -- index narrowed to')).Count
            $res[$mode] = @{ vals = $vals; times = $times; narrowed = $narrowed }
        }
        $n = $locs.Count
        $same = ($res['OFF'].vals.Count -eq $n) -and ($res['ON'].vals.Count -eq $n) -and ($res['REPORT'].vals.Count -eq $n) -and
                (($res['OFF'].vals -join '|') -eq ($res['ON'].vals -join '|')) -and (($res['ON'].vals -join '|') -eq ($res['REPORT'].vals -join '|'))
        $expectNarrowed = $n - 1
        $verdicts['1M LOCATE ON vs OFF'] = if (-not $same) { "FAIL (RECNO() differs or missing: OFF $($res['OFF'].vals -join ', ') / ON $($res['ON'].vals -join ', '); see the runs log)" }
            elseif ($res['REPORT'].narrowed -ne $expectNarrowed) { "FAIL (same rows, but $($res['REPORT'].narrowed) of $expectNarrowed LOCATEs were narrowed; see the runs log)" }
            else { "PASS (same rows; $expectNarrowed of $n narrowed, the last declined as too many)" }
        $i = 0
        foreach ($k in $locs.Keys) {
            # GO TOP, LOCATE, ? RECNO() each print ELAPSED: the LOCATE is 3i+1.
            $t = 3 * $i + 1
            $off = if ($t -lt $res['OFF'].times.Count) { '{0:N3} s' -f $res['OFF'].times[$t] } else { '?' }
            $on = if ($t -lt $res['ON'].times.Count) { '{0:N3} s' -f $res['ON'].times[$t] } else { '?' }
            $v = if ($i -lt $res['ON'].vals.Count) { $res['ON'].vals[$i] } else { '?' }
            $verdicts["  $($locs[$k])"] = "RECNO() $v; OFF $off, ON $on"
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
    Write-Host '==== Index-assisted selection LOCATE narrowing check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
