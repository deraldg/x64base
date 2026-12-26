# Windows check for AIF-201 D5 (wx): the default form and the Cascade app's
# Tables menu, with editing in the form. Owner go 2026-12-24 PT ("yes and yes",
# "begin"; then "yes add editing"). Builds the
# house apps (cascade_app, house_app, foxpro_app) and the tests of the forms,
# the row colors, the dates, Commit edits and Roll back being grey when nothing
# has changed (owner 2026-12-25 PT), and the data layer in the existing D:\code\ccode
# build (Release; waits for other builds) and runs the tests. An open
# app is left alone: it is then not rebuilt, and the summary says so.
# The server test uses the x64base_sqld and dottalkpp already in the build, on a
# scratch copy under %TEMP% that it removes; your data and server are not used.
# Two tests open small windows for a few seconds.
# Runs again after house_app compiled on Windows again (batch of 2026-12-26).
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-DEFAULTFORM-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "defaultform_check_$stamp.log"
$runLog = Join-Path $tmp "defaultform_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Select-String -Path 'gui\uidef\uidef_record.cpp' -Pattern 'mark_editable' -Quiet)) {
        throw 'Editing in the default form is not merged into development yet (gui\uidef\uidef_record.cpp has no mark_editable). Merge its PR on GitHub, then run this script again.'
    }
    $verdicts['Default form with editing present'] = 'PASS'
    if (-not (Select-String -Path 'gui\uidef\uidef_grid.cpp' -Pattern 'band_colour' -Quiet)) {
        throw 'The row colors are not merged into development yet (gui\uidef\uidef_grid.cpp has no band_colour). Merge their PR on GitHub, then run this script again.'
    }
    $verdicts['Row colors present'] = 'PASS'
    if (-not (Test-Path 'gui\uidef\uidef_date_text.hpp')) {
        throw 'Whole labels and readable dates are not merged into development yet (there is no gui\uidef\uidef_date_text.hpp). Merge their PR on GitHub, then run this script again.'
    }
    $verdicts['Labels and dates present'] = 'PASS'

    Write-Host 'Building the house apps and their tests (output in the runs log)...'
    $tests = @('uidef_form_test', 'uidef_grid_test', 'uidef_record_test', 'uidef_data_local_test', 'uidef_provider_test', 'uidef_two_client_test')
    # The house apps draw their forms with the same code. An open one is left alone.
    $apps = @()
    foreach ($app in 'cascade_app', 'house_app', 'foxpro_app') {
        if (Get-Process $app -ErrorAction SilentlyContinue) {
            $verdicts["$app rebuilt"] = "NOT DONE (the app is open; close it and run .\build.ps1 -Target $app, or this script again)"
        }
        else { $apps += $app }
    }
    $targets = $apps + $tests
    $buildArgs = @('--build', 'build', '--config', 'Release', '--target') + $targets
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
    foreach ($app in $apps) { $verdicts["$app rebuilt"] = 'PASS' }

    # A test's exit code is its verdict; 77 means it had no display to draw on.
    $PSNativeCommandUseErrorActionPreference = $false
    foreach ($t in $tests) {
        $exe = Join-Path (Get-Location) "build\Release\$t.exe"
        if (-not (Test-Path $exe)) { $verdicts[$t] = "FAIL ($exe is missing)"; continue }
        $more = @()
        if ($t -eq 'uidef_two_client_test') {
            $more = @((Join-Path (Get-Location) 'build\Release\x64base_sqld.exe'), (Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'))
            $gone = @($more | Where-Object { -not (Test-Path $_) })
            if ($gone.Count) { $verdicts[$t] = "NOT RUN (not built: $($gone -join ', '))"; continue }
        }
        "==== $t" | Out-File -Append -FilePath $runLog
        $out = @(& $exe @more 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | Out-File -Append -FilePath $runLog
        $bad = @($out | Where-Object { $_ -like 'FAIL *' })
        $verdicts[$t] = if ($rc -eq 0) { 'PASS' } elseif ($rc -eq 77) { 'SKIPPED (no display)' } else { "FAIL (exit $rc; $($bad | Select-Object -First 1))" }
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
    Write-Host '==== Default form (Tables menu, editing) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host 'To look at it: .\house_app.run.ps1 students, then College, Enrollments'
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
