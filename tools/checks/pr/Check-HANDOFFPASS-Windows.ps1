# Windows check for PASS.HANDOFFS and the age of proposed passes (AIF-213, R155 item 213.5).
# Runs the unit tests, then both checks on this machine's real BBS store as a DRY RUN: no
# run row, no finding, no BBS post and no email. REVIEW or FAIL from the check itself is a
# good result here (it found old hand-offs); only "could not read" or a crash fails.
# The first real run is the daily Pass Runner at 07:15 PT.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-HANDOFFPASS-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\handoffpass_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\passes\handoffs_audit.py')) {
        throw 'PASS.HANDOFFS is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $PSNativeCommandUseErrorActionPreference = $false
    $steps = @(
        @{ Name = 'Hand-off check: unit tests'; Run = @('tools\passes\tests\test_handoffs_audit.py'); Good = @(0) },
        @{ Name = 'Pass runner: unit tests'; Run = @('tools\passes\tests\test_run_passes.py'); Good = @(0) },
        @{ Name = 'Hand-off check: real store, dry run'; Run = @('tools\passes\run_passes.py', 'run', 'PASS.HANDOFFS', '--dry-run'); Good = @(0, 3, 4) },
        @{ Name = 'Proposed passes: real catalog'; Run = @('tools\passes\handoffs_audit.py', 'proposed'); Good = @(0, 3) }
    )
    foreach ($s in $steps) {
        Write-Host "$($s.Name)..."
        $with = $s.Run
        $out = @(& $py12 @with 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | ForEach-Object { Write-Host "  $_" }
        $broke = @($out | Where-Object { $_ -match 'check raised' }).Count -gt 0
        $verdicts[$s.Name] = if (($s.Good -contains $rc) -and -not $broke) { 'PASS' } else { "FAIL (exit $rc; $($out | Select-Object -Last 1))" }
    }
    $PSNativeCommandUseErrorActionPreference = $true
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
}
finally {
    Write-Host ''
    Write-Host '==== Hand-off pass check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
