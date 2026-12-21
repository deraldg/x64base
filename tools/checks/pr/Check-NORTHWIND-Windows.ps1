# Windows check for the Northwind conformance tester (DQ-0232).
# No build: the PR changes no engine code. It stages the newest engine through
# the recipe book, compares every Northwind value with Microsoft's script, cooks
# RCP.NORTHWIND.SQLSEL, then asks SQL Server, SQLite and x64base the 27 questions
# against the saved answer key. SQL Server gets a scratch database
# (x64base_northwind) that the runner drops. PostgreSQL is left out: psql would
# ask for a password. No timing is taken.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-NORTHWIND-Windows.ps1
$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
$env:PYTHONIOENCODING = 'utf-8'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\northwind_check_$stamp.log"
$runLog = Join-Path $data "tmp\northwind_runs_$stamp.log"
$report = Join-Path $data "tmp\northwind_report_$stamp.md"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
$nw = Join-Path $data 'systems\northwind'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    if (-not (Test-Path (Join-Path $nw 'conformance\answers\key.json'))) {
        throw 'The Northwind PR is not merged into development yet. Merge it on GitHub, then run this script again.'
    }
    $verdicts['Northwind PR present'] = 'PASS'

    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Enter-CheckData -Verdicts $verdicts

    # Files made from Microsoft's script are up to date.
    & $py12 (Join-Path $nw 'scripts\northwind_source.py') --check *>&1 | Out-File -Append -FilePath $runLog
    $verdicts['Files match the script'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { 'FAIL (see the runs log)' }

    # The recipe stages the newest built engine, makes the search files and grades the questions.
    & $py12 'tools\recipes\run_recipe.py' run RCP.NORTHWIND.SQLSEL *>&1 | Out-File -Append -FilePath $runLog
    $verdicts['Recipe RCP.NORTHWIND.SQLSEL'] = if ($LASTEXITCODE -eq 0) { 'PASS' } else { "FAIL (exit $LASTEXITCODE, see the runs log)" }

    $out = & $py12 (Join-Path $nw 'scripts\northwind_verify.py') *>&1
    $code = $LASTEXITCODE
    $out | Out-File -Append -FilePath $runLog
    $verdicts['Every value equal'] = if ($code -eq 0) { "PASS ($(@($out)[-1]))" } else { 'FAIL (see the runs log)' }

    & $py12 (Join-Path $nw 'conformance\northwind_conformance.py') --engines sqlserver,sqlite,duckdb,x64base --report $report *>&1 | Out-File -Append -FilePath $runLog
    $code = $LASTEXITCODE
    $verdicts['27 questions, all engines'] = if ($code -eq 0) { 'PASS' } else { "FAIL (exit $code, see $report)" }
    if (Test-Path $report) {
        # The engine table: name, match, explained, fail, review.
        Get-Content $report -Encoding utf8 | Where-Object { $_ -match '^\| (SQL Server|SQLite|DuckDB|x64base|sqlserver|duckdb) ' } |
            ForEach-Object { $c = $_.Trim('| ').Split('|').Trim(); $verdicts["  $($c[0].Split(',')[0])"] = if ($c[1] -like 'skipped*') { $c[1] } else { "$($c[1]) match, $($c[2]) explained, $($c[3]) wrong, $($c[4]) to review" } }
    }

    # Nothing in the tree may have changed.
    $dirty = @(git status --porcelain -uall -- dottalkpp/data/systems/northwind)
    $verdicts['Tree unchanged'] = if ($dirty.Count -eq 0) { 'PASS' } else { "FAIL ($($dirty -join '; '))" }
}
catch {
    $verdicts['Script stopped'] = "FAIL: $($_.Exception.Message)"
}
finally {
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Northwind conformance check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Report: $report"
    Write-Host "Runs log: $runLog"
    Stop-Transcript | Out-Null
}
