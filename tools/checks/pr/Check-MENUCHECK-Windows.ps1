# Windows check for the GUI app harness, step 2: the menu checker and the fixed
# screen ids. Owner "yes" 2026-12-24 PT. Builds the Cascade app (which brings
# the checker) and its menu test in the existing D:\code\ccode build (Release;
# waits for other builds), runs the test, and checks the shipped menu table and
# a scratch copy cut short under %TEMP%, which must be refused. An open Cascade
# app is left alone: it is then not rebuilt, and the summary says so. Your data
# is not touched. The test opens small windows for a few seconds.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-MENUCHECK-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "menucheck_check_$stamp.log"
$runLog = Join-Path $tmp "menucheck_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Select-String -Path 'gui\uidef\CMakeLists.txt' -Pattern 'house_app_check' -Quiet)) {
        throw 'The menu checker is not merged into development yet (gui\uidef\CMakeLists.txt has no house_app_check). Merge its PR on GitHub, then run this script again.'
    }
    $verdicts['Menu checker present'] = 'PASS'

    Write-Host 'Building the Cascade app and its tests (output in the runs log)...'
    $tests = @('uidef_menu_test')
    $targets = $tests
    if (Get-Process cascade_app -ErrorAction SilentlyContinue) {
        $verdicts['Cascade app rebuilt'] = 'NOT DONE (the app is open; close it and run .\build.ps1 -Target cascade_app, or this script again)'
    }
    else { $targets = @('cascade_app') + $tests }
    $targets += 'house_app_check'
    $buildArgs = @('--build', 'build', '--config', 'Release', '--target') + $targets
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
    if ($targets -contains 'cascade_app') { $verdicts['Cascade app rebuilt'] = 'PASS' }

    # A test's exit code is its verdict; 77 means it had no display to draw on.
    $PSNativeCommandUseErrorActionPreference = $false
    foreach ($t in $tests) {
        $exe = Join-Path (Get-Location) "build\Release\$t.exe"
        if (-not (Test-Path $exe)) { $verdicts[$t] = "FAIL ($exe is missing)"; continue }
        "==== $t" | Out-File -Append -FilePath $runLog
        $out = @(& $exe 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | Out-File -Append -FilePath $runLog
        $bad = @($out | Where-Object { $_ -like 'FAIL *' })
        $verdicts[$t] = if ($rc -eq 0) { 'PASS' } elseif ($rc -eq 77) { 'SKIPPED (no display)' } else { "FAIL (exit $rc; $($bad | Select-Object -First 1))" }
    }

    $check = Get-ChildItem -Path 'build' -Recurse -File -Filter 'house_app_check.exe' | Where-Object { $_.FullName -like '*\Release\*' } | Select-Object -First 1
    if (-not $check) { $verdicts['Menu checker'] = 'FAIL (house_app_check.exe is missing)' }
    else {
        $menu = Join-Path (Get-Location) 'dottalkpp\data\systems\cascade_erp\app\menu\CASCADE_App_Menu.dbf'
        $row = @('dottalkpp\data\apps\HOUSE_Apps.dbf', 'cascade', '--data', 'dottalkpp\data')
        $said = @(& $check.FullName @row 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $said | Out-File -Append -FilePath $runLog
        $verdicts['Shipped menu table has nothing to fix'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($said | Where-Object { $_ -like 'FIX *' } | Select-Object -First 1))" }
        $cutDir = Join-Path $env:TEMP "menucheck_$stamp"
        New-Item -ItemType Directory -Path $cutDir | Out-Null
        $cut = Join-Path $cutDir 'CASCADE_App_Menu.dbf'
        [IO.File]::WriteAllBytes($cut, [byte[]]([IO.File]::ReadAllBytes($menu)[0..199]))
        $said = @(& $check.FullName @row --copy $cutDir 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $said | Out-File -Append -FilePath $runLog
        Remove-Item -LiteralPath $cutDir -Recurse
        $verdicts['A damaged menu table is refused'] = if ($rc -eq 2) { 'PASS' } else { "FAIL (exit $rc)" }
    }
    $PSNativeCommandUseErrorActionPreference = $true
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    Write-Host ''
    Write-Host '==== Cascade menu checker check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host 'To look at it: .\cascade_app.run.ps1 -CheckMenu'
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
