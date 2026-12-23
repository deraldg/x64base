# Windows check for the T0 PR of the TRIGGER command (AIF-087): the new test-only
# spec TRIGGERS (15 guards green, 0 of 33 arms), REGRESSION TRIGGERVETO COVERAGE
# (7 of 23 kinds of write reach both triggers) with its RECOVERY arm, whose count
# was corrected, and trigger_sessions.py (separate processes and a killed one),
# then the curated suite. Builds dottalkpp in the existing D:\code\ccode build
# (Release). No engine behavior changes. Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-TRG0-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\trg0_check_$stamp.log"
$suiteLogRel = "tmp\trg0_suite_$stamp.log"
$runLog = Join-Path $data "tmp\trg0_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    # The PR's own files must be on development before the check means anything.
    $spec = Join-Path $data 'scripts\triggers_regression.dts'
    $fixture = Join-Path $data 'systems\trigger_fixture\TGO.csv'
    if (-not ((Test-Path $spec) -and (Test-Path $fixture))) {
        throw 'The trigger tests PR (AIF-087 T0) is not merged into development yet (triggers_regression.dts is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['Trigger tests PR present'] = 'PASS'

    Write-Host 'Building dottalkpp (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', '--config', 'Release')
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
    # Two checks never run engine specs in dottalkpp\data at once (CheckWait.ps1).
    Enter-CheckData -Verdicts $verdicts

    # Stage the fresh build into the runtime bin before any datarun call.
    $built = Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'
    $rt = Join-Path (Get-Location) 'dottalkpp\bin\dottalkpp.exe'
    if (-not (Test-Path $rt) -or (Get-Item $rt).LastWriteTime -lt (Get-Item $built).LastWriteTime) {
        try {
            Copy-Item -LiteralPath $built -Destination $rt -Force
            $verdicts['Runtime exe staged'] = 'PASS'
        }
        catch {
            $holders = @(Get-CimInstance Win32_Process -Filter "Name='dottalkpp.exe'" |
                Where-Object { $_.ExecutablePath -eq $rt })
            $who = foreach ($h in $holders) {
                $parent = Get-CimInstance Win32_Process -Filter "ProcessId=$($h.ParentProcessId)" -ErrorAction SilentlyContinue
                "PID $($h.ProcessId) (started by $(if ($parent) { "$($parent.Name) PID $($parent.ProcessId)" } else { 'an exited process' }))"
            }
            $aside = "$rt.held_$stamp"
            Rename-Item -LiteralPath $rt -NewName (Split-Path $aside -Leaf)
            Copy-Item -LiteralPath $built -Destination $rt -Force
            $verdicts['Runtime exe staged'] = "PASS (it was held by $($who -join ', '); that copy was renamed to $(Split-Path $aside -Leaf) and keeps running)"
        }
    }
    else {
        $verdicts['Runtime exe staged'] = 'PASS (already current)'
    }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    $runs = [ordered]@{
        'Spec TRIGGERS'          = @('RUN TRIGGERS', 'TRIGGERS: PASS')
        'Which writes reach one' = @('TRIGGERVETO COVERAGE', 'TRIGGER COVERAGE: PASS')
        'TRIGGERVETO RECOVERY'   = @('TRIGGERVETO RECOVERY', 'RECOVERY: PASS')
        'TRIGGERVETO'            = @('TRIGGERVETO', 'TRIGGER VETO ARM: PASS')
    }
    foreach ($k in $runs.Keys) {
        $command, $green = $runs[$k]
        $rel = "tmp\trg0_$($command.ToLower() -replace ' ', '_')_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION $command QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts[$k] = if (-not (Test-Path $log)) { 'FAIL (no log written; see the runs log)' }
            elseif (Select-String -Path $log -SimpleMatch $green -Quiet) { 'PASS' }
            else { "FAIL (see $log)" }
    }

    # Separate processes, one of them killed. "missing" is right until T2 and T3.
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $PSNativeCommandUseErrorActionPreference = $false
    $sessions = & $py12 .\tools\checks\trigger_sessions.py --exe $rt 2>&1 | Out-String
    $PSNativeCommandUseErrorActionPreference = $true
    Add-Content -Path $runLog -Value $sessions
    $line = ($sessions -split "`r?`n" | Where-Object { $_ -match '^TRIGGER_SESSIONS:' } | Select-Object -Last 1)
    $verdicts['Sessions and a crash'] = if ($line -match ': PASS') { 'PASS' } else { "FAIL ($line; see $runLog)" }

    # The specs erase their tables.
    $left = @('trigger_fixture\dbf', 'trigger_fixture\schemas' | ForEach-Object {
        Get-ChildItem -LiteralPath (Join-Path $data "systems\$_") -File | Where-Object { $_.Name -ne '.gitkeep' } })
    $verdicts['Fixture tables cleaned up'] = if ($left.Count -eq 0) { 'PASS' } else { "WARN ($($left.Count) files left: $(($left | Select-Object -First 5 -ExpandProperty Name) -join ', '))" }

    Write-Host 'Running the curated suite...'
    .\datarun.ps1 -CommandLines "REGRESSION CURATED SUITE QUIET LOG $suiteLogRel" *>&1 | Out-File -Append -FilePath $runLog
    $suiteLog = Join-Path $data $suiteLogRel
    if (-not (Test-Path $suiteLog)) { throw "the curated suite wrote no log; see the runs log" }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }
}
catch {
    $verdicts['Script stopped'] = $_.Exception.Message
    # Only real compiler/linker error lines, cut short (spec descriptions also say "error").
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Trigger tests (AIF-087 T0) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
