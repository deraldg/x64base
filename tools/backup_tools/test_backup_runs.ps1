# @dottalk.file v1
# subsystem: backup
# layer: test
# owns: tests of backup_runs.psm1: whole runs, pruning, catch-up, shrunken data, deleting past a link
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/backup_tools/test_backup_runs.ps1
# invoked_by: tools/checks/pr/Check-SAFEBACKUP-Windows.ps1, manual
# Works in a new folder of its own under the temp folder and touches no real backup.
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'backup_runs.psm1') -Force
$script:bad = 0
function Check([string]$What, $Got, $Want) {
    $ok = "$Got" -eq "$Want"
    if (-not $ok) { $script:bad++ }
    Write-Host ("{0}  {1}{2}" -f $(if ($ok) { 'PASS' } else { 'FAIL' }), $What, $(if ($ok) { '' } else { " -- got '$Got', want '$Want'" }))
}
$work = Join-Path ([IO.Path]::GetTempPath()) ('x64runs-' + [guid]::NewGuid().ToString('N'))
$root = Join-Path $work 'runs'
New-Item -ItemType Directory -Path $root | Out-Null

function New-Run([string]$Stamp, [int]$DataBytes = 1000, [switch]$CutOff, [string]$Suspect = '') {
    $d = New-Item -ItemType Directory -Path (Join-Path $root $Stamp)
    [IO.File]::WriteAllBytes((Join-Path $d 'data.zip'), [byte[]]::new($DataBytes))
    [IO.File]::WriteAllBytes((Join-Path $d 'git-ccode.bundle'), [byte[]]::new(10))
    if ($CutOff) { return }
    $m = @{ stamp = $Stamp; data_suspect = $Suspect; artifacts = @(@{ name = 'data.zip'; bytes = $DataBytes }, @{ name = 'git-ccode.bundle'; bytes = 10 }) }
    $m | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $d 'MANIFEST.json')
}
function Names($Runs) { (@($Runs) | Where-Object { $_ } | ForEach-Object { $_.Name.Substring(0, 8) } | Sort-Object) -join ' ' }

try {
    # The real case: whole through Dec 25, cut off on the 26th and 27th, whole again after.
    foreach ($d in 18..25) { New-Run "202612$d-210000" }
    New-Run '20261226-210000' -CutOff
    New-Run '20261227-210000' -CutOff
    foreach ($d in '20261228', '20261229', '20261230', '20261231', '20270101', '20270102') { New-Run "$d-210000" }
    $runs = Get-BackupRuns $root
    Check 'a run with no manifest is not whole' (Names ($runs | Where-Object { -not $_.Complete })) '20261226 20261227'
    $gone = Select-PrunableRuns $runs 7 4 ([datetime]'2027-01-02T21:30:00')
    Check 'Jan 2: Dec 25 is kept, cut-off runs take no place' (Names $gone) '20261218 20261219 20261221 20261222 20261223 20261226'
    $gone = Select-PrunableRuns $runs 7 4 ([datetime]'2027-01-06T21:30:00')
    Check 'cut-off runs go once they are a week old' (Names $gone) '20261218 20261219 20261221 20261222 20261223 20261226 20261227'
    $gone = Select-PrunableRuns $runs 3 0 ([datetime]'2027-01-02T21:30:00')
    Check 'the E: card keeps the newest three whole runs' (Names ($runs | Where-Object { $gone.Name -notcontains $_.Name })) '20261231 20270101 20270102'
    $only = @($runs | Where-Object { -not $_.Complete })
    Check 'cut-off runs stay when there is no whole run' (Names (Select-PrunableRuns $only 7 4 ([datetime]'2027-03-01'))) ''

    $f = Join-Path $root '20270102-210000\data.zip'.Replace('\', [IO.Path]::DirectorySeparatorChar)
    [IO.File]::WriteAllBytes($f, [byte[]]::new(5))
    Check 'a run whose file has the wrong size is not whole' (Test-RunComplete (Split-Path $f)) 'False'
    [IO.File]::WriteAllBytes($f, [byte[]]::new(1000))

    $upTo27 = @($runs | Where-Object { $_.Name -lt '20261228' })
    Check 'catch-up due the morning after a cut-off night' (Test-CatchUpDue $upTo27 ([datetime]'2026-12-28T08:00:00')).Due 'True'
    Check 'no catch-up at 21:30, the nightly task has its hour' (Test-CatchUpDue @($runs | Where-Object { $_.Name -lt '20261226' }) ([datetime]'2026-12-26T21:30:00')).Due 'False'
    Check 'no catch-up after a whole night' (Test-CatchUpDue @($runs | Where-Object { $_.Name -lt '20261229' }) ([datetime]'2026-12-29T08:00:00')).Due 'False'
    Check 'catch-up due when the night never started' (Test-CatchUpDue @($runs | Where-Object { $_.Name -lt '20261226' }) ([datetime]'2026-12-27T08:00:00')).Due 'True'
    $three = @('20261227-210000', '20261228-080000', '20261228-090000' | ForEach-Object { [pscustomobject]@{ Name = $_; Complete = $false; Suspect = $false } })
    Check 'no fourth try in one night' (Test-CatchUpDue $three ([datetime]'2026-12-28T10:00:00')).Due 'False'

    New-Run '20270103-210000' -DataBytes 100 -Suspect 'much smaller'
    $runs = Get-BackupRuns $root
    Check 'a wiped data folder is noticed' ([bool](Test-DataShrink $runs '20270104-210000' 100)) 'True'
    Check 'the comparison skips a suspect run' ([bool](Test-DataShrink $runs '20270104-210000' 900)) 'False'
    Check 'ordinary shrinking is not reported' ([bool](Test-DataShrink $runs '20270104-210000' 800)) 'False'
    Check 'the first run ever has nothing to compare with' ([bool](Test-DataShrink @() '20270104-210000' 1)) 'False'
    foreach ($d in 4..11) { New-Run ('202701{0:D2}-210000' -f $d) -DataBytes 100 -Suspect 'much smaller' }
    $gone = Select-PrunableRuns (Get-BackupRuns $root) 7 4 ([datetime]'2027-01-11T21:30:00')
    Check 'suspect runs never push out a whole one' ((Names $gone) -notmatch '20270102|20261228') 'True'

    # Deleting a tree that holds links must leave what they point at.
    $live = New-Item -ItemType Directory -Path (Join-Path $work 'live')
    Set-Content -LiteralPath (Join-Path $live 'keep.txt') -Value 'live data'
    $tree = New-Item -ItemType Directory -Path (Join-Path $work 'tree')
    $deep = New-Item -ItemType Directory -Path (Join-Path $tree 'a')
    $kind = if ($IsWindows) { 'Junction' } else { 'SymbolicLink' }
    New-Item -ItemType $kind -Path (Join-Path $deep 'data') -Target $live.FullName | Out-Null  # live-link-ok: both ends are in this test's folder
    Check 'the link is found' (@(Get-LinksUnder $tree).Count) 1
    Remove-LinksUnder $tree
    Check 'the link is gone' (Test-Path -LiteralPath (Join-Path $deep 'data')) 'False'
    Check 'the live file is still there' (Get-Content -LiteralPath (Join-Path $live 'keep.txt')) 'live data'
}
finally { Remove-LinksUnder $work; Remove-Item -LiteralPath $work -Recurse -Force }
Write-Host $(if ($bad) { "$bad test(s) FAILED" } else { 'all tests passed' })
exit $(if ($bad) { 1 } else { 0 })
