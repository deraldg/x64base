# Windows check for the GUI app harness, step 3: a whole app as one row, and the
# student app. Owner "yes" 2026-12-24 PT. Builds house_app (the student app),
# house_app_check and the Cascade app in the existing D:\code\ccode build
# (Release; waits for other builds), runs the tests, checks both shipped rows,
# and lists the apps through the launcher. It starts neither app. An open app is
# left alone: it is then not rebuilt, and the summary says so. Your data is not
# touched. The menu test opens small windows for a few seconds.
# Runs again after the lists got stripes to the bottom and a row selector (AIF-215, 2026-12-29).
# Runs again after house_app compiled on Windows again (batch of 2026-12-26).
# And after the column Theme (AIF-215, 2026-12-29): the launchers need the new house_app_check.
# The desktop apps read their colors from HOUSE_Themes too (2026-12-29): sap_app and uidef_grid_test are built as well.
# And after View, Colors (2026-12-29): uidef_menu_test covers it, with a settings file of its own.
# Runs again after PRs 1192 to 1199 (2026-12-29): the menu test that failed on Windows is fixed,
# Chinook is an app, the pseudo-SAP app's screens are rows, and both companies' tables of
# screens are made again. It checks every app's row now, and those apps' lists.
# And after Cascade V2, every module with stubs, became a row (2026-12-31).
# And after the columns Language, Region and Time_Zone (2027-01-01): the checker asks Windows for its time zones.
# And after the Preferences window (2027-01-01): uidef_menu_test compares it with View, Colors and the text size keys.
# And after the region and the date format (2027-01-01): uidef_app_test answers the web page's cases, and wxUILocale is new here.
# And after the shared words in seven languages (2027-01-01): uidef_menu_test opens Preferences in French.
# And after designed screens in seven languages (2027-01-01): the FoxPro form and Chinook.
# And after the boat company and the creamery in seven languages (2027-01-01): their screens, forms and menus.
# And after pseudo-SAP in seven languages (2027-01-01): a compiled screen takes the words when it opens.
# And after both Cascades in seven languages (2027-01-01): a text without a translation is a note, not a fault.
# And after the student app's own words (2027-01-01): its check names any text with no translation.
# And after menu items and buttons that run a Dot function (2027-01-01): house_app must build; uidef_dot_test is not run here.
# And after the time zones (2027-01-01): uidef_app_test and uidef_menu_test ask Windows for its zones and their clock changes.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-APPROW-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "approw_check_$stamp.log"
$runLog = Join-Path $tmp "approw_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Select-String -Path 'gui\uidef\CMakeLists.txt' -Pattern 'add_executable\(house_app ' -Quiet)) {
        throw 'The app rows are not merged into development yet (gui\uidef\CMakeLists.txt has no house_app). Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['App row code present'] = 'PASS'

    Write-Host 'Building the apps and their tests (output in the runs log)...'
    $tests = @('uidef_app_test', 'uidef_menu_test', 'uidef_grid_test', 'uidef_screen_test_sap')
    $targets = @('house_app_check') + $tests   # the launchers need the checker, also when an app is open
    $built = @()
    foreach ($app in 'cascade_app', 'house_app', 'sap_app') {
        if (Get-Process $app -ErrorAction SilentlyContinue) {
            $verdicts["$app rebuilt"] = "NOT DONE (it is open; close it and run .\build.ps1 -Target $app, or this script again)"
        }
        else { $targets += $app; $built += $app }
    }
    $buildArgs = @('--build', 'build', '--config', 'Release', '--target') + $targets
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
    foreach ($app in $built) { $verdicts["$app rebuilt"] = 'PASS' }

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

    $apps = 'cascade', 'cascade2', 'sap', 'students', 'foxpro', 'boats', 'creamery', 'chinook'
    $check = Get-ChildItem -Path 'build' -Recurse -File -Filter 'house_app_check.exe' | Where-Object { $_.FullName -like '*\Release\*' } | Select-Object -First 1
    if (-not $check) { $verdicts['House app checker'] = 'FAIL (house_app_check.exe is missing)' }
    else {
        foreach ($app in $apps) {
            $said = @(& $check.FullName 'dottalkpp\data\apps\HOUSE_Apps.dbf' $app --data 'dottalkpp\data' 2>&1 | ForEach-Object { "$_" })
            $rc = $LASTEXITCODE
            $said | Out-File -Append -FilePath $runLog
            $verdicts["Row $app has nothing to fix"] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($said | Where-Object { $_ -like 'FIX *' } | Select-Object -First 1))" }
        }
        $said = @(& pwsh -NoProfile -File .\house_app.run.ps1 2>&1 | ForEach-Object { "$_" })
        $said | Out-File -Append -FilePath $runLog
        $gone = @($apps | Where-Object { -not ($said -match "\b$_ ") })
        $verdicts['The launcher lists every app'] = if (-not $gone) { 'PASS' } else { "FAIL (not $($gone -join ', '); $($said | Select-Object -First 1))" }
    }
    # The generated files of these three apps are up to date, and their reports add up in SQLite.
    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    foreach ($t in 's4style_app_test', 'orf_app_test', 'ltc_app_test') {
        "==== $t" | Out-File -Append -FilePath $runLog
        $said = @(& $py12 -B ".\gui\uidef\$t.py" 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $said | Out-File -Append -FilePath $runLog
        $verdicts[$t] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($said | Where-Object { $_ -match 'FAIL|Error' } | Select-Object -First 1))" }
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
    Write-Host '==== App row check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host 'To look at it: .\house_app.run.ps1 students'
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
