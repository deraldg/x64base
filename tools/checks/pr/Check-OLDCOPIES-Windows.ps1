# Windows check for an app's older set-aside copies (data.old-<stamp>).
# A rebuild sets an app's old copy aside. Only the newest old copy keeps its index
# folders; the older ones keep their tables and lose the indexes. This runs the tests
# of that rule on made-up folders in TEMP. It starts no app, and no real copy is touched.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-OLDCOPIES-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\oldcopies_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    $test = 'dottalkpp\data\apps\test_old_copies.py'
    if (-not (Test-Path $test)) { throw 'This is not merged into development yet. Merge the PR on GitHub, then run this script again.' }
    $PSNativeCommandUseErrorActionPreference = $false
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    & $py12 $test -v
    $verdicts['Tests of the older copies'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    Write-Host ''
    Write-Host '==== Older app copies check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-42} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
