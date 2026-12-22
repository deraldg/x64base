# Windows check for DQ-0242: a Visual FoxPro Blob field reads as the bytes in the
# .fpt, and nothing can write over its pointer. Builds dottalkpp in the existing
# D:\code\ccode build (Release), stages the fresh exe, reads a real FoxPro picture
# table when the machine has one, runs the BLOB and memo specs, then the curated
# suite.
# No timing is taken. Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-VFPBLOB-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\vfpblob_check_$stamp.log"
$suiteLogRel = "tmp\vfpblob_suite_$stamp.log"
$runLog = Join-Path $data "tmp\vfpblob_runs_$stamp.log"
$py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 5eeb0396c8f7 HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) {
        throw 'The DQ-0242 PR is not merged into development yet (commit 5eeb0396c8f7 is missing). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0242 PR present'] = 'PASS'

    Write-Host 'Building dottalkpp (output in the runs log)...'
    # dottalkpp depends on arctictalk_workbench, and with DOTTALK_STAGE_WORKBENCH
    # ON its post-build step copies the Workbench into dottalkpp\bin. If a
    # Workbench is running from there (another thread's test), that copy fails
    # and the build stops before dottalkpp. The Workbench exe itself is built,
    # so a second build finds it up to date, skips the copy and goes on.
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

    # The real Visual FoxPro pictures, when this machine has them (read only,
    # never published): every Blob must read as a JPEG of the stored size.
    $cats = @(Get-ChildItem -LiteralPath (Join-Path (Get-Location) 'xbasepp_datasets') -Recurse -Filter 'categories.dbf' -File -ErrorAction SilentlyContinue)
    if ($cats.Count -eq 0) { $verdicts['FoxPro Blob pictures'] = 'SKIPPED (xbasepp_datasets is not on this machine)' }
    else {
        $dir = $cats[0].DirectoryName -replace '\\', '/'
        $before = (Get-FileHash -LiteralPath $cats[0].FullName).Hash
        $jpg = Join-Path $data "tmp\vfpblob_$stamp.jpg"
        $out = .\datarun.ps1 -CommandLines "SET PATH DBF $dir", 'USE categories NOINDEX', 'GO 1', 'DISPLAY', "COPY MEMO PICTURE TO tmp/vfpblob_$stamp.jpg", 'REPLACE PICTURE WITH "x"', 'USE' *>&1
        $out | Out-File -Append -FilePath $runLog
        $text = ($out | ForEach-Object { "$_" }) -join "`n"
        $head = if (Test-Path $jpg) { ([System.IO.File]::ReadAllBytes($jpg)[0..2] | ForEach-Object { $_.ToString('X2') }) -join '' } else { 'no file' }
        $same = $before -eq (Get-FileHash -LiteralPath $cats[0].FullName).Hash
        $verdicts['FoxPro Blob pictures'] = if ($text -match 'PICTURE = <blob 10151 bytes>' -and $head -eq 'FFD8FF' -and $same) { 'PASS (10151 bytes, a JPEG; the table is unchanged)' } else { "FAIL (first bytes $head, table unchanged: $same; see the runs log)" }
    }

    # Specs through REGRESSION's own log option; a missing log is a FAIL.
    foreach ($spec in 'VFP_BLOB_READ', 'BINARY_MEMO_LABEL', 'BLOB_B2B', 'BLOB_B3', 'EXPORTMEMO', 'LEGACY_MEMO_NO_DTX') {
        $rel = "tmp\vfpblob_$($spec.ToLower())_$stamp.log"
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
    Write-Host '==== FoxPro Blob fields read from the .fpt (DQ-0242) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-38} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Suite log: $(Join-Path $data $suiteLogRel)"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
