# @dottalk.file v1
# subsystem: backup
# layer: library
# owns: which backup runs are whole, which may be pruned, when a night must be caught up, and deleting a tree without following links
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: Import-Module tools\backup_tools\backup_runs.psm1
# invoked_by: tools/backup_tools/grimwood_backup.ps1, tools/backup_tools/test_backup_runs.ps1
#
# Why (2026-12-27): two nights in a row the backup was cut off, and pruning counted
# those empty folders as runs, so the newest whole copy on D: would have been deleted
# on Jan 2. The same week a cleaner followed a link out of %TEMP% and emptied
# dottalkpp\data. These rules are here, apart from the copying, so they can be tested.

$script:StampPattern = '^\d{8}-\d{6}$'
# A run without these two is not a backup of the project, whatever else it holds.
$script:MustHave = @('data.zip', 'git-ccode.bundle')

function Get-StampTime([string]$Stamp) {
    [datetime]::ParseExact($Stamp, 'yyyyMMdd-HHmmss', [cultureinfo]::InvariantCulture)
}

function Get-RunManifest([string]$RunDir) {
    $m = Join-Path $RunDir 'MANIFEST.json'
    if (-not (Test-Path -LiteralPath $m -PathType Leaf)) { return $null }
    try { return Get-Content -LiteralPath $m -Raw | ConvertFrom-Json } catch { return $null }
}

# Whole = MANIFEST.json is there (it is written after the last artifact), it names the
# data and the ccode bundle, and every artifact it names is on disk at its recorded size.
function Test-RunComplete([string]$RunDir) {
    $manifest = Get-RunManifest $RunDir
    if (-not $manifest) { return $false }
    $names = @($manifest.artifacts | ForEach-Object { $_.name })
    foreach ($need in $script:MustHave) { if ($names -notcontains $need) { return $false } }
    foreach ($a in $manifest.artifacts) {
        $f = Get-Item -LiteralPath (Join-Path $RunDir $a.name) -Force -ErrorAction SilentlyContinue
        if (-not $f -or $f.Length -ne [int64]$a.bytes) { return $false }
    }
    return $true
}

# A run whose data.zip was far too small when it was made (Test-DataShrink).
function Test-RunSuspect([string]$RunDir) {
    $m = Get-RunManifest $RunDir
    [bool]($m -and $m.PSObject.Properties['data_suspect'] -and $m.data_suspect)
}

function Get-BackupRuns([string]$Root) {
    @(Get-ChildItem -LiteralPath $Root -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match $script:StampPattern } | Sort-Object Name -Descending |
        ForEach-Object { [pscustomobject]@{ Name = $_.Name; FullName = $_.FullName; 
            Complete = (Test-RunComplete $_.FullName); Suspect = (Test-RunSuspect $_.FullName) } })
}

# Whole runs: keep the newest $KeepDaily, plus the newest of each of the $KeepWeekly most
# recent ISO weeks before those. A cut-off or suspect run never takes a place; it goes
# once it is $KeepDaily days old and a newer whole run exists.
function Select-PrunableRuns([object[]]$Runs, [int]$KeepDaily, [int]$KeepWeekly, [datetime]$Now) {
    $whole = @($Runs | Where-Object { $_.Complete -and -not $_.Suspect } | Sort-Object Name -Descending)
    $keep = @($whole | Select-Object -First $KeepDaily | ForEach-Object { $_.Name })
    $weeks = @($whole | Select-Object -Skip $KeepDaily | Group-Object {
        $d = Get-StampTime $_.Name
        '{0}-{1:D2}' -f [System.Globalization.ISOWeek]::GetYear($d), [System.Globalization.ISOWeek]::GetWeekOfYear($d)
    } | Sort-Object Name -Descending | Select-Object -First $KeepWeekly)
    foreach ($w in $weeks) { $keep += ($w.Group | Sort-Object Name -Descending | Select-Object -First 1).Name }
    $newestWhole = if ($whole.Count) { $whole[0].Name } else { '' }
    @($Runs | Where-Object {
        if ($_.Complete -and -not $_.Suspect) { $keep -notcontains $_.Name }
        else { ((Get-StampTime $_.Name) -lt $Now.AddDays(-$KeepDaily)) -and ($_.Name -lt $newestWhole) }
    })
}

