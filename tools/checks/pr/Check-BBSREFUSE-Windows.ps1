# Windows check: the BBS refuses to start on a lost store, and only an explicit command
# creates a new one. Builds the five BBS and identity test programs by name in the existing
# D:\code\ccode build (Release; waits for other builds) and runs them. Each makes its own
# data folder in %TEMP% and removes it. The live BBS server, its exe and its data are not
# touched, rebuilt or restarted. To put the change live, from an elevated PowerShell:
#   cd D:\code\ccode; .\start_dtbbsd.ps1 rebuild
# Fallback: revert the PR. No file format changes.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-BBSREFUSE-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "bbsrefuse_check_$stamp.log"
$runLog = Join-Path $tmp "bbsrefuse_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Select-String -Path 'src\tools\bbsd_main.cpp' -Pattern '--init-store' -SimpleMatch -Quiet)) {
        throw 'The BBS change is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $tests = 'bbs_exchange_guard_smoke', 'identity_catalog_gate_smoke', 'conch_lease_smoke', 'bbs_login_limit_smoke', 'dottalkpp_bbs_read_view_test'
    $buildArgs = @('--build', 'build', '--config', 'Release', '--target') + $tests
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts

    $PSNativeCommandUseErrorActionPreference = $false
    foreach ($t in $tests) {
        $exe = @("build\Release\$t.exe", "build\src\tests\Release\$t.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
        if (-not $exe) { $verdicts[$t] = 'FAIL (the exe is missing)'; continue }
        "==== $t" | Out-File -Append -FilePath $runLog
        $out = @(& (Resolve-Path $exe).Path 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | Out-File -Append -FilePath $runLog
        $bad = @($out | Where-Object { $_ -match '\bFAIL\b' })
        $verdicts[$t] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($bad | Select-Object -First 1))" }
    }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    Write-Host ''
    Write-Host '==== BBS refuses a lost store: check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host 'A code change is live only after the BBS server is rebuilt (elevated): .\start_dtbbsd.ps1 rebuild'
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
