# Site gateway streaming + start-ai.ps1 -Status (DQ-0204) -- Windows check on Grimwood.
# The PR makes the :3000 gateway stream proxied pages, forward every request
# header but hop-by-hop ones and Host (RSC / Next-Router-* navigation), and answer
# a small HTML 504 (hung upstream) or 502 (refused) page; start-ai.ps1 gains a
# read-only -Status switch. This proves under Windows: the gateway unit tests
# (fake upstream), the -Status parse check, and the live -Status verdict.
# It restarts nothing. -Status only GETs /robots.txt on :3000 and :3002, and its
# verdict is recorded as INFO, because an unattended run may find the site down.
# Run (after merging the PR; the merge-check runner does this by itself):
#   pwsh -NoProfile -File D:\code\ccode\tools\checks\pr\Check-SiteGateway-Windows.ps1
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
Set-Location D:\code\ccode
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$data = Join-Path (Get-Location) 'dottalkpp\data'
$transcript = Join-Path $data "tmp\sitegw_check_$stamp.log"
$runLog = Join-Path $data "tmp\sitegw_runs_$stamp.log"
Start-Transcript -Path $transcript | Out-Null
$verdicts = [ordered]@{}

try {
    .\Sync-Development.ps1
    git log --oneline -1
    $PSNativeCommandUseErrorActionPreference = $false
    git merge-base --is-ancestor 76d7aebbd HEAD
    $merged = ($LASTEXITCODE -eq 0)
    $PSNativeCommandUseErrorActionPreference = $true
    if (-not $merged) { throw 'The site gateway PR is not merged into development yet (commit 76d7aebbd is missing). Merge it, then run this script again.' }
    $verdicts['Gateway PR present'] = 'PASS'

    $py12 = Join-Path (Get-Location) '.venv312\Scripts\python.exe'
    if (-not (Test-Path $py12)) { throw "python not found: $py12" }

    Write-Host 'Gateway unit tests (fake upstream; output in the runs log)...'
    $PSNativeCommandUseErrorActionPreference = $false
    $out = & $py12 -m unittest tools.reports.tests.test_serve_dynamic_reports -v 2>&1
    $rc = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $out | Out-File -Append -FilePath $runLog
    $ran = ($out | Select-String -Pattern '^Ran (\d+) tests' | Select-Object -Last 1)
    $n = if ($ran) { $ran.Matches[0].Groups[1].Value } else { '?' }
    $verdicts['Gateway unit tests'] = if ($rc -eq 0 -and ($out | Select-String -Pattern '^OK' -Quiet)) { "PASS ($n tests)" }
        else { "FAIL (exit $rc; see the runs log)" }
    foreach ($t in 'test_streamed_body_arrives_intact', 'test_content_length_passes_through',
                   'test_next_navigation_headers_are_forwarded',
                   'test_hung_upstream_gives_504_page_within_timeout', 'test_refused_upstream_gives_502_page') {
        $hit = $out | Select-String -Pattern ("^" + [regex]::Escape($t) + " .*\.\.\. (ok|FAIL|ERROR)") | Select-Object -Last 1
        $verdicts["  $t"] = if (-not $hit) { 'FAIL (not seen in the output)' }
            elseif ($hit.Matches[0].Groups[1].Value -eq 'ok') { 'PASS' } else { 'FAIL' }
    }

    Write-Host 'start-ai.ps1 parse check...'
    $errs = $null
    [void][System.Management.Automation.Language.Parser]::ParseFile((Join-Path (Get-Location) 'start-ai.ps1'), [ref]$null, [ref]$errs)
    $verdicts['start-ai.ps1 parses'] = if (@($errs).Count -eq 0) { 'PASS' } else { "FAIL ($(@($errs).Count): $(@($errs)[0].Message))" }
    $verdicts['start-ai.ps1 has -Status'] = if (Select-String -Path .\start-ai.ps1 -SimpleMatch '[switch]$Status' -Quiet) { 'PASS' } else { 'FAIL' }

    Write-Host 'start-ai.ps1 -Status (read-only: two GETs of /robots.txt, starts nothing)...'
    $PSNativeCommandUseErrorActionPreference = $false
    $st = & pwsh -NoProfile -File .\start-ai.ps1 -Status 2>&1
    $src = $LASTEXITCODE
    $PSNativeCommandUseErrorActionPreference = $true
    $st | Out-File -Append -FilePath $runLog
    $st | ForEach-Object { Write-Host ('  ' + $_) }
    $sum = $st | Select-String -Pattern '^(site|gateway) ' | Select-Object -Last 1
    $verdicts['-Status ran and summarized'] = if ($sum -and ($src -eq 0 -or $src -eq 6)) { 'PASS' } else { "FAIL (exit $src; no summary line)" }
    $verdicts['  live site verdict'] = if ($sum) { "INFO ($($sum.Line.Trim()); exit $src)" } else { 'INFO (none)' }
}
catch {
    $verdicts['Script stopped'] = 'FAIL: ' + $_.Exception.Message
}
finally {
    Write-Host ''
    Write-Host '==== Site gateway (DQ-0204) check summary ===='
    foreach ($k in $verdicts.Keys) { Write-Host ('{0,-52} {1}' -f $k, $verdicts[$k]) }
    Write-Host "Full log: $transcript"
    Write-Host "Runs log: $runLog"
    Stop-Transcript | Out-Null
}
