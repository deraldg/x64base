# Windows check for the Turbo Vision screens (2026-12-23 PT):
#   1. after Alt-X from GENERIC, FOXTUI, FOXPRO and ARCTICTALK the prompt shows
#      typing and answers, twice in a row;
#   2. BROWSETV opened from ArcticTalk's command line takes the keyboard, Esc
#      closes it, and its footer has no stray ~ marks.
# Builds dottalkpp in the existing D:\code\ccode build (Release), then
# tv_screens_console_check.py runs the built exe in a Windows pseudoconsole,
# types into it and reads what it shows. Reads STUDENTS only; the saved layout
# goes to a scratch folder. Does not stage the exe into dottalkpp\bin.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-TVSCREENS-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\tvscreens_check_$stamp.log"
$runLog = Join-Path $data "tmp\tvscreens_runs_$stamp.log"
$screenLog = Join-Path $data "tmp\tvscreens_screens_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    if (-not (Test-Path 'src\tv\tv_console_session.cpp')) {
        throw 'The Turbo Vision screen fixes are not merged into development yet (src\tv\tv_console_session.cpp is missing). Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Screen fixes present'] = 'PASS'

    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', '--config', 'Release')
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
    Enter-CheckData -Verdicts $verdicts

    $built = Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'
    $driver = Join-Path (Get-Location) 'tools\checks\pr\tv_screens_console_check.py'
    $PSNativeCommandUseErrorActionPreference = $false
    # The full path: with a stray dottalkpp\data\data folder present (Grimwood had
    # one until 2026-12-23) the CLI takes that as its data folder, and a relative name is not found.
    $table = Join-Path $data 'dbf\x64\STUDENTS.dbf'
    $out = & $py12 $driver --exe $built --cwd $data --out $screenLog --table $table 2>&1
    $code = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $out | Out-File -Append -FilePath $runLog
    $lines = @($out | ForEach-Object { "$_" } | Where-Object { $_ -match '^(.+): (PASS|FAIL.*)$' })
    foreach ($l in $lines) {
        if ($l -match '^(.+?): (PASS|FAIL.*)$') { $verdicts[$Matches[1]] = $Matches[2] }
    }
    $verdicts['Screen driver'] = if ($lines.Count -eq 0) { "FAIL (it reported nothing, exit $code; see the runs log)" }
        elseif ($code -eq 0) { 'PASS' } else { "FAIL (exit $code; the screens it saw are in the screens log)" }
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Turbo Vision screens check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-48} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Screens log: $screenLog"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
