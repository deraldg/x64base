# Windows check for the coordination page (/AI/coordination; AIF-213, R155).
# Runs the unit tests, builds the two tables from the log on this machine and reads
# Runs the unit tests, then makes the page from this computer's own data and fails if
# any section could not be read. It writes nothing but its log, and does not touch
# the running gateway on port 3000.
# Restart the gateway (.\start-ai.ps1) to see http://localhost:3000/AI/coordination.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-COORDPAGE-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\coordpage_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\reports\coordination_view.py')) {
        throw 'The coordination page is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $PSNativeCommandUseErrorActionPreference = $false
    $steps = @(
        @{ Name = 'Coordination page: unit tests'; Run = @('tools\reports\tests\test_coordination_view.py') },
        @{ Name = 'Table reader: unit tests'; Run = @('tools\dbf\tests\test_crud_logic.py') },
        @{ Name = 'Gateway: unit tests'; Run = @('tools\reports\tests\test_serve_dynamic_reports.py') },
        @{ Name = 'Coordination page: every section reads'; Run = @('tools\reports\coordination_view.py', '--check') }
    )
    foreach ($s in $steps) {
        Write-Host "$($s.Name)..."
        $with = $s.Run
        $out = @(& $py12 @with 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | ForEach-Object { Write-Host "  $_" }
        $verdicts[$s.Name] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($out | Select-Object -Last 1))" }
    }
    $PSNativeCommandUseErrorActionPreference = $true
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
}
finally {
    Write-Host ''
    Write-Host '==== Coordination page check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
