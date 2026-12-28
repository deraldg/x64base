# Windows check for PASS.LIVELINKS (links in scratch folders that lead to live data).
# Runs the unit tests, which make and remove real junctions in a folder of their own, then
# the check itself on this machine as a DRY RUN: no run row, no BBS post, no email.
# A link it finds is reported as REVIEW here; nothing is removed.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-LIVELINKS-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\livelinks_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\passes\live_links.py')) {
        throw 'PASS.LIVELINKS is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $PSNativeCommandUseErrorActionPreference = $false
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    foreach ($t in 'test_live_links.py', 'test_run_passes.py') {
        & $py12 "tools\passes\tests\$t"
        $verdicts["Unit tests: $t"] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
    }
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $out = @(& $py12 tools\passes\live_links.py 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    $out | ForEach-Object { Write-Host "  $_" }
    $verdicts['This machine: links to live data'] = switch ($rc) {
        0 { "PASS ($([int]$sw.Elapsed.TotalSeconds) s; $($out[0]))" }
        4 { "REVIEW ($($out[0]))" }
        default { "FAIL (exit $rc; $($out[-1]))" }
    }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    Write-Host ''
    Write-Host '==== Live link check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
