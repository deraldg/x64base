# Windows check for the timing log (SYSTIMING) and the SQL server recipe (AIF-207).
# Builds the scratch-server helper and the SQL server in the existing D:\code\ccode
# build (Release; waits for other builds), builds the log's table from its CSV and
# reads it back, and cooks RCP.SQLD.CASCADE.JS once into the benchmark ledger. The
# recipe starts a scratch server of its own: the house SQL server is not touched and
# Cascade's tables are only read.
# The times it prints are not for the timing log: a hidden scheduled job runs about
# half as fast here. Needs Node.js 20.9 or later on PATH.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-TIMINGLOG-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "timinglog_check_$stamp.log"
$runLog = Join-Path $tmp "timinglog_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\registries\timing_log.py')) {
        throw 'The timing log is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Timing log present'] = 'PASS'
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })

    Write-Host 'Building the scratch-server helper (output in the runs log)...'
    Invoke-CheckBuild -BuildArgs @('--build', 'build', '--config', 'Release', '--target', 'sqld_test_host') -RunLog $runLog -Verdicts $verdicts
    $env:X64BASE_SQLD_DIR = Join-Path (Get-Location) 'build\Release'
    foreach ($exe in 'sqld_test_host.exe', 'x64base_sqld.exe') { if (-not (Test-Path (Join-Path $env:X64BASE_SQLD_DIR $exe))) { throw "build\Release\$exe is missing. Run .\build.ps1, then this script again." } }
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $env:PATH = (Join-Path (Get-Location) 'build\Release') + ';' + (Join-Path (Get-Location) 'build\vcpkg_installed\x64-windows\bin') + ';' + (Join-Path (Get-Location) 'dottalkpp\bin') + ';' + $env:PATH

    $PSNativeCommandUseErrorActionPreference = $false
    $steps = @(
        @{ Name = 'Timing log: unit tests'; Run = @('tools\registries\tests\test_timing_log.py') },
        @{ Name = 'Timing log: build the table'; Run = @('tools\registries\timing_log.py', 'rebuild') },
        @{ Name = 'Timing log: read it back'; Run = @('tools\registries\timing_log.py', 'check') },
        @{ Name = 'Recipe book: unit tests'; Run = @('tools\recipes\tests\test_run_recipe.py') },
        @{ Name = 'Cook RCP.SQLD.CASCADE.JS'; Run = @('tools\recipes\run_recipe.py', 'run', 'RCP.SQLD.CASCADE.JS') }
    )
    foreach ($s in $steps) {
        Write-Host "$($s.Name)..."
        "==== $($s.Name)" | Out-File -Append -FilePath $runLog
        $with = $s.Run
        $out = @(& $py12 @with 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | Out-File -Append -FilePath $runLog
        # Exit 3 from a cook is REVIEW: slower than the last one, which a hidden job may be.
        $ok = $rc -eq 0 -or ($rc -eq 3 -and $s.Name -like 'Cook*')
        $verdicts[$s.Name] = if ($ok) { 'PASS' } else { "FAIL (exit $rc; $($out | Select-Object -Last 1))" }
    }
    $PSNativeCommandUseErrorActionPreference = $true
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
}
finally {
    Write-Host ''
    Write-Host '==== Timing log check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
