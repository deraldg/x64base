# Windows check for the BBS wake checker (AIF-183 route 6).
# Unit tests, then one dry run against the real BBS: it reads the board, changes nothing,
# wakes nobody and mails nobody. Fallback: revert the PR; no engine code changes.
# The task "x64base Merge Checks" runs it after the merge. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-BBSWAKE-Windows.ps1
$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\bbswake_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}
try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    if (-not (Test-Path 'tools\bbs\bbs_wake.py')) { throw 'The PR is not merged into development yet. Merge it, then run this again.' }
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $PSNativeCommandUseErrorActionPreference = $false
    $steps = @(
        @{ Name = 'Unit tests'; Run = @('tools\bbs\test_bbs_wake.py') },
        @{ Name = 'Unit tests, Grok and Codex'; Run = @('tools\bbs\test_bbs_wake_agents.py') },
        @{ Name = 'Real BBS, dry run'; Run = @('tools\bbs\bbs_wake.py', 'run', '--dry-run') },
        @{ Name = 'Status'; Run = @('tools\bbs\bbs_wake.py', 'status') }
    )
    foreach ($s in $steps) {
        $with = $s.Run
        $out = @(& $py12 @with 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | ForEach-Object { Write-Host "  $_" }
        $verdicts[$s.Name] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($out | Select-Object -Last 1))" }
    }
}
catch { $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))" }
finally {
    Write-Host ''
    Write-Host '==== BBS wake check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-27} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
