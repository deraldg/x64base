# Windows check for the pseudo-SAP ERP app (AIF-120). Owner "can you create a
# working prototype like students and cascades using our work and pseudo-sap",
# 2026-12-24 PT. Builds sap_app, house_app_check, dottalkpp and the Cascade app
# (its page layout moved to a shared file) in the existing D:\code\ccode build
# (Release; waits for other builds), runs the tests, checks the shipped rows, and
# lists the apps through the launcher. It starts no app. An open app is left
# alone: it is then not rebuilt, and the summary says so. Your data is not touched.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SAPAPP-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "sapapp_check_$stamp.log"
$runLog = Join-Path $tmp "sapapp_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Select-String -Path 'gui\uidef\CMakeLists.txt' -Pattern 'add_executable\(sap_app ' -Quiet)) {
        throw 'The pseudo-SAP app is not merged into development yet (gui\uidef\CMakeLists.txt has no sap_app). Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Pseudo-SAP app code present'] = 'PASS'

    Write-Host 'Building the apps and their tests (output in the runs log)...'
    $tests = @('uidef_app_test', 'uidef_menu_test')
    $targets = @('dottalkpp', 'house_app_check') + $tests   # the launchers need the checker, also when an app is open
    $built = @()
    foreach ($app in 'sap_app', 'cascade_app') {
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

    $py12 = '.\.venv312\Scripts\python.exe'
    $said = @(& $py12 -B .\gui\uidef\s4style_app_test.py 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    $said | Out-File -Append -FilePath $runLog
    $verdicts['Tables, links and reports (SQLite)'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($said | Where-Object { $_ -like 'FAIL *' } | Select-Object -First 1))" }

    $check = Get-ChildItem -Path 'build' -Recurse -File -Filter 'house_app_check.exe' | Where-Object { $_.FullName -like '*\Release\*' } | Select-Object -First 1
    if (-not $check) { $verdicts['House app checker'] = 'FAIL (house_app_check.exe is missing)' }
    else {
        foreach ($app in 'sap', 'cascade', 'students', 'foxpro') {
            $said = @(& $check.FullName 'dottalkpp\data\apps\HOUSE_Apps.dbf' $app --data 'dottalkpp\data' 2>&1 | ForEach-Object { "$_" })
            $rc = $LASTEXITCODE
            $said | Out-File -Append -FilePath $runLog
            $verdicts["Row $app has nothing to fix"] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($said | Where-Object { $_ -like 'FIX *' } | Select-Object -First 1))" }
        }
        $said = @(& pwsh -NoProfile -File .\house_app.run.ps1 2>&1 | ForEach-Object { "$_" })
        $said | Out-File -Append -FilePath $runLog
        $verdicts['The launcher lists the app'] = if ($said -match 'sap ') { 'PASS' } else { "FAIL ($($said | Select-Object -First 1))" }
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
    Write-Host '==== Pseudo-SAP app check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host 'To look at it: .\house_app.run.ps1 sap'
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