# Is a catch-up needed? The night starts at $NightHour; an hour's grace lets the nightly
# task start by itself. Three cut-off tries since then is a fault a retry will not fix.
function Test-CatchUpDue([object[]]$Runs, [datetime]$Now, [int]$NightHour = 21, [int]$MaxTries = 3) {
    $mark = $Now.Date.AddHours($NightHour)
    if ($Now -lt $mark.AddHours(1)) { $mark = $mark.AddDays(-1) }
    $since = @($Runs | Where-Object { (Get-StampTime $_.Name) -ge $mark })
    if (@($since | Where-Object { $_.Complete }).Count) { return [pscustomobject]@{ Due = $false; Tries = $since.Count; Why = 'a whole run exists since the last night began' } }
    if ($since.Count -ge $MaxTries) { return [pscustomobject]@{ Due = $false; Tries = $since.Count; Why = "$($since.Count) runs were cut off since $($mark.ToString('yyyy-MM-dd HH:mm')); not trying again" } }
    return [pscustomobject]@{ Due = $true; Tries = $since.Count; Why = "no whole run since $($mark.ToString('yyyy-MM-dd HH:mm'))" }
}

# A wiped data folder makes a small, perfectly valid zip, and enough of those push out
# the last good one. Returns '' when the size is believable, else the reason it is not.
function Test-DataShrink([object[]]$Runs, [string]$ThisRun, [int64]$Bytes, [double]$MinRatio = 0.75) {
    foreach ($r in @($Runs | Where-Object { $_.Complete -and -not $_.Suspect -and $_.Name -lt $ThisRun } | Sort-Object Name -Descending)) {
        $m = Get-RunManifest $r.FullName
        $was = [int64]($m.artifacts | Where-Object { $_.name -eq 'data.zip' }).bytes
        if ($was -gt 0 -and $Bytes -lt $was * $MinRatio) {
            return ('data.zip is {0:N0} MB; run {1} had {2:N0} MB. Files may be missing from dottalkpp\data' -f ($Bytes / 1MB), $r.Name, ($was / 1MB))
        }
        return ''
    }
    return ''
}

# Junctions and symbolic links under $Path, never looking inside one. Cloud files
# (Dropbox, OneDrive) are reparse points too but not links: LinkType is empty for them.
function Get-LinksUnder([string]$Path) {
    $todo = [System.Collections.Generic.Stack[string]]::new()
    $todo.Push($Path)
    while ($todo.Count) {
        foreach ($i in @(Get-ChildItem -LiteralPath $todo.Pop() -Force -ErrorAction Stop)) {
            if ($i.LinkType -in @('Junction', 'SymbolicLink')) { $i }
            elseif ($i.PSIsContainer) { $todo.Push($i.FullName) }
        }
    }
}

# Removes the links themselves; what they point at is not touched.
function Remove-LinksUnder([string]$Path) {
    foreach ($l in @(Get-LinksUnder $Path)) {
        if ($l.PSIsContainer) { [System.IO.Directory]::Delete($l.FullName, $false) }
        else { [System.IO.File]::Delete($l.FullName) }
    }
    $left = @(Get-LinksUnder $Path)
    if ($left.Count) { throw "links left under $Path, refusing to delete it: $($left[0].FullName)" }
}

Export-ModuleMember -Function Get-BackupRuns, Test-RunComplete, Select-PrunableRuns, Test-CatchUpDue,
    Test-DataShrink, Get-LinksUnder, Remove-LinksUnder
