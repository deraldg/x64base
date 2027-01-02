# Windows check for the web page of a house app (DQ-0318): the JavaScript client for the
# SQL server (bindings\js) and the Next.js page (gui\web). Builds the scratch-server
# helper and the SQL server in the existing D:\code\ccode build (Release; waits for
# other builds), installs and builds the page, then runs both test sets. The live test
# serves a scratch copy of Cascade on ports of its own, opens every designed screen and
# table, and removes the copy. The house SQL
# server, its data and port 3020 are not touched, and the page is not left running.
# Needs Node.js 20.9 or later on PATH. npm downloads Next.js and React.
# Runs again after the lists got stripes to the bottom and a row selector (AIF-215, 2026-12-29).
# Runs again after PR 1018: on 2026-12-26 the live test deleted its scratch copy before it
# stopped the server that held a file in it, and waited for hours.
# Runs again after AIF-215 (2026-12-28): the page types SQL now, and the check used the
# x64base_sqld.exe of the last full build. It builds that server too.
# And again the same day: the scratch login's memory limit is 128 MB, not 512, because
# Grimwood reached its 2-second limit first and the check failed.
# And after the list of themes on the page (2026-12-29).
# And after the public rules (AIF-215 step 3): the page's tests start a second, public one,
# and need the SQL server's 3-second backstop. Neither is proven on Windows until this passes.
# And after AIF-215 step 2: the tests ask /api/sql, the address for programs, too.
# And once more: the test of 600 requests a minute counted on a faster computer.
# And after AIF-215's color themes: the page reads its colors from the table HOUSE_Themes.
# And after PRs 1192 to 1199 (2026-12-29): several apps on one page, lower lists of a view
# follow the picked row, and slow answers are kept on a public page.
# And after the Preferences window (2027-01-01): test\prefs.test.js.
# And after the region and the date format (2027-01-01): test\region_cases.txt, and prefs.test.js again.
# And after the shared words in seven languages (2027-01-01): prefs.test.js asks for the page in German.
# And after designed screens in seven languages (2027-01-01): the FoxPro form and Chinook.
# And after the boat company and the creamery in seven languages (2027-01-01): their screens, forms and menus.
# And after pseudo-SAP in seven languages (2027-01-01): a compiled screen takes the words when it opens.
# And after both Cascades in seven languages (2027-01-01): a text without a translation is a note, not a fault.
# And after the student app's own words (2027-01-01): prefs.test.js asks for its menu and captions in German.
# And after the time zones (2027-01-01): test\zone_cases.txt, and prefs.test.js asks for a list in three zones.
# And once more: the time zone test was skipped, because it needs dottalkpp.exe to make its table. The check builds it now.
# Fallback: revert the PR. It changes no engine code and no file format.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-WEBPAGE-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$tmp = Join-Path (Get-Location) 'dottalkpp\data\tmp'
$transcript = Join-Path $tmp "webpage_check_$stamp.log"
$runLog = Join-Path $tmp "webpage_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1
    if (-not (Test-Path 'gui\web\package-lock.json')) {
        throw 'The web page is not merged into development yet (gui\web is missing). Merge the PR on GitHub, then run this script again.'
    }
    $verdicts['Web page present'] = 'PASS'
    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })

    Write-Host 'Building the SQL server and the scratch-server helper (output in the runs log)...'
    Invoke-CheckBuild -BuildArgs @('--build', 'build', '--config', 'Release', '--target', 'sqld_test_host', 'x64base_sqld', 'dottalkpp') -RunLog $runLog -Verdicts $verdicts
    $env:SQLD_TEST_HOST = Join-Path (Get-Location) 'build\Release\sqld_test_host.exe'
    $env:X64BASE_SQLD   = Join-Path (Get-Location) 'build\Release\x64base_sqld.exe'
    $env:DOTTALKPP      = Join-Path (Get-Location) 'build\src\Release\dottalkpp.exe'   # makes the tests' own tables
    foreach ($exe in $env:SQLD_TEST_HOST, $env:X64BASE_SQLD, $env:DOTTALKPP) { if (-not (Test-Path $exe)) { throw "$exe is missing. Run .\build.ps1, then this script again." } }
    $env:PATH = (Join-Path (Get-Location) 'build\Release') + ';' + (Join-Path (Get-Location) 'build\vcpkg_installed\x64-windows\bin') + ';' + (Join-Path (Get-Location) 'dottalkpp\bin') + ';' + $env:PATH
    $env:NEXT_TELEMETRY_DISABLED = '1'

    $PSNativeCommandUseErrorActionPreference = $false
    "node $(node --version)" | Out-File -Append -FilePath $runLog
    $steps = @(
        @{ Name = 'JavaScript client tests'; In = 'bindings\js'; Run = @('node', '--test') },
        @{ Name = 'Page: npm ci';            In = 'gui\web';     Run = @('npm.cmd', 'ci', '--no-audit', '--no-fund') },
        @{ Name = 'Page: build';             In = 'gui\web';     Run = @('npm.cmd', 'run', 'build') },
        @{ Name = 'Page tests, with a server'; In = 'gui\web';   Run = @('node', '--test') }
    )
    foreach ($s in $steps) {
        Write-Host "$($s.Name)..."
        "==== $($s.Name)" | Out-File -Append -FilePath $runLog
        Push-Location $s.In
        # Not `$exe, $with = $s.Run`: one argument left over is a plain string, and @with
        # then passes it letter by letter. `node - - t e s t` waits for input forever.
        $exe = $s.Run[0]
        $with = @($s.Run | Select-Object -Skip 1)
        $out = @(& $exe @with 2>&1 | ForEach-Object { "$_" })
        $rc = $LASTEXITCODE
        Pop-Location
        $out | Out-File -Append -FilePath $runLog
        $skipped = $s.Name -like '*server' -and -not ($out -match 'skipped 0')
        $verdicts[$s.Name] = if ($rc -ne 0) { "FAIL (exit $rc; $($out | Where-Object { $_ -match 'not ok|error' } | Select-Object -First 1))" } elseif ($skipped) { "FAIL (skipped: $($out | Where-Object { $_ -match ' # ' } | Select-Object -First 1))" } else { 'PASS' }
        if ($rc -ne 0) { break }
    }
    # Cascade's own copy, which the house SQL server reads. Looked at, not changed.
    $copy = 'dottalkpp\data\systems\cascade_erp\app\data\dbf'
    $verdicts["Cascade's copy has its menu table"] = if (-not (Test-Path $copy)) { 'NOT CHECKED (no copy yet)' } elseif (Test-Path "$copy\CASCADE_App_Menu.dbf") { 'PASS' } else { 'MISSING (the next .\cascade_app.run.ps1 -Web adds it)' }
    $PSNativeCommandUseErrorActionPreference = $true
}
catch {
    $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
}
finally {
    Write-Host ''
    Write-Host '==== Web page check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-40} {1}' -f $k, $verdicts[$k]) }
    Write-Host 'To look at it: .\cascade_app.run.ps1 -Web'
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
