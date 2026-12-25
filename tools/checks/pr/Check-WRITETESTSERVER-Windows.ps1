# Windows check for the JDBC driver's write-test server (AIF-196 step 5, DQ-0315).
# Builds sqld_test_host, the SQL server and its smoke test in the existing
# D:\code\ccode build (Release; waits for other builds) and runs both tests.
# sqld_test_host --self-test makes a small table in %TEMP%, writes to a copy of it
# through a scratch server, resets it, and checks the original byte for byte.
# None of your data is opened. start_sqld.ps1 rebuild links the house SQL server
# and, by its own rule, restarts it only when it is running and nobody is connected.
# Fallback: revert the PR. It changes no engine or server code.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-WRITETESTSERVER-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "writesrv_check_$stamp.log"
$runLog = Join-Path $tmp "writesrv_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Select-String -Path 'src\tools\sqld_test_host.cpp' -Pattern 'self-test' -Quiet)) {
        throw 'The write-test server is not merged into development yet (sqld_test_host has no self-test). Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Write-test server present'] = 'PASS'
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })

    Write-Host 'Building the scratch-server helper, then the SQL server and its smoke test (output in the runs log)...'
    Invoke-CheckBuild -BuildArgs @('--build', 'build', '--config', 'Release', '--target', 'sqld_test_host') -RunLog $runLog -Verdicts $verdicts
    $PSNativeCommandUseErrorActionPreference = $false
    # start_sqld.ps1 links the server while a copy of it runs; a bare cmake --build cannot.
    & pwsh -NoProfile -File .\start_sqld.ps1 rebuild -BuildDir (Join-Path (Get-Location) 'build') -WithSmoke *>&1 | Out-File -Append -FilePath $runLog
    if ($LASTEXITCODE -ne 0) { throw "start_sqld.ps1 rebuild failed (exit $LASTEXITCODE); see the runs log" }
    $verdicts['SQL server built'] = 'PASS'

    $env:PATH = (Join-Path (Get-Location) 'build\Release') + ';' + (Join-Path (Get-Location) 'build\vcpkg_installed\x64-windows\bin') + ';' + (Join-Path (Get-Location) 'dottalkpp\bin') + ';' + $env:PATH
    foreach ($t in 'sqld_smoke', 'sqld_test_host') {
        $out = @(ctest --test-dir build -C Release -R "^$t$" --output-on-failure --no-tests=error 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | Out-File -Append -FilePath $runLog
        $verdicts[$t] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($out | Where-Object { $_ -match 'FAIL|sqld_test_host:' } | Select-Object -First 1))" }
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
    Write-Host '==== Write-test server check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
