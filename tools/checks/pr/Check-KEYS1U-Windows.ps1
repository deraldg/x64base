# Windows check for multi-field keys K1 part 2 (DQ-0149): UNIQUE keys over 1..15 fields
# in SYSKEY/SYSKEYFLD (KEYS guard G13), on top of part 1: a PRIMARY key of 2..15 fields
# declared in the x64 header and reported (DESCRIBE, DESCRIBE DATABASE, ODBC
# SQLPrimaryKeys), not enforced. Builds dottalkpp and the x64 header test in the
# existing D:\code\ccode build (Release), runs the header test (section E: the
# composite key bytes and five reader refusals), the specs KEYS (2 of 11 arms green),
# DDL_PRIMARY_KEY and PKPOLICY, then the curated suite (answers must not change).
# Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-KEYS1U-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\keys1u_check_$stamp.log"
$suiteLogRel = "tmp\keys1u_suite_$stamp.log"
$runLog = Join-Path $data "tmp\keys1u_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    # The PR's own files must be on development before the check means anything.
    $src = Join-Path (Get-Location) 'src\cli\key_catalog.cpp'
    if (-not (Test-Path -LiteralPath $src)) {
        throw 'The UNIQUE keys PR (DQ-0149 K1 part 2) is not merged into development yet (src\cli\key_catalog.cpp is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['Keys K1 part 2 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'dottalkpp_x64_null_format_test', '--config', 'Release')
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

    # The x64 header test, section E: the composite key bytes and the reader's refusals.
    $t = Get-ChildItem -LiteralPath (Join-Path (Get-Location) 'build') -Recurse -Filter 'dottalkpp_x64_null_format_test.exe' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $t) { throw 'dottalkpp_x64_null_format_test.exe was not found under build\ (see the runs log)' }
    $PSNativeCommandUseErrorActionPreference = $false
    $out = & $t.FullName *>&1; $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $out | Out-File -Append -FilePath $runLog
    $eChecks = @($out | Where-Object { "$_" -match '^ok   E ' }).Count
    $verdicts['x64 header test (composite key)'] = if ($rc -eq 0 -and $eChecks -ge 19) { "PASS ($eChecks section E checks)" } else { "FAIL (exit $rc, $eChecks section E checks; see the runs log)" }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($s in 'KEYS', 'DDL_PRIMARY_KEY', 'PKPOLICY') {
        $rel = "tmp\keys1u_$($s.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $s QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $s"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${s}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${s}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # The KEYS fixture folder must be left empty (the spec erases its tables).
    $left = @(Get-ChildItem -LiteralPath (Join-Path $data 'systems\keys_fixture\dbf') -File | Where-Object { $_.Name -ne '.gitkeep' })
    $verdicts['KEYS fixture tables cleaned up'] = if ($left.Count -eq 0) { 'PASS' } else { "WARN ($($left.Count) files left: $(($left | Select-Object -First 5 -ExpandProperty Name) -join ', '))" }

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
    Write-Host '==== Multi-field keys K1 part 2 (DQ-0149) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
