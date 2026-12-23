# Windows check for AIF-184 RD2: defaults and REQUIRED on every native new row
# (APPEND, INSERT, IMPORT, IMPORTSQL, DDL SEED), and APPEND under TABLE ON waits
# for COMMIT. Builds dottalkpp in the existing D:\code\ccode build (Release),
# runs the specs of the paths it touches, REGRESSION TRIGGERVETO COVERAGE, then
# the curated suite. Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-RD2-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\rd2_check_$stamp.log"
$suiteLogRel = "tmp\rd2_suite_$stamp.log"
$runLog = Join-Path $data "tmp\rd2_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    # The PR's own files must be on development before the check means anything.
    $late = Join-Path $data 'systems\reqdef_fixture\RQTLATE.csv'
    if (-not (Test-Path $late)) {
        throw 'The RD2 PR (AIF-184) is not merged into development yet (RQTLATE.csv is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['RD2 PR present'] = 'PASS'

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
    foreach ($s in 'REQUIRED_DEFAULT', 'TRIGGERS', 'FOREIGN_KEYS', 'KEYS', 'IMPORT_INDEX', 'IMPORTSQL_CSV', 'IMPORTSQL_ISO', 'RULES_DB') {
        $rel = "tmp\rd2_$($s.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $s QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $s"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${s}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${s}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    # A buffered APPEND reaches both triggers now (8 of 23 kinds of write).
    $cov = .\datarun.ps1 -CommandLines 'REGRESSION TRIGGERVETO COVERAGE' *>&1 | Out-String
    Add-Content -Path $runLog -Value $cov
    $line = ($cov -split "`r?`n" | Where-Object { $_ -match '^TRIGGER COVERAGE:' } | Select-Object -Last 1)
    $verdicts['Trigger coverage'] = if ($line -match ': PASS') { 'PASS' } else { "FAIL ($line)" }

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
    Write-Host '==== Required and default values, RD2 (AIF-184) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
