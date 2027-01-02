# Windows check for the audit log (steps 1 and 2, docs/maintenance/X64_AUDIT_LOG_V1.md).
# Builds dottalkpp, the SQL server and the BBS in the existing D:\code\ccode build (Release),
# then runs audit_log_arms.py (its self-test and its 50 arms: 19 green, the others
# missing until their steps are built) and prints what a log would cost here.
# All of it works in %TEMP%. None of your data is opened for writing, and the house
# member list is not used. The two servers on this machine keep running; only an
# elevated .\build.ps1 puts the new ones live. Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-AUDITLOG-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "auditlog_check_$stamp.log"
$runLog = Join-Path $tmp "auditlog_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\checks\audit_log_arms.py')) {
        throw 'The audit log tests are not merged into development yet (audit_log_arms.py is missing). Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Audit log tests present'] = 'PASS'
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })

    Write-Host 'Building dottalkpp, the SQL server and the BBS (output in the runs log)...'
    Invoke-CheckBuild -BuildArgs @('--build', 'build', '--config', 'Release', '--target', 'dottalkpp') -RunLog $runLog -Verdicts $verdicts
    $PSNativeCommandUseErrorActionPreference = $false
    # start_sqld.ps1 links the server while a copy of it runs; a bare cmake --build cannot.
    & pwsh -NoProfile -File .\start_sqld.ps1 rebuild -NoRestart -BuildDir (Join-Path (Get-Location) 'build') *>&1 | Out-File -Append -FilePath $runLog
    if ($LASTEXITCODE -ne 0) { throw "start_sqld.ps1 rebuild failed (exit $LASTEXITCODE); see the runs log" }
    $verdicts['SQL server built'] = 'PASS'
    & pwsh -NoProfile -File .\start_dtbbsd.ps1 rebuild -NoRestart -BuildDir (Join-Path (Get-Location) 'build') *>&1 | Out-File -Append -FilePath $runLog
    if ($LASTEXITCODE -ne 0) { throw "start_dtbbsd.ps1 rebuild failed (exit $LASTEXITCODE); see the runs log" }
    $verdicts['BBS built'] = 'PASS'

    $env:PATH = (Join-Path (Get-Location) 'build\Release') + ';' + (Join-Path (Get-Location) 'build\vcpkg_installed\x64-windows\bin') + ';' + (Join-Path (Get-Location) 'dottalkpp\bin') + ';' + $env:PATH
    $exe = Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'
    $sqld = Join-Path (Get-Location) 'build\Release\x64base_sqld.exe'
    $bbsd = Join-Path (Get-Location) 'build\Release\dottalk_bbsd.exe'
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'

    $runs = [ordered]@{
        'The tests can turn green and red' = @('tools\checks\audit_log_arms.py', '--self-test')
        'The 50 arms are as recorded'      = @('tools\checks\audit_log_arms.py', '--exe', $exe, '--sqld', $sqld, '--bbsd', $bbsd)
        'What a log would cost'            = @('tools\bench\audit_log_cost.py', '--exe', $exe)
    }
    foreach ($k in $runs.Keys) {
        $call = $runs[$k]
        $out = @(& $py12 @call 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | Out-File -Append -FilePath $runLog
        $last = $out | Where-Object { $_ } | Select-Object -Last 1
        $verdicts[$k] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $last)" }
        if ($k -like 'What*') { $out | ForEach-Object { Write-Host $_ } }
    }
    $PSNativeCommandUseErrorActionPreference = $true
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
    Write-Host '==== Audit log tests check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
