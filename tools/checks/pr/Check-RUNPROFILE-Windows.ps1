# Windows check for the run profile (DOTTALK_RUN_PROFILE, AIF-045): fixed settings for tests
# and servers, and no saved preference leaking from one member to another. Builds dottalkpp in
# the existing D:\code\ccode build (Release), runs tools/checks/user_preferences.py on a
# throwaway member list, and runs DEF_FAMILY from a session set to Italian: it compares English
# text, so it failed that way before this change.
# Not covered: the console arms (no pseudo-terminal on Windows); see init_local.ini once by hand.
# Fallback: revert the PR; an init_local.ini left behind is ignored by older programs.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-RUNPROFILE-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\runprofile_check_$stamp.log"
$runLog = Join-Path $data "tmp\runprofile_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    # The PR's own files must be on development before the check means anything.
    $prefs = Join-Path (Get-Location) 'include\cli\run_profile.hpp'
    if (-not (Test-Path $prefs)) {
        throw 'The run-profile PR is not merged into development yet (run_profile.hpp is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['Run-profile PR present'] = 'PASS'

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

    # A member list of its own in a scratch folder; the live one is not opened.
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    $PSNativeCommandUseErrorActionPreference = $false
    $out = & $py12 .\tools\checks\user_preferences.py --exe $rt 2>&1 | Out-String
    $spec = & .\datarun.ps1 -NoStage -CommandLines 'SET LANGUAGE TO it', 'REGRESSION RUN DEF_FAMILY', 'SET LANGUAGE STATUS' *>&1 | Out-String
    $PSNativeCommandUseErrorActionPreference = $true
    Add-Content -Path $runLog -Value $out
    Add-Content -Path $runLog -Value $spec
    $line = ($out -split "`r?`n" | Where-Object { $_ -match '^USER_PREFERENCES:' } | Select-Object -Last 1)
    $verdicts['USER PREF through the program'] = if ($line -match ': PASS') { "PASS ($line)" } else { "FAIL ($line)" }
    $verdicts['Started with profile test'] = if ($spec -match 'fixed settings \(DOTTALK_RUN_PROFILE=test\)') { 'PASS' } else { 'FAIL' }
    $verdicts['DEF_FAMILY from an Italian session'] = if ($spec -match 'DEF_FAMILY: PASS') { 'PASS' } else { 'FAIL' }
    $verdicts['Italian given back afterwards'] = if ($spec -match 'Message locale: it') { 'PASS' } else { 'FAIL' }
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
    Write-Host '==== Run profile (AIF-045) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
