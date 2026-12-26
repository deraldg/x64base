# Windows check for the student app's keys: every table has a number as its
# primary key, the code people know is a unique key, and a unique code is locked
# once its row is saved. An ID that points to another table must exist there
# (HARD relations, checked in uidef_data_local_test). Owner "Add a number key" and "not allowing edits on
# unique keys", 2026-12-24 PT. Builds the three apps and their tests in the
# existing D:\code\ccode build (Release; waits for other builds), runs the tests,
# builds the twelve tables into a scratch copy under dottalkpp\data\tmp and asks
# them for a repeat, which must be refused. It starts no app, and does not touch
# the app's own copy or dbf\x64. An open app is left alone: it is then not
# rebuilt, and the summary says so. The form tests open small windows for a few
# seconds.
# Runs again after house_app compiled on Windows again (batch of 2026-12-26).
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-APPKEYS-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "appkeys_check_$stamp.log"
$runLog = Join-Path $tmp "appkeys_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'dottalkpp\data\systems\student_app\tables\student_app_tables.dts')) {
        throw 'The student app keys are not merged into development yet (no student_app\tables folder). Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Key code present'] = 'PASS'

    Write-Host 'Building the apps and their tests (output in the runs log)...'
    $tests = @('uidef_data_local_test', 'uidef_record_test', 'uidef_form_test', 'uidef_app_test')
    $targets = @('dottalkpp', 'house_app_check') + $tests   # the launchers need the checker, also when an app is open
    $built = @()
    foreach ($app in 'cascade_app', 'house_app', 'foxpro_app') {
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

    # The table definitions against the LabTalk house schema. No build needed.
    $python = @('.\.venv312\Scripts\python.exe', 'python') | Where-Object { Get-Command $_ -ErrorAction SilentlyContinue } | Select-Object -First 1
    if (-not $python) { $verdicts['student_app_tables_test'] = 'FAIL (no Python found)' }
    else {
        $out = @(& $python -B gui\uidef\student_app_tables_test.py 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        $out | Out-File -Append -FilePath $runLog
        $verdicts['student_app_tables_test'] = if ($rc -eq 0) { 'PASS' } else { "FAIL (exit $rc; $($out | Where-Object { $_ -like 'FAIL *' } | Select-Object -First 1))" }
    }

    # The launcher's own steps, on a scratch copy.
    Enter-CheckData -Verdicts $verdicts
    $copy = Join-Path $tmp "appkeys_$stamp"
    $dbf = Join-Path $copy 'dbf'
    New-Item -ItemType Directory -Path $dbf, (Join-Path $copy 'schemas') -Force | Out-Null
    $paths = @("SET PATH DBF $dbf", "SET PATH INDEXES $dbf", "SET PATH LMDB $copy", "SET PATH TMP $dbf")
    $out = @(.\datarun.ps1 -CommandLines ($paths + 'DOTSCRIPT systems/student_app/tables/student_app_tables.dts') *>&1 | ForEach-Object { "$_" })
    $out | Out-File -Append -FilePath $runLog
    $loaded = @($out | Where-Object { $_ -match 'IMPORT: OK' }).Count
    $verdicts['Twelve tables built and filled'] = if ($loaded -eq 12) { 'PASS' } else { "FAIL ($loaded of 12)" }
    $verdicts['The links are beside the tables'] = if (@(Get-ChildItem -LiteralPath $dbf -Filter '*.ddl.json' | Select-String -SimpleMatch '"HARD"' -List).Count -eq 9) { 'PASS' } else { 'FAIL (see the runs log)' }
    $ask = $paths + @('USE COURSES NOINDEX',
        "SQLSEL INSERT INTO COURSES (CID, TITLE) VALUES ('MATH160', 'Repeat')",
        "SQLSEL INSERT INTO COURSES (CID, TITLE) VALUES ('MATH999', 'New')",
        "SQLSEL SELECT CRS_NO, CID FROM COURSES WHERE CID = 'MATH999'")
    $out = @(.\datarun.ps1 -CommandLines $ask *>&1 | ForEach-Object { "$_" })
    $out | Out-File -Append -FilePath $runLog
    $verdicts['A repeated course code is refused'] = if ($out -match 'would repeat unique key UK_COURSES') { 'PASS' } else { 'FAIL (see the runs log)' }
    $verdicts['A new course gets the next number'] = if ($out -match '^\s*113\s*\|\s*MATH999') { 'PASS' } else { 'FAIL (see the runs log)' }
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
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
    Write-Host ''
    Write-Host '==== Student app keys check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host 'To look at it: .\house_app.run.ps1 students'
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
