# Windows check for the safer nightly backup (after the data loss of 2026-12-27).
# Runs the unit tests (they make and delete a real junction in a folder of their own),
# the pass runner's tests, then READS the real backup folders: which runs are whole and
# which would be pruned tonight. It makes no backup, deletes no run, registers no task.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SAFEBACKUP-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\safebackup_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\backup_tools\backup_runs.psm1')) {
        throw 'The backup PR is not merged into development yet. Merge it on GitHub, then run this script again.'
    }
    $PSNativeCommandUseErrorActionPreference = $false
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    & pwsh -NoProfile -File tools\backup_tools\test_backup_runs.ps1
    $verdicts['Backup rules: unit tests, real junction'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
    & $py12 tools\passes\tests\test_run_passes.py
    $verdicts['Pass runner: unit tests'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
    & pwsh -NoProfile -File tools\backup_tools\register_backup_tasks.ps1 -Plan
    $verdicts['Scheduled tasks: plan only'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }

    Import-Module .\tools\backup_tools\backup_runs.psm1 -Force
    $runs = @(Get-BackupRuns 'D:\backups\grimwood')
    $runs | ForEach-Object { Write-Host "  $($_.Name)  whole=$($_.Complete)" }
    $whole = @($runs | Where-Object { $_.Complete })
    $gone = @(Select-PrunableRuns $runs 7 4 (Get-Date) | ForEach-Object { $_.Name })
    Write-Host "  would be pruned tonight: $($gone -join ', ')"
    $verdicts['Real runs on D: read'] = if ($whole.Count -eq 0) { 'FAIL (no whole run found)' }
        elseif ($gone -contains $whole[0].Name) { 'FAIL (the newest whole run would be pruned)' }
        else { "PASS ($($whole.Count) whole of $($runs.Count); newest $($whole[0].Name))" }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    Write-Host ''
    Write-Host '==== Safer backup check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-42} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
