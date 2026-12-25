# Windows check for the JDBC write tests inside the CLI / ODBC / JDBC comparison
# (AIF-196 step 5, DQ-0315).
# Builds the SQL server, its smoke test and the scratch-server helper in the
# existing D:\code\ccode build (Release; waits for other builds), runs the smoke
# test, then asks the CLI, the ODBC driver and the JDBC driver the same questions
# and compares the answers, and runs the JDBC driver's write tests. This is what REGRESSION RUN JDBC_COMPARE runs, called
# directly, so it needs no host.shell grant.
# Every table it reads or writes is a scratch copy; nothing is installed. start_sqld.ps1 rebuild
# links the house SQL server and, by its own rule, restarts it only when it is
# running and nobody is connected.
# Needs a JDK 11 or newer (JAVA_HOME or PATH) and Maven (mvn on PATH).
# Fallback: revert the PR. It changes no engine behavior and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-JDBCWRITES-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "jdbcwr_check_$stamp.log"
$runLog = Join-Path $tmp "jdbcwr_runs_$stamp.log"
$summary = Join-Path $tmp "jdbcwr_summary_$stamp.txt"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Select-String -Path 'tools\jdbc\compare\Invoke-JdbcComparison.ps1' -Pattern 'WriteTest' -Quiet)) {
        throw 'The write tests are not merged into the JDBC comparison yet. Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Write tests present'] = 'PASS'
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })

    Write-Host 'Building the scratch-server helper, then the SQL server and its smoke test (output in the runs log)...'
    Invoke-CheckBuild -BuildArgs @('--build', 'build', '--config', 'Release', '--target', 'sqld_test_host') -RunLog $runLog -Verdicts $verdicts
    $PSNativeCommandUseErrorActionPreference = $false
    # start_sqld.ps1 links the server while a copy of it runs; a bare cmake --build cannot.
    & pwsh -NoProfile -File .\start_sqld.ps1 rebuild -BuildDir (Join-Path (Get-Location) 'build') -WithSmoke *>&1 | Out-File -Append -FilePath $runLog
    if ($LASTEXITCODE -ne 0) { throw "start_sqld.ps1 rebuild failed (exit $LASTEXITCODE); see the runs log" }
    $verdicts['SQL server built'] = 'PASS'

    $env:PATH = (Join-Path (Get-Location) 'build\Release') + ';' + (Join-Path (Get-Location) 'build\vcpkg_installed\x64-windows\bin') + ';' + (Join-Path (Get-Location) 'dottalkpp\bin') + ';' + $env:PATH
    $out = @(ctest --test-dir build -C Release -R '^sqld_smoke$' --output-on-failure --no-tests=error 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    $out | Out-File -Append -FilePath $runLog
    $verdicts['sqld_smoke'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($out | Where-Object { $_ -match 'FAIL' } | Select-Object -First 1))" }

    Write-Host 'Asking the CLI, ODBC and JDBC the same questions...'
    $out = @(& pwsh -NoProfile -File .\tools\jdbc\compare\Invoke-JdbcComparison.ps1 -Summary $summary 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    $out | Out-File -Append -FilePath $runLog
    if (Test-Path $summary) { Get-Content $summary | Write-Host }
    $said = $out | Where-Object { $_ -match 'NOT RUN|DIFFERENT' } | Select-Object -First 1
    $verdicts['Readers agree, writes pass'] = if ($rc -eq 0 -and (Test-Path $summary)) { 'PASS' } else { "FAIL (exit $rc; $said)" }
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
    Write-Host '==== JDBC write tests check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Differences and counts: $summary"
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
