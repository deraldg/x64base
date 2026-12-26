# Windows check for the AI cost log (SYSAIPLAN, SYSAICOST; AIF-189).
# Runs the unit tests, builds the two tables from the log on this machine and reads
# them back. An empty log is fine: it builds empty tables. It adds no row, prints no
# plan, price or reading, and does not touch the running gateway on port 3000.
# Restart the gateway (.\start-ai.ps1) to see http://localhost:3000/AI/costs.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-AICOSTLOG-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$transcript = Join-Path (Get-Location) "dottalkpp\data\tmp\aicostlog_check_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'tools\reports\ai_costs.py')) {
        throw 'The AI cost log is not merged into development yet. Merge the PR on GitHub, then run this script again.'
    }
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $PSNativeCommandUseErrorActionPreference = $false
    $steps = @(
        @{ Name = 'AI cost log: unit tests'; Run = @('tools\reports\tests\test_ai_costs.py') },
        @{ Name = 'Table reader: unit tests'; Run = @('tools\dbf\tests\test_crud_logic.py') },
        @{ Name = 'AI cost log: build the tables'; Run = @('tools\reports\ai_costs.py', 'rebuild') },
        @{ Name = 'AI cost log: read them back'; Run = @('tools\reports\ai_costs.py', 'check') }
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
    Write-Host '==== AI cost log check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Stop-Transcript | Out-Null
}
