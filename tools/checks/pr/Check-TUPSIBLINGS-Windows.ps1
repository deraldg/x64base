# Windows check for DQ-0069 step 4: TUPVALIDATE and TUPEXPORT. Owner go
# 2026-12-23 PT ("yes"). Builds dottalkpp (and with it the Workbench) and the
# page's test in the existing D:\code\ccode build (Release; waits for other
# builds), stages the fresh exe, runs the page's test and its smoke, the
# two new specs and their neighbours, then the curated suite. The smoke
# starts the freshly built Workbench on a private data folder under %TEMP%, fills
# and runs the page's own controls, and closes; its picture is kept in data\tmp.
# Fallback: revert the PR. It changes no file format; the specs write sandbox
# tables and files under data\tmp only.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-TUPSIBLINGS-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\tupsiblings_check_$stamp.log"
$suiteLogRel = "tmp\tupsiblings_suite_$stamp.log"
$runLog = Join-Path $data "tmp\tupsiblings_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor e8962df7c HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0069 step 4 PR is not merged into development yet (commit e8962df7c is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0069 step 4 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp, the Workbench and the page test (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'dottalkpp', 'arctictalk_workbench', 'uidef_command_panel_test', '--config', 'Release')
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
            $aside = "$rt.held_$stamp"
            Rename-Item -LiteralPath $rt -NewName (Split-Path $aside -Leaf)
            Copy-Item -LiteralPath $built -Destination $rt -Force
            $verdicts['Runtime exe staged'] = "PASS (the old copy was held; renamed to $(Split-Path $aside -Leaf))"
        }
    }
    else {
        $verdicts['Runtime exe staged'] = 'PASS (already current)'
    }

    # The page's model: two usage lines added to a copy of the contract, and
    # nowhere else, come out as forms. --keep leaves the folder for the smoke.
    $PSNativeCommandUseErrorActionPreference = $false
    $proof = @(& (Join-Path (Get-Location) 'build\Release\uidef_command_panel_test.exe') --keep 2>&1 | ForEach-Object { "$_" })
    $proof | Out-File -Append -FilePath $runLog
    $verdicts['A verb added only to the contract'] = if ($LASTEXITCODE -eq 0 -and "$($proof[0])".StartsWith('PASS command panel:')) { 'PASS' } else { "FAIL ($($proof | Select-Object -Last 1))" }
    $PSNativeCommandUseErrorActionPreference = $true

    # The page itself, in the freshly built Workbench.
    $panelRoot = ($proof | Where-Object { $_ -like 'panel_root=*' }) -replace '^panel_root=', ''
    $panelVerb = ($proof | Where-Object { $_ -like 'panel_verb=*' }) -replace '^panel_verb=', ''
    if ($panelRoot) {
        $report = Join-Path $data "tmp\tupsiblings_page_$stamp.txt"
        $wb = Start-Process -FilePath (Join-Path (Get-Location) 'build\Release\arctictalk_workbench.exe') -PassThru -WindowStyle Hidden -ArgumentList @(
            '--data-root', "`"$panelRoot`"", '--panel-smoke', "`"$report`"", '--panel-verb', "`"$panelVerb`"")
        if (-not $wb.WaitForExit(60000)) { $wb.Kill(); $verdicts['TupTalk page'] = 'FAIL (no answer in 60 seconds; stopped)' }
        elseif (-not (Test-Path $report)) { $verdicts['TupTalk page'] = 'FAIL (the Workbench wrote no report)' }
        else {
            Get-Content $report | Out-File -Append -FilePath $runLog
            $bad = @(Select-String -Path $report -Pattern '^FAIL ' | Select-Object -Skip 1 | ForEach-Object { $_.Line })
            $verdicts['TupTalk page'] = if ((Get-Content $report -TotalCount 1).StartsWith('PASS ')) { 'PASS' } else { "FAIL ($($bad -join '; '))" }
        }
        # This script's own scratch: the test made it for this run.
        Remove-Item -LiteralPath (Split-Path $panelRoot -Parent) -Recurse -Force -ErrorAction SilentlyContinue
    }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'TUPVALIDATE', 'TUPEXPORT', 'TUPTALK', 'DESCRIBE_COMMAND', 'RELSEEK', 'CODE_PAGE_OUT') {
        $rel = "tmp\tupsiblings_$($spec.ToLower())_$stamp.log"
        .\datarun.ps1 -CommandLines "REGRESSION RUN $spec QUIET LOG $rel" *>&1 | Out-File -Append -FilePath $runLog
        if ((Get-Content $runLog -Raw) -match 'could NOT copy the freshly-built exe') { throw 'datarun ran an old exe (could NOT copy the freshly-built exe); close any dottalkpp and run again' }
        $log = Join-Path $data $rel
        $verdicts["Spec $spec"] = if (-not (Test-Path $log)) { 'FAIL (no spec log written; see the runs log)' }
            elseif (Select-String -Path $log -Pattern "${spec}: PASS" -Quiet) { 'PASS' }
            elseif (Select-String -Path $log -Pattern "${spec}: not graded" -Quiet) { 'NOT GRADED (ran; no validator)' }
            else { "FAIL (see $log)" }
    }

    Write-Host 'Running the curated suite...'
    .\datarun.ps1 -CommandLines "REGRESSION CURATED SUITE QUIET LOG $suiteLogRel" *>&1 | Out-File -Append -FilePath $runLog
    $suiteLog = Join-Path $data $suiteLogRel
    if (-not (Test-Path $suiteLog)) { throw 'the curated suite wrote no log; see the runs log' }
    $passed = (Select-String -Path $suiteLog -Pattern '^\s*passed\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $run = (Select-String -Path $suiteLog -Pattern '^\s*specs run\s*:\s*(\d+)' | Select-Object -Last 1).Matches.Groups[1].Value
    $verdicts['Curated suite'] = if (Select-String -Path $suiteLog -SimpleMatch 'VERDICT: PASS' -Quiet) { "PASS ($passed/$run)" } else { "FAIL ($passed/$run, see $suiteLog)" }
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
    Write-Host '==== DQ-0069 step 4, TupTalk page check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Page picture: $(Join-Path $data "tmp\tupsiblings_page_$stamp.png")"
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
