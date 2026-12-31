# Windows check for the versioned backup (restic).
# Runs its unit tests with the real restic on made-up folders with a password of their
# own (the warning for a nearly full drive and loose files too), and those of the project's
# files with a made-up repository and key (only the owner may read it). Then it prints the plan of the two scheduled
# tasks. It sets up no store, registers no task, asks for no password and reads none.
# Without restic (winget install restic.restic) the verdict is REVIEW, not PASS.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-VERSIONED-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\versioned_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\backup_tools\versioned_backup.py')) {
        throw 'The versioned backup is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $PSNativeCommandUseErrorActionPreference = $false
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    if (Get-Command restic -ErrorAction SilentlyContinue) {
        & restic version
        & $py12 tools\backup_tools\test_versioned_backup.py
        $verdicts['Unit tests, with the real restic'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
    }
    else { $verdicts['Unit tests, with the real restic'] = 'REVIEW (restic is not installed on this machine yet)' }
    & $py12 tools\backup_tools\test_project_files.py
    $verdicts['Unit tests of the project files'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
    & pwsh -NoProfile -File tools\backup_tools\register_versioned_tasks.ps1 -Plan
    $verdicts['Scheduled tasks: plan only'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    Write-Host ''
    Write-Host '==== Versioned backup check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-42} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
