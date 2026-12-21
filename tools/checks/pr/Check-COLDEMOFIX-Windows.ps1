# Windows check for the columnar_tour demo fill fix (PR 626, DQ-0205, AIF-209).
# PR 605's check showed the demo as "RUN": on Grimwood it took about 510 s and
# tools\demos\run_demo.py stops a demo after 300 s. The time was the ten
# 10,000-row setup UPDATEs, each staged row making and removing its own
# record-lock file. The demo now fills under LOCK TABLE (SQLSEL borrows the
# caller's table lock and takes no row locks). Only the demo script, its
# golden transcript, a plan note and a queue row change, so nothing is built:
# the staged dottalkpp\bin\dottalkpp.exe is used as it is.
# Checks: the demo replays CURRENT inside the runner's 300 s limit, and it
# leaves no SALES.dbf.lock.* files behind in its scratch folder.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-COLDEMOFIX-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\coldemofix_check_$stamp.log"
$runLog = Join-Path $data "tmp\coldemofix_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 119cc33f3 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'PR 626 is not merged into development yet (commit 119cc33f3 is missing). Merge PR 626 on GitHub, then run this script again.'
    }
    $verdicts['PR 626 present'] = 'PASS'

    $rt = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe'
    if (-not (Test-Path -LiteralPath $rt)) {
        throw "No staged exe at $rt. Run .\datarun.ps1 once (it stages the newest Release build), then run this script again."
    }
    $verdicts['Staged exe'] = "built $((Get-Item -LiteralPath $rt).LastWriteTime.ToString('yyyy-MM-dd HH:mm'))"

    $dbfDir = Join-Path $data 'tmp\demos\columnar_tour\dbf'
    $before = @()
    if (Test-Path -LiteralPath $dbfDir) { $before = @(Get-ChildItem -LiteralPath $dbfDir -Filter 'SALES.dbf.lock.*' -File) }
    "Lock files in the demo folder before the run: $($before.Count)" | Out-File -Append -FilePath $runLog

    Write-Host 'Replaying the columnar_tour demo (limit 300 s, output in the runs log)...'
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $PSNativeCommandUseErrorActionPreference = $false
    $demoOut = & $py12 -I .\tools\demos\run_demo.py columnar_tour --exe $rt --timeout 300 2>&1 | Out-String
    $PSNativeCommandUseErrorActionPreference = $true
    $sw.Stop()
    $demoOut | Out-File -Append -FilePath $runLog
    $secs = [Math]::Round($sw.Elapsed.TotalSeconds, 1)
    $dl = [regex]::Match($demoOut, 'DEMO columnar_tour: (\w+)')
    $verdicts['Demo columnar_tour'] = if ($dl.Success -and $dl.Groups[1].Value -eq 'CURRENT') { "CURRENT in $secs s (was about 510 s)" }
        elseif ($dl.Success) { "FAIL: $($dl.Groups[1].Value) after $secs s (the diff is in the runs log)" }
        else { "FAIL: no verdict after $secs s (see the runs log)" }
    $verdicts['Inside the 300 s limit'] = if ($secs -lt 300) { 'PASS' } else { "FAIL ($secs s)" }

    $after = @()
    if (Test-Path -LiteralPath $dbfDir) { $after = @(Get-ChildItem -LiteralPath $dbfDir -Filter 'SALES.dbf.lock.*' -File) }
    $verdicts['Lock files left behind'] = if ($after.Count -eq 0) { 'PASS (none)' } else { "FAIL ($($after.Count) in $dbfDir)" }
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
}
finally {
    Write-Host ''
    Write-Host '==== Columnar demo fix check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-26} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Run log: $runLog"
    Stop-Transcript | Out-Null
}
