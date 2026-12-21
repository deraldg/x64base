# Windows check for row-lock escalation (PR 628, DQ-0225, AIF-177; owner
# 2026-12-21 PT card "Escalate past a measured N"). SQLSEL: once a
# transaction's row locks on one table would pass N
# (DOTTALK_ROW_LOCK_ESCALATE, default 1000; 0 = never), it takes the
# table-level write intent (WM-6) instead and drops its row-lock files; if
# another writer is on the table it keeps its row locks. Also: a commit's lock
# scan no longer re-reads this owner's own staged-row files.
# Builds the engine and the lock tests in the existing D:\code\ccode build
# (Release; waits for any other build), then runs: the lock protocol and
# table-state tests, sqld_smoke, the two-apps test in both modes (row mode
# adds S10a/S10b: escalation, and a blocked escalation), a read-only hash over
# those, the SWEEP (1 to 10,000 rows, row locks vs escalated, best of 3: the
# numbers for N), the curated suite and the ODBC regression with no switch set.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-LOCKESC-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\lockesc_check_$stamp.log"
$runLog = Join-Path $data "tmp\lockesc_runs_$stamp.log"
$suiteLogRel = "tmp\lockesc_suite_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

# metadata\bbs\proofs is left out: the BBS daemon and other checks add proof files there at any time.
# SYSCON* (the conch lease tables) are left out: every script that takes the conch writes them.
$readDirs = 'systems', 'dbf', 'indexes', 'lmdb', 'metadata', 'datadict', 'help'
function Get-TreeHash {
    foreach ($d in $readDirs) {
        $p = Join-Path $data $d
        if (-not (Test-Path $p)) { "$d <absent>"; continue }
        Get-ChildItem -LiteralPath $p -Recurse -File | Where-Object { $_.FullName -notlike '*\datadict\harvest\*' -and $_.FullName -notlike '*\metadata\bbs\proofs\*' -and $_.Name -notlike 'SYSCON*' -and $_.Name -ne 'lock.mdb' } | Sort-Object FullName | ForEach-Object {
            if ($_.Name -eq 'data.mdb') { '{0} {1}' -f $_.FullName.Substring($data.Length), $_.Length }
            else { '{0} {1} {2}' -f $_.FullName.Substring($data.Length), $_.Length, $_.LastWriteTimeUtc.Ticks }
        }
    }
}
function Invoke-Test($label, $exe, $exeArgs, $pattern) {
    $PSNativeCommandUseErrorActionPreference = $false
    $out = & $exe.FullName @exeArgs 2>&1
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $out | Out-File -Append -FilePath $runLog
    $line = $out | Select-String -Pattern $pattern | Select-Object -Last 1
    $fails = @($out | Select-String -Pattern '^FAIL')
    if ($rc -eq 0 -and $line -and $line.Line -match 'PASS') { return $line.Line.Trim().Substring(0, [Math]::Min(110, $line.Line.Trim().Length)) }
    return "FAIL (exit $rc; first: $(if ($fails) { $fails[0].Line } else { 'none printed' }))"
}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 1e40e871c HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) { throw 'PR 628 is not merged into development yet (commit 1e40e871c is missing). Merge PR 628 on GitHub, then run this script again.' }
    $verdicts['PR 628 present'] = 'PASS'

    Write-Host 'Building dottalkpp + the lock and journal tests + x64base_sqld + sqld_smoke + uidef_two_client_test (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_lock_protocol_test', 'dottalkpp_table_state_store_test', 'x64base_sqld', 'sqld_smoke', 'uidef_two_client_test', '--config', 'Release')
    $PSNativeCommandUseErrorActionPreference = $false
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
    $built = Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'
    $rt = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe'
    if (-not (Test-Path $rt) -or (Get-Item $rt).LastWriteTime -lt (Get-Item $built).LastWriteTime) {
        try { Copy-Item -LiteralPath $built -Destination $rt -Force }
        catch {
            Rename-Item -LiteralPath $rt -NewName "dottalkpp.exe.held_$stamp"
            Copy-Item -LiteralPath $built -Destination $rt -Force
        }
    }
    $verdicts['Build + runtime exe staged'] = 'PASS'
    $find = { param($n) Get-ChildItem -LiteralPath (Join-Path (Get-Location) 'build') -Recurse -Filter $n | Sort-Object LastWriteTime -Descending | Select-Object -First 1 }
    $lockT = & $find 'dottalkpp_lock_protocol_test.exe'
    $storeT = & $find 'dottalkpp_table_state_store_test.exe'
    $sqld = & $find 'x64base_sqld.exe'
    $smoke = & $find 'sqld_smoke.exe'
    $two = & $find 'uidef_two_client_test.exe'
    foreach ($x in @($lockT, $storeT, $sqld, $smoke, $two)) { if (-not $x) { throw 'a test .exe was not found under build\ (see the runs log)' } }

    Write-Host 'Recording the data folders (before)...'
    $before = Get-TreeHash

    Write-Host 'Lock protocol (G1-G10, scratch in %TEMP%)...'
    $verdicts['Lock protocol'] = Invoke-Test 'lock' $lockT @() 'lock_protocol: (PASS|FAIL)'
    $verdicts['  G10 record-level writers'] = if (Select-String -Path $runLog -Pattern 'record_level_writers: PASS' -Quiet) { 'PASS' } else { 'FAIL (see the runs log)' }
    Write-Host 'Table state store (24 markers incl. journal slots RLJ_J1..J7, scratch in %TEMP%)...'
    $verdicts['Table state store'] = Invoke-Test 'store' $storeT @() 'TABLE STATE STORE: (PASS|FAIL)'
    Write-Host 'sqld_smoke...'
    $verdicts['sqld_smoke'] = Invoke-Test 'smoke' $smoke @($sqld.FullName) 'SQLD-SMOKE: (PASS|FAIL)'
    Remove-Item Env:DOTTALK_ROW_WRITE_LOCKS -ErrorAction SilentlyContinue
    Write-Host 'Two apps over one server, table-level mode (the test sets DOTTALK_ROW_WRITE_LOCKS=0, Cascade copy in %TEMP%)...'
    $verdicts['Two apps, table locks'] = Invoke-Test 'two' $two @($sqld.FullName, $rt) '^(PASS|FAIL) two clients over one server'
    Write-Host 'Two apps over one server, record-level mode (--row-locks)...'
    $verdicts['Two apps, row locks'] = Invoke-Test 'two-rl' $two @($sqld.FullName, $rt, '--row-locks') '^(PASS|FAIL) two clients over one server'
    $verdicts['  S8 two inserts both kept'] = if (Select-String -Path $runLog -Pattern 'STEP S8 new keys: X \d+, Y \d+' -Quiet) { 'PASS' } else { 'FAIL (see the runs log)' }
    foreach ($sc in 'S10a', 'S10b') {
        $bad = @(Select-String -Path $runLog -Pattern "^FAIL $sc ")
        $seen = Select-String -Path $runLog -Pattern "^STEP $sc " -Quiet
        $verdicts["  $sc escalation"] = if (-not $seen) { 'FAIL (scenario did not run)' } elseif ($bad.Count) { "FAIL ($($bad[0].Line))" } else { 'PASS' }
    }
    Remove-Item Env:DOTTALK_ROW_WRITE_LOCKS -ErrorAction SilentlyContinue

    $after = Get-TreeHash
    $diff = Compare-Object -ReferenceObject $before -DifferenceObject $after
    $verdicts['Read-only (tests above)'] = if (-not $diff) { "PASS ($($before.Count) files unchanged)" }
        else { "FAIL ($(@($diff).Count) differing line(s); first: $(@($diff)[0].InputObject))" }


    # THE SWEEP (the numbers for N). One fresh 10,000-row table per run in
    # %TEMP%, an UPDATE of the first n rows; row locks only
    # (DOTTALK_ROW_LOCK_ESCALATE=0) vs escalated at once (=1); best of 3,
    # minus the same script with no UPDATE. Run with the staged exe directly,
    # so the time is the statement's and not datarun's staging.
    Write-Host 'Sweep: UPDATE of 1 to 10,000 rows, row locks vs escalated (best of 3)...'
    $swDir = Join-Path $env:TEMP "lockesc_sweep_$stamp"
    $swScript = Join-Path $env:TEMP "lockesc_sweep_$stamp.dts"
    function Measure-Fill([int]$n, [string]$esc) {
        $best = [double]::MaxValue
        for ($i = 0; $i -lt 3; $i++) {
            if (Test-Path -LiteralPath $swDir) { Remove-Item -LiteralPath $swDir -Recurse -Force }
            New-Item -ItemType Directory -Path $swDir | Out-Null
            $lines = @('SET TALK OFF', "SET PATH DBF $swDir", 'CREATE X64 T (ID N(9,0), A N(9,0))', 'APPEND MANY 10000', 'USE', 'USE T')
            if ($n -gt 0) { $lines += "SQLSEL UPDATE T SET A = RECNO() WHERE RECNO() <= $n" }
            $lines += 'QUIT'
            Set-Content -LiteralPath $swScript -Value $lines -Encoding ascii
            $env:DOTTALK_ROW_LOCK_ESCALATE = $esc
            $sw = [System.Diagnostics.Stopwatch]::StartNew()
            $PSNativeCommandUseErrorActionPreference = $false
            Push-Location $data
            & $rt --script $swScript *>&1 | Out-File -Append -FilePath $runLog
            Pop-Location
            $PSNativeCommandUseErrorActionPreference = $true
            $sw.Stop()
            $best = [Math]::Min($best, $sw.Elapsed.TotalMilliseconds)
        }
        Remove-Item Env:DOTTALK_ROW_LOCK_ESCALATE -ErrorAction SilentlyContinue
        return $best
    }
    try {
        $verdicts['Sweep'] = 'RUNNING'
        $base = Measure-Fill 0 '0'
        foreach ($n in 1, 10, 30, 100, 300, 1000, 3000, 10000) {
            $rl = [Math]::Max(0, (Measure-Fill $n '0') - $base)
            $es = [Math]::Max(0, (Measure-Fill $n '1') - $base)
            $per = if ($n -gt 0) { ($rl - $es) / $n } else { 0 }
            $verdicts[("  sweep {0,5} rows" -f $n)] = ('row locks {0,7:N0} ms, escalated {1,6:N0} ms, {2:N2} ms a row' -f $rl, $es, $per)
        }
        $verdicts['Sweep'] = "DONE (base $([Math]::Round($base)) ms; numbers below)"
    }
    finally {
        if (Test-Path -LiteralPath $swDir) { Remove-Item -LiteralPath $swDir -Recurse -Force }
        if (Test-Path -LiteralPath $swScript) { Remove-Item -LiteralPath $swScript -Force }
    }

    # The curated suite writes its own sandbox tables, memos and index metadata by design,
    # so the read-only hash is taken before it.
    Write-Host 'Running the curated suite...'
    .\datarun.ps1 -CommandLines "REGRESSION CURATED SUITE QUIET LOG $suiteLogRel" *>&1 | Out-File -Append -FilePath $runLog
    $suiteLog = Join-Path $data $suiteLogRel
    if (-not (Test-Path $suiteLog)) { throw 'the curated suite wrote no log; see the runs log' }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }

    Write-Host 'Running the ODBC driver regression, both flavors, no switch set (the longest step; output in the runs log)...'
    $odbcSummary = Join-Path $data "tmp\lockesc_odbc_summary_$stamp.txt"
    Remove-Item Env:DOTTALK_ROW_WRITE_LOCKS -ErrorAction SilentlyContinue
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
        foreach ($pr in 'lock.two-conn-one-process', 'lock.first-writer-untouched', 'lock.row.second-writer-lands', 'lock.row.same-row-refused', 'lock.row.first-writer-keeps-row') {
            $hit = Select-String -Path $runLog -Pattern ("^\s*(PASS|FAIL)\s+" + [regex]::Escape($pr) + "\b") | Select-Object -Last 1
            $verdicts["  $pr"] = if ($hit) { $hit.Matches[0].Groups[1].Value } else { 'not seen in the runs log' }
        }
    }
    $slots = @(Get-ChildItem -LiteralPath $data -Recurse -File -Filter '*.tbj*' -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '\.tbj\d+(\.lock)?$' })
    $verdicts['No journal slots left in data'] = if ($slots.Count -eq 0) { 'PASS' } else { "FAIL ($($slots.Count): $($slots[0].FullName))" }
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    Write-Host ''
    Write-Host '==== Row-lock escalation check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-36} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Runs log: $runLog"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Stop-Transcript | Out-Null
}
