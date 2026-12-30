# Windows check for the GitHub export of the nightly backup (one late answer lost the rest).
# Runs its unit tests, which ask GitHub nothing, then reads two real pull requests through
# the changed code. It writes no backup and leaves the export's cache alone.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-GITHUBEXPORT-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\githubexport_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\backup_tools\test_github_export.py')) {
        throw 'The export fix is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $PSNativeCommandUseErrorActionPreference = $false
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    & $py12 tools\backup_tools\test_github_export.py
    $verdicts['Unit tests'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
    & $py12 -c "import sys; sys.path.insert(0, r'tools\backup_tools'); import github_export as g; [print(n, g.gh_json(f'repos/deraldg/x64base/pulls/{n}')['title'], len(g.gh_json(f'repos/deraldg/x64base/pulls/{n}/reviews?per_page=100', True)), 'reviews') for n in (1182, 1143)]"
    $verdicts['Two real pull requests read'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE)" }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    Write-Host ''
    Write-Host '==== GitHub export check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-42} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
