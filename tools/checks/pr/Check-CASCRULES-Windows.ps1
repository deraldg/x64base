# Windows check for AIF-184 RD4: Cascade's REQUIRED and DEFAULT rules.
# Builds dottalkpp in the existing D:\code\ccode build (Release), runs
# cascade_erp_rules.dts, which STORES the rules in the gitignored
# systems\cascade_erp\schemas\SYSRULE + SYSRULEBIND, asks VALIDATE RULES of all
# 34 tables, runs the specs that read Cascade, then the curated suite.
# Fallback: RULE UNBIND a field, or delete those two files; no table changes.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-CASCRULES-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\cascrules_check_$stamp.log"
$suiteLogRel = "tmp\cascrules_suite_$stamp.log"
$runLog = Join-Path $data "tmp\cascrules_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    # The PR's own files must be on development before the check means anything.
    $rules = Join-Path $data 'systems\cascade_erp\scripts\cascade_erp_rules.dts'
    if (-not (Test-Path $rules)) {
        throw 'The CASCRULES PR (AIF-184) is not merged into development yet (cascade_erp_rules.dts is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['CASCRULES PR present'] = 'PASS'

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

    # Store the rules, then ask every marked table for rows that break one.
    $tables = Select-String -Path $rules -Pattern '^USE (CASCADE_\w+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }
    $lines = @('DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_rules.dts') + ($tables | ForEach-Object { "USE $_"; 'VALIDATE RULES' })
    $rulesLog = Join-Path $data "tmp\cascrules_store_$stamp.log"
    .\datarun.ps1 -CommandLines $lines *>&1 | Out-File -FilePath $rulesLog
    $bound = @(Select-String -Path $rulesLog -Pattern 'RULE BIND CASCADE_\S+: (written|unchanged) in').Count
    $clean = @(Select-String -Path $rulesLog -Pattern 'VALIDATE RULES: OK - CASCADE_').Count
    $verdicts['Rules stored (149)'] = if ($bound -eq 149) { 'PASS' } else { "FAIL ($bound; see $rulesLog)" }
    $verdicts['Tables that keep their rules (34)'] = if ($tables.Count -eq 34 -and $clean -eq 34) { 'PASS' } else { "FAIL ($clean of $($tables.Count); see $rulesLog)" }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($s in 'CASCADE_ENV', 'CASCADE_VIEWS', 'SQLSEL_CASCADE', 'SQLSEL_STORED_NULL', 'DESCRIBE_DATABASE', 'REQUIRED_DEFAULT') {
        $rel = "tmp\cascrules_$($s.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $s QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $s"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${s}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${s}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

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
    Write-Host '==== Required and default values, CASCRULES (AIF-184) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
