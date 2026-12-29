# Windows check for the restore script and the monthly restore test.
# Runs the unit tests (a small made-up backup in a folder of their own, read with the
# real engine), then restores one real table, the BBS posts, from the newest whole
# backup into a new folder, counts it, and removes that folder again.
# The backups are only read. No live file is written.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-RESTORE-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\restore_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
$to = "D:\restore_check_$stamp"
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\backup_tools\restore_backup.py')) {
        throw 'The restore script is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $PSNativeCommandUseErrorActionPreference = $false
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $out = @(& $py12 tools\backup_tools\test_restore_backup.py 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    $out | ForEach-Object { Write-Host $_ }
    $verdicts['Unit tests, with the engine'] = if ($rc -ne 0) { "FAIL (exit $rc)" }
        elseif ($out -match 'skipped=2') { 'FAIL (the engine tests did not run: no engine found)' } else { 'PASS' }

    & $py12 tools\backup_tools\restore_backup.py list
    & $py12 tools\backup_tools\restore_backup.py get dottalkpp/data/metadata/bbs/SYSPOST.dbf --to $to
    $rc = $LASTEXITCODE
    $dbf = Join-Path $to 'dottalkpp\data\metadata\bbs\SYSPOST.dbf'
    $n = if (Test-Path -LiteralPath $dbf) { [BitConverter]::ToUInt32([IO.File]::ReadAllBytes($dbf), 4) } else { 0 }
    $verdicts['BBS posts restored from the newest backup'] = if ($rc -eq 0 -and $n -gt 0) { "PASS ($n posts)" } else { "FAIL (exit $rc, $n posts)" }

    # A whole folder, typed the Windows way. The check of 2026-12-28 failed on both forms.
    & $py12 tools\backup_tools\restore_backup.py get 'D:\code\ccode\dottalkpp\data\metadata\bbs' --to "$to\folder"
    $rc = $LASTEXITCODE
    $n = @(Get-ChildItem -LiteralPath "$to\folder" -Recurse -File -ErrorAction SilentlyContinue).Count
    $verdicts['BBS folder restored, Windows path'] = if ($rc -eq 0 -and $n -gt 1) { "PASS ($n files)" } else { "FAIL (exit $rc, $n files)" }

    & $py12 tools\backup_tools\restore_backup.py get dottalkpp/data/metadata/bbs --to D:\code\ccode\dottalkpp\data\restore_check
    $verdicts['Refuses to write into the live data'] = if ($LASTEXITCODE -eq 2 -and -not (Test-Path 'dottalkpp\data\restore_check')) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    if (Test-Path -LiteralPath $to) { Remove-Item -LiteralPath $to -Recurse -Force }
    Write-Host ''
    Write-Host '==== Restore check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-46} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
