# Windows check for DQ-0226: the conch build:ccode (the build folder
# D:\code\ccode\build). Invoke-CheckBuild in CheckWait.ps1 now takes it around
# cmake, so checks queue for the folder instead of only polling for MSBuild.
# This check dogfoods it: it builds conch_lease_smoke THROUGH Invoke-CheckBuild
# in D:\code\ccode\build, runs the smoke (fake clock, throwaway store; safe
# while the daemon serves), and asks the live daemon about build:ccode.
# Until dottalk_bbsd is rebuilt and restarted, the live daemon does not know
# the key: the build then runs on the process wait alone, and this check says
# so as a WARN, not a FAIL. Fallback: revert the PR.
# The merge-check runner (task "x64base Merge Checks") runs it by itself after
# the merge and posts the verdict on board.worklog. By hand:
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-BUILDLEASE-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\buildlease_check_$stamp.log"
$runLog = Join-Path $data "tmp\buildlease_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    & (Join-Path (Get-Location) 'tools\git\Sync-Development.ps1')
    git log --oneline -1

    $cw = Join-Path (Get-Location) 'tools\checks\pr\CheckWait.ps1'
    if (-not (Select-String -LiteralPath $cw -SimpleMatch 'Enter-CheckBuildConch' -Quiet)) {
        throw 'The DQ-0226 build lease PR is not merged into development yet (CheckWait.ps1 has no Enter-CheckBuildConch). Merge it on GitHub, then run this script again.'
    }
    $verdicts['DQ-0226 PR present'] = 'PASS'

    . $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { $cw })

    Write-Host 'Building conch_lease_smoke through Invoke-CheckBuild (output in the runs log)...'
    $buildArgs = @('--build', 'build', '--target', 'conch_lease_smoke', '--config', 'Release')
    Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
    $bf = "$($verdicts['Build folder'])"
    $verdicts['Build folder'] = if ($bf -match '^(FREE|WAITED)') { "PASS $bf" } else { "WARN $bf" }
    if ($global:X64ConchState) {
        $verdicts['Lease released after the build'] = "FAIL (still holding $($global:X64ConchState.Key))"
    } else {
        $verdicts['Lease released after the build'] = 'PASS'
    }

    $exe = Get-ChildItem -LiteralPath (Join-Path (Get-Location) 'build') -Filter 'conch_lease_smoke.exe' -Recurse -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $exe) { throw 'conch_lease_smoke.exe was not found under build\ after the build' }
    $PSNativeCommandUseErrorActionPreference = $false
    $out = & $exe.FullName 2>&1 | Out-String
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $out | Out-File -Append -FilePath $runLog
    $tally = ([regex]::Match($out, 'CONCH-LEASE: (\d+/\d+) checks passed')).Groups[1].Value
    if ($rc -eq 0 -and $out -match 'CONCH-LEASE: PASS') {
        $verdicts['conch_lease_smoke'] = "PASS ($tally)"
    } else {
        $bad = @($out -split "`r?`n" | Where-Object { $_ -match '\bFAIL\b' } | Select-Object -First 4) -join ' / '
        $verdicts['conch_lease_smoke'] = "FAIL ($tally, exit $rc): $($bad.Substring(0, [Math]::Min(300, $bad.Length)))"
    }

    # The live daemon: does it know build:ccode yet?
    try {
        $cred = Get-ConchCredential
        $r = Invoke-ConchLine -Line 'STATUS build:ccode' -Cred $cred -TimeoutMs 5000
        $line = if ($r.Error) { $r.Error } elseif ($r.Lines.Count -gt 1) { $r.Lines[1] } elseif ($r.Lines.Count) { $r.Lines[0] } else { 'empty reply' }
        $verdicts['Live daemon knows build:ccode'] = if (-not $r.Error -and $r.Lines.Count -gt 1 -and $r.Lines[1] -like 'build:ccode *') { "PASS ($line)" }
            else { "WARN ($line): rebuild dottalk_bbsd and restart it (elevated) to turn the lease on" }
    }
    catch {
        $verdicts['Live daemon knows build:ccode'] = "WARN (daemon not reached: $($_.Exception.Message))"
    }
}
catch {
    $verdicts['Script stopped'] = $_.Exception.Message
    if (Test-Path $runLog) {
        $errs = Select-String -Path $runLog -Pattern 'error (C|LNK|MSB)\d{4}' | Select-Object -Last 8
        foreach ($e in $errs) { $t = $e.Line.Trim(); Write-Host ('  ' + $t.Substring(0, [Math]::Min(200, $t.Length))) }
    }
}
finally {
    if (Get-Command Exit-CheckBuildConch -ErrorAction SilentlyContinue) { Exit-CheckBuildConch }
    Write-Host ''
    Write-Host '==== Conch build lease DQ-0226 check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-34} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Build + run log: $runLog"
    Stop-Transcript | Out-Null
}
