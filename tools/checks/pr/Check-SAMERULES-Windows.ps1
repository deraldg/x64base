# Windows check for the student app's rules with and without -Server: the same
# questions to the app's own copy and to a scratch server on a second copy, the
# answers compared word for word (uidef_same_rules_test). Owner "all must sync",
# "processes and code", 2026-12-25 PT. Builds the server, the three apps and their
# tests in the existing D:\code\ccode build (Release; waits for other builds) and
# runs the tests. The test makes its tables and its server in %TEMP% and removes
# them. It does not start or stop the house SQL server (a running one keeps its old
# exe, moved aside by CheckWait.ps1 for the link), starts no app and does not
# touch the app's own copy. An open app is left alone: it is then not rebuilt, and
# the summary says so. The form tests open small windows for a few seconds.
# Fallback: revert the PR. It changes no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SAMERULES-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "samerules_check_$stamp.log"
$runLog = Join-Path $tmp "samerules_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'gui\uidef\uidef_rules.hpp')) {
        throw 'The shared app rules are not merged into development yet (no gui\uidef\uidef_rules.hpp). Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Shared rules present'] = 'PASS'

    Write-Host 'Building the apps and their tests (output in the runs log)...'
    $tests = @('uidef_same_rules_test', 'uidef_data_local_test', 'uidef_two_client_test', 'uidef_record_test', 'uidef_form_test', 'sqld_smoke')
    $targets = @('dottalkpp', 'x64base_sqld', 'house_app_check') + $tests   # the launchers need the checker, also when an app is open
    $built = @()
    foreach ($app in 'cascade_app', 'house_app', 'foxpro_app') {
        if (Get-Process $app -ErrorAction SilentlyContinue) {
            $verdicts["$app rebuilt"] = "NOT DONE (it is open; close it and run .\build.ps1 -Target $app, or this script again)"
        }
        else { $targets += $app; $built += $app }
    }
    $buildArgs = @('--build', 'build', '--config', 'Release', '--target') + $targets
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
    foreach ($app in $built) { $verdicts["$app rebuilt"] = 'PASS' }

    # A test's exit code is its verdict; 77 means it had no display to draw on.
    $PSNativeCommandUseErrorActionPreference = $false
    Enter-CheckData -Verdicts $verdicts
    $sqld = Join-Path (Get-Location) 'build\Release\x64base_sqld.exe'
    $cli = Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'
    $needs = @{ uidef_same_rules_test = @($sqld, $cli); uidef_two_client_test = @($sqld, $cli); sqld_smoke = @($sqld) }
    foreach ($t in $tests) {
        $exe = Join-Path (Get-Location) "build\Release\$t.exe"
        if (-not (Test-Path $exe)) { $verdicts[$t] = "FAIL ($exe is missing)"; continue }
        "==== $t" | Out-File -Append -FilePath $runLog
        $with = @($needs[$t] | Where-Object { $_ })
        $out = @(& $exe @with 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | Out-File -Append -FilePath $runLog
        $bad = @($out | Where-Object { $_ -like 'FAIL *' })
        $verdicts[$t] = if ($rc -eq 0) { 'PASS' } elseif ($rc -eq 77) { 'SKIPPED (no display)' } else { "FAIL (exit $rc; $($bad | Select-Object -First 1))" }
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
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Same rules check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host 'To use it: .\start_sqld.ps1 restart, then .\house_app.run.ps1 students -Server 127.0.0.1:8766/students'
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
