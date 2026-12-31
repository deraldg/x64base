# @dottalk.file v1
# subsystem: backup
# layer: launcher
# owns: the nightly off-disk backup of every x64base repo and its runtime state on Grimwood
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: .\tools\backup_tools\grimwood_backup.ps1
# invoked_by: task:x64base Grimwood Backup
<#
.SYNOPSIS
  Nightly backup of everything git and GitHub do not already protect, copied
  off the D: drive to Dropbox (and to the E: card when it is plugged in).

.DESCRIPTION
  Owner ruling 2026-12-09 (Derald, "same account -- go c"): backups go to the
  active Dropbox account under x64base-backups, never live repos, DBFs or LMDB.

  One run writes one folder, <stamp>, holding FINISHED artifacts only:

    git-<repo>.bundle   git bundle --all: every branch, tag, local-only
                        commit, saved stash and WIP snapshot ref.
    essential.zip       tools\backup_tools\backup_essential_drop.ps1 -Zip over
                        D:\code\ccode (tracked + untracked + ignored docs/media).
    github.zip          tools\backup_tools\github_export.py (AIF-190): every PR
                        of x64base and dottalkpp with comments and reviews,
                        every release page and its files, and shipped.json.
                        Release files are cached in <LocalRoot>\github_cache.
                        Then shipped_bbs_index.py opens one SHIPPED thread on
                        board.notice per new merged PR or release.
    data.zip            dottalkpp\data minus rebuildable LMDB index folders
                        (*.cdx.d, lmdb\), tmp and the old *_backups folders.
    appstate.zip        C:\ProgramData\x64base (ODBC catalog), D:\code\_bbsd_logs
                        and %LOCALAPPDATA%\x64base. BBS tokens, match secrets,
                        the LTI tool's key and secret, and smtp_cred.xml are LEFT
                        OUT on purpose: tokens and keys can be made again, and
                        the DPAPI credential only opens on this PC.
    MANIFEST.json       sizes, sha256, repo heads, errors.

  OFF-SITE GIT. The refs of every bundle (branches, tags, stashes, WIP
  snapshots) are also pushed to the PRIVATE repo deraldg/x64base-backup under
  refs/backup/<repo>/*. The script checks the repo is PRIVATE before each push.
  Restore from there:
    git fetch https://github.com/deraldg/x64base-backup.git refs/backup/ccode/snapshots/ccode/<stamp>:refs/restore/wip

  WIP SNAPSHOTS. Uncommitted and untracked (non-ignored) files of each worktree
  are written as a commit under refs/snapshots/<worktree>/<stamp> through a
  THROWAWAY index (GIT_INDEX_FILE). The shared .git\index and every working
  tree are never touched, so this is safe while other agents work in the same
  checkout. Bulk data files (*.dbf, *.cdx, ...) are excluded from snapshots;
  data.zip carries those.

  RESTORE, for example:
    git clone D:\backups\grimwood\<stamp>\git-ccode.bundle restored
    git -C restored log --oneline refs/snapshots/ccode/<stamp>
    git -C <repo> fetch <bundle> refs/snapshots/ccode/<stamp>:refs/restore/wip
    git -C <repo> restore --source refs/restore/wip -- <path>

  ORDER. data.zip and appstate.zip are made first: they are the only copy of the
  runtime data, and git history also lives on GitHub. The SHIPPED posts of a night
  are therefore in the next night's data.zip.

  A CUT-OFF RUN (battery, restart, closed window) leaves no MANIFEST.json, so it is
  never counted as a backup. The hourly task from register_backup_tasks.ps1 calls
  this script with -CatchUp, which emails the owner and runs the night again, and
  ends at once when the night is already whole. A run that ends with errors, and a
  data.zip much smaller than the last one, are emailed too
  (tools\notify\alert_owner.py). After a much smaller data.zip nothing is pruned
  until a run is started with -AcceptSmallerData.

  RETENTION per destination: newest 7 WHOLE runs, plus the newest whole run of each
  of the 4 most recent ISO weeks before those (backup_runs.psm1). The E: card is
  smaller and keeps the newest 3 only (-CardKeepDaily, -CardKeepWeekly). Only folders named yyyyMMdd-HHmmss
  inside a grimwood root are ever pruned. Snapshot refs older than 35 days are
  deleted (refs only; git gc reclaims objects later).
#>

[CmdletBinding()]
param(
    [string]$LocalRoot = 'D:\backups\grimwood',
    [string]$CardRoot = 'E:\backup\grimwood',
    [string]$CardLabel = 'SideKick',
    [string]$DropboxSubfolder = 'x64base-backups',
    [int]$KeepDaily = 7,
    [int]$KeepWeekly = 4,
    [int]$CardKeepDaily = 3,
    [int]$CardKeepWeekly = 0,
    [int]$SnapshotRefDays = 35,
    [switch]$SkipEssential,
    [switch]$SkipDropbox,
    [switch]$SkipCard,
    [string]$OffsiteUrl = 'https://github.com/deraldg/x64base-backup.git',
    [switch]$SkipOffsite,
    [switch]$SkipGitHub,
    [switch]$SkipShippedBbs,
    [string]$Python = 'python',
    [string]$BbsMember = 'member.ai.claude.cowork',
    [switch]$CatchUp,
    [switch]$AcceptSmallerData,
    [switch]$NoAlert
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
Import-Module (Join-Path $PSScriptRoot 'backup_runs.psm1') -Force

function Send-Alert([string]$Subject, [string]$Body) {
    if ($NoAlert) { return 'alert: off (-NoAlert)' }
    try { return (& $Python (Join-Path $PSScriptRoot '..\notify\alert_owner.py') --subject $Subject --body $Body 2>&1) -join ' ' }
    catch { return "alert: NOT SENT -- $($_.Exception.Message)" }
}

# One backup at a time. Windows drops the mutex when its process dies, so a cut-off
# run leaves nothing behind to clear.
$mutex = [System.Threading.Mutex]::new($false, 'Global\x64base-grimwood-backup')
try { $gotIt = $mutex.WaitOne(0) } catch [System.Threading.AbandonedMutexException] { $gotIt = $true }
if (-not $gotIt) {
    Write-Host 'another backup is running; nothing done'
    if ($CatchUp) { exit 0 } else { exit 1 }
}
$catchUpNote = ''
if ($CatchUp) {
    $due = Test-CatchUpDue (Get-BackupRuns $LocalRoot) (Get-Date)
    if (-not $due.Due) { Write-Host "catch-up: $($due.Why)"; exit 0 }
    $catchUpNote = "catch-up: $($due.Why); cut-off runs since then: $($due.Tries)"
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$runDir = Join-Path $LocalRoot $stamp
$logDir = Join-Path $LocalRoot 'logs'
New-Item -ItemType Directory -Force -Path $runDir, $logDir | Out-Null
$logPath = Join-Path $logDir "run_$stamp.log"
$errors = [System.Collections.Generic.List[string]]::new()
$warnings = [System.Collections.Generic.List[string]]::new()
$repoReport = [System.Collections.Generic.List[object]]::new()
$dataSuspect = ''

function Write-Log([string]$Message) {
    $line = '{0} {1}' -f (Get-Date -Format 'HH:mm:ss'), $Message
    Write-Host $line
    Add-Content -LiteralPath $logPath -Value $line -Encoding UTF8
}

function Invoke-Step([string]$Name, [scriptblock]$Body) {
    Write-Log "== $Name"
    try { & $Body }
    catch {
        $msg = "$Name FAILED: $($_.Exception.Message)"
        Write-Log $msg
        $errors.Add($msg) | Out-Null
    }
}

function Invoke-Git([string]$Repo, [string[]]$GitArgs) {
    $out = & git -C $Repo @GitArgs 2>&1
    if ($LASTEXITCODE -ne 0) { throw "git $($GitArgs -join ' ') in $Repo exited $LASTEXITCODE`: $out" }
    return $out
}

function Invoke-Robocopy([string]$Source, [string]$Dest, [string[]]$Extra) {
    $null = & robocopy $Source $Dest /E /R:1 /W:1 /NP /NFL /NDL /NJH /NJS /XJ @Extra
    if ($LASTEXITCODE -ge 8) { throw "robocopy $Source -> $Dest exited $LASTEXITCODE" }
}

# Removes a folder tree that Remove-Item alone cannot: paths past 260
# characters, read-only files, exFAT on the card. Read-only bits are cleared
# first, then robocopy /MIR from an empty folder empties the tree (robocopy is
# long-path safe), then the empty shell goes. Fix 2026-12-14: the staging
# trees of two failed runs (25-38k files, paths up to 504 characters) could not
# be pruned from Dropbox or the card, and every later run failed its prune.
# Links go first, as links: a purge that walks through one empties the folder it
# points at (dottalkpp\data was lost that way to a cleaner, 2026-12-27).
function Remove-Tree([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return }
    Remove-LinksUnder $Path
    Get-ChildItem -LiteralPath $Path -Recurse -Force -File -ErrorAction SilentlyContinue |
        Where-Object { $_.IsReadOnly } | ForEach-Object { $_.IsReadOnly = $false }
    $empty = Join-Path ([System.IO.Path]::GetTempPath()) ("x64empty-" + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $empty | Out-Null
    try {
        $null = & robocopy $empty $Path /MIR /XJ /R:1 /W:1 /NP /NFL /NDL /NJH /NJS
        if ($LASTEXITCODE -ge 8) { throw "robocopy purge of $Path exited $LASTEXITCODE" }
        Remove-Item -LiteralPath $Path -Recurse -Force
    }
    finally { Remove-Item -LiteralPath $empty -Force -ErrorAction SilentlyContinue }
}

function New-ZipFromDirectory([string]$Dir, [string]$ZipPath) {
    # Written under another name and renamed when whole, so a .zip that exists is finished.
    $part = "$ZipPath.part"
    Remove-Item -LiteralPath $ZipPath, $part -Force -ErrorAction SilentlyContinue
    [System.IO.Compression.ZipFile]::CreateFromDirectory($Dir, $part,
        [System.IO.Compression.CompressionLevel]::Optimal, $false)
    Move-Item -LiteralPath $part -Destination $ZipPath
}

if ($catchUpNote) {
    Write-Log $catchUpNote
    Write-Log (Send-Alert 'Nightly backup did not finish; running it again now' "$catchUpNote. Log: $logPath")
}

# --- 0. Links that lead a cleaner to live data ------------------------------
# A warning, not an error: the backup is most needed on the night this is true.
try {
    $links = @(& $Python (Join-Path $PSScriptRoot '..\passes\live_links.py') 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    $links | ForEach-Object { Write-Log $_ }
    if ($rc -ne 0) {
        $warnings.Add("live link check exited $rc") | Out-Null
        $subject = if ($rc -eq 4) { 'A scratch folder links to live data' } else { 'The live link check could not run' }
        Write-Log (Send-Alert $subject ($links -join "`n"))
    }
}
catch { Write-Log "WARN: live link check not run: $($_.Exception.Message)"; $warnings.Add('live link check not run') | Out-Null }

# --- 1. Runtime data and app state (first: see ORDER above) ----------------
Invoke-Step 'data.zip (dottalkpp\data without rebuildable LMDB)' {
    $stage = Join-Path $runDir '_data'
    try {
        Invoke-Robocopy 'D:\code\ccode\dottalkpp\data' $stage @('/XD', 'lmdb', 'tmp', 'lms', 'D:\code\ccode\dottalkpp\data\m365', '*.cdx.d', '*_backups', '*.bak-*', '/XF', '*.lock')
        New-ZipFromDirectory $stage (Join-Path $runDir 'data.zip')
    }
    finally { Remove-Tree $stage }
    if (-not $AcceptSmallerData) {
        $script:dataSuspect = Test-DataShrink (Get-BackupRuns $LocalRoot) $stamp (Get-Item -LiteralPath (Join-Path $runDir 'data.zip')).Length
        if ($script:dataSuspect) { throw "$script:dataSuspect. Old backups are kept; nothing is pruned" }
    }
}

Invoke-Step 'appstate.zip (ODBC catalog, BBS logs and state; no secrets)' {
    $stage = Join-Path $runDir '_appstate'
    New-Item -ItemType Directory -Force -Path $stage | Out-Null
    try {
        if (Test-Path 'C:\ProgramData\x64base') { Invoke-Robocopy 'C:\ProgramData\x64base' (Join-Path $stage 'ProgramData-x64base') @() }
        if (Test-Path 'D:\code\_bbsd_logs') { Invoke-Robocopy 'D:\code\_bbsd_logs' (Join-Path $stage 'bbsd_logs') @('/XF', 'smtp_cred.xml') }
        $la = Join-Path $env:LOCALAPPDATA 'x64base'
        if (Test-Path $la) { Invoke-Robocopy $la (Join-Path $stage 'LocalAppData-x64base') @('/XD', 'tokens', 'moodle', 'canvas', (Join-Path $la 'm365'), '/XF', 'secret.json', '*.token', 'tool_private.pem', 'flask_secret', 'project_files_key.pem') }
        New-ZipFromDirectory $stage (Join-Path $runDir 'appstate.zip')
    }
    finally { Remove-Tree $stage }
}

# --- 2. WIP snapshots and saved stashes ------------------------------------
# Worktrees to snapshot. A worktree shares its repository's object store, so
# ccode_codex's snapshot lands in the ccode bundle.
$worktrees = @(
    @{ Name = 'ccode';        Path = 'D:\code\ccode' },
    @{ Name = 'ccode_codex';  Path = 'D:\code\ccode_codex' },
    @{ Name = 'x64base-site'; Path = 'D:\dev\x64base-site' },
    @{ Name = 'dottalkpp-lean'; Path = 'D:\dev\dottalkpp-lean' },
    @{ Name = 'x64base-staging'; Path = 'C:\x64base' }
)
# Repositories to bundle (one per object store).
$bundles = @(
    @{ Name = 'ccode';        Path = 'D:\code\ccode' },
    @{ Name = 'x64base-site'; Path = 'D:\dev\x64base-site' },
    @{ Name = 'dottalkpp-lean'; Path = 'D:\dev\dottalkpp-lean' },
    @{ Name = 'x64base-staging'; Path = 'C:\x64base' }
)
$snapshotExclude = @('*.dbf', '*.cdx', '*.dbt', '*.fpt', '*.cnx', '*.inx', '*.idx', '*.mdb',
                     '*.db', '*.sqlite', '*.zip', '*.7z', '*.exe', '*.dll', '*.pdb', '*.lib', '*.obj')

foreach ($wt in $worktrees) {
    Invoke-Step "snapshot $($wt.Name)" {
        if (-not (Test-Path -LiteralPath $wt.Path)) { throw "missing $($wt.Path)" }
        $head = (Invoke-Git $wt.Path @('rev-parse', 'HEAD') | Select-Object -First 1).ToString().Trim()
        $branch = (& git -C $wt.Path branch --show-current) -join ''
        $tmpIndex = Join-Path ([System.IO.Path]::GetTempPath()) "x64snap-$($wt.Name)-$stamp.index"
        # Start from a COPY of the real index so its stat cache spares us
        # rehashing every tracked file. Git replaces the index by rename, so a
        # copy is always a whole, consistent file. Fall back to HEAD's tree.
        $realIndex = (& git -C $wt.Path rev-parse --path-format=absolute --git-path index | Select-Object -First 1)
        $seeded = $false
        if ($realIndex -and (Test-Path -LiteralPath $realIndex)) {
            try { Copy-Item -LiteralPath $realIndex -Destination $tmpIndex -Force; $seeded = $true } catch { $seeded = $false }
        }
        $env:GIT_INDEX_FILE = $tmpIndex
        try {
            if (-not $seeded) { Invoke-Git $wt.Path @('read-tree', 'HEAD') | Out-Null }
            $pathspec = @('.') + ($snapshotExclude | ForEach-Object { ":(exclude,glob)**/$_" }) + @(':(exclude,top)dottalkpp/data/m365')
            # --ignore-errors: an untracked nested repository with no commit
            # (labtalk/labtalk/ in ccode) cannot be indexed; skip it and keep
            # everything else. safecrlf=false silences per-file CRLF warnings.
            $addOut = & git -C $wt.Path -c core.safecrlf=false add -A --ignore-errors -- @pathspec 2>&1
            if ($LASTEXITCODE -gt 1) { throw "git add exited $LASTEXITCODE`: $addOut" }
            $addOut | Where-Object { "$_" -match '^(error|fatal)' } | Select-Object -First 5 | ForEach-Object { Write-Log "  note: $_" }
            $tree = (Invoke-Git $wt.Path @('write-tree') | Select-Object -First 1).ToString().Trim()
        }
        finally {
            Remove-Item Env:GIT_INDEX_FILE -ErrorAction SilentlyContinue
            Remove-Item -LiteralPath $tmpIndex, "$tmpIndex.lock" -Force -ErrorAction SilentlyContinue
        }
        $headTree = (Invoke-Git $wt.Path @('rev-parse', 'HEAD^{tree}') | Select-Object -First 1).ToString().Trim()
        $ref = "refs/snapshots/$($wt.Name)/$stamp"
        if ($tree -eq $headTree) {
            Write-Log "  clean ($branch @ $($head.Substring(0,9))), no snapshot needed"
        } else {
            $msg = "WIP snapshot of $($wt.Path) on $branch at $stamp (grimwood_backup.ps1)"
            $commit = (Invoke-Git $wt.Path @('commit-tree', $tree, '-p', $head, '-m', $msg) | Select-Object -First 1).ToString().Trim()
            Invoke-Git $wt.Path @('update-ref', $ref, $commit) | Out-Null
            Write-Log "  $ref -> $($commit.Substring(0,9)) ($branch @ $($head.Substring(0,9)))"
        }
        # Every stash gets a durable ref so the bundle carries all of them,
        # not only the newest (refs/stash holds one; the rest live in a reflog).
        $stashes = @(& git -C $wt.Path stash list --format=%H)
        foreach ($s in $stashes) {
            if ($s) { Invoke-Git $wt.Path @('update-ref', "refs/saved-stashes/$s", $s) | Out-Null }
        }
        $repoReport.Add([pscustomobject]@{
            worktree = $wt.Name; path = $wt.Path; branch = $branch; head = $head
            snapshot = $(if ($tree -eq $headTree) { $null } else { $ref }); stashes = $stashes.Count
        }) | Out-Null
    }
}

Invoke-Step 'prune old snapshot refs' {
    $cutoff = (Get-Date).AddDays(-$SnapshotRefDays)
    foreach ($b in $bundles) {
        $refs = @(& git -C $b.Path for-each-ref --format='%(refname)' refs/snapshots/)
        foreach ($r in $refs) {
            if ($r -match '/(\d{8})-\d{6}$') {
                $d = [datetime]::ParseExact($Matches[1], 'yyyyMMdd', $null)
                if ($d -lt $cutoff) { Invoke-Git $b.Path @('update-ref', '-d', $r) | Out-Null; Write-Log "  pruned $r" }
            }
        }
    }
}

# --- 3. Git bundles --------------------------------------------------------
foreach ($b in $bundles) {
    Invoke-Step "bundle $($b.Name)" {
        $file = Join-Path $runDir "git-$($b.Name).bundle"
        Invoke-Git $b.Path @('bundle', 'create', $file, '--all') | Out-Null
        $heads = @(Invoke-Git $b.Path @('bundle', 'list-heads', $file)).Count
        Write-Log ("  {0:N1} MB, {1} refs" -f ((Get-Item $file).Length / 1MB), $heads)
    }
}

# --- 4. Essential drop (working tree and non-regenerable artifacts) ------------------------
if (-not $SkipEssential) {
    Invoke-Step 'essential drop of ccode' {
        $script = Join-Path $PSScriptRoot 'backup_essential_drop.ps1'
        $stage = Join-Path $runDir '_essential'
        # The script runs WITHOUT its own -Zip: Compress-Archive buffers in
        # memory and threw OutOfMemoryException on the 1.2 GB tree (first test
        # run, 2026-12-08). ZipFile streams, so we zip its output folder here.
        # The staging tree goes in finally: a failed drop (2026-12-10, a file
        # vanished mid-copy) used to leave it in the run folder, and from there
        # it was copied to Dropbox and the card.
        try {
            & $script -RepoRoot 'D:\code\ccode' -DropRoot $stage *>&1 |
                Where-Object { "$_" -notmatch 'CRLF will be replaced|LF will be replaced' } |
                ForEach-Object { Write-Log "  $_" }
            $drop = Get-ChildItem -LiteralPath $stage -Directory | Select-Object -First 1
            if (-not $drop) { throw 'essential drop produced no folder' }
            New-ZipFromDirectory $drop.FullName (Join-Path $runDir 'essential.zip')
        }
        finally { Remove-Tree $stage }
    }
}

# --- 4b. GitHub-only material and the shipped index (AIF-190) -------------
# A bundle keeps code history, not what lives only on GitHub: PR bodies with
# their gate tables, comments, reviews, release pages and release files. The
# export goes into github.zip; release files and PR detail are cached under
# github_cache so a nightly run fetches only what is new. Tonight's SHIPPED
# posts on the BBS are inside tomorrow's data.zip.
if (-not $SkipGitHub) {
    Invoke-Step 'github.zip (PRs, reviews, releases and their files)' {
        $stage = Join-Path $runDir '_github'
        $cache = Join-Path $LocalRoot 'github_cache'
        $feed = 'D:\code\ccode\docs\reports\daily\shipped'
        try {
            & $Python (Join-Path $PSScriptRoot 'github_export.py') --out $stage --cache $cache --shipped-out $feed 2>&1 |
                ForEach-Object { Write-Log "  $_" }
            $rc = $LASTEXITCODE
            if (Test-Path -LiteralPath (Join-Path $stage 'github')) {
                New-ZipFromDirectory (Join-Path $stage 'github') (Join-Path $runDir 'github.zip')
            }
        }
        finally { Remove-Tree $stage }
        if ($rc -ne 0) { throw "github_export.py exited $rc" }
    }
    if (-not $SkipShippedBbs) {
        Invoke-Step 'SHIPPED threads on the BBS' {
            & $Python (Join-Path $PSScriptRoot 'shipped_bbs_index.py') --shipped 'D:\code\ccode\docs\reports\daily\shipped\shipped_latest.json' --member $BbsMember --post 2>&1 |
                ForEach-Object { Write-Log "  $_" }
            if ($LASTEXITCODE -ne 0) { throw "shipped_bbs_index.py exited $LASTEXITCODE" }
        }
    }
}

# --- 5. Manifest -----------------------------------------------------------
$artifacts = Get-ChildItem -LiteralPath $runDir -File | ForEach-Object {
    [pscustomobject]@{ name = $_.Name; bytes = $_.Length; sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash }
}
$manifest = [pscustomobject]@{
    stamp = $stamp; host = $env:COMPUTERNAME; status = $(if ($errors.Count) { 'PARTIAL' } else { 'OK' })
    artifacts = $artifacts; repos = $repoReport; errors = $errors
    data_suspect = $dataSuspect
}
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $runDir 'MANIFEST.json') -Encoding UTF8
Write-Log ("run folder {0}: {1:N1} MB in {2} artifacts" -f $runDir, (($artifacts | Measure-Object bytes -Sum).Sum / 1MB), $artifacts.Count)

# --- 6. Copy off-disk and prune --------------------------------------------
function Remove-OldRuns([string]$Root, [int]$Daily = $KeepDaily, [int]$Weekly = $KeepWeekly) {
    if ($dataSuspect) { Write-Log "  nothing pruned under $Root`: $dataSuspect"; return }
    # One stuck folder (Dropbox holding a handle, a tree exFAT will not let
    # go of) is a WARN for that folder, not a failed step: the rest are still
    # pruned and the night's copy still counts. Fix 2026-12-14.
    foreach ($r in (Select-PrunableRuns (Get-BackupRuns $Root) $Daily $Weekly (Get-Date))) {
        try { Remove-Tree $r.FullName; Write-Log "  pruned $($r.FullName)" }
        catch {
            $w = "prune of $($r.FullName) left in place: $($_.Exception.Message)"
            Write-Log "  WARN: $w"
            $warnings.Add($w) | Out-Null
        }
    }
}

if (-not $SkipDropbox) {
    Invoke-Step 'copy to Dropbox' {
        $info = Join-Path $env:LOCALAPPDATA 'Dropbox\info.json'
        if (-not (Test-Path $info)) { throw 'Dropbox info.json not found; is Dropbox installed?' }
        $dbPath = (Get-Content $info -Raw | ConvertFrom-Json).personal.path
        if (-not $dbPath -or -not (Test-Path $dbPath)) { throw "Dropbox folder not found: $dbPath" }
        $dbRoot = Join-Path $dbPath (Join-Path $DropboxSubfolder $env:COMPUTERNAME)
        Invoke-Robocopy $runDir (Join-Path $dbRoot $stamp) @()
        Write-Log "  -> $dbRoot\$stamp"
        Remove-OldRuns $dbRoot
    }
}

if (-not $SkipOffsite -and $OffsiteUrl) {
    # Off-site git copy (owner go 2026-12-09, "d"). Bundles are too big for
    # GitHub's 100 MB file limit, so their REFS go instead: each bundle is
    # fetched into a local bare mirror under refs/backup/<repo>/*, and the
    # mirror pushes to the PRIVATE repo. The mirror carries no hooks; the
    # repository-role-guard governs the working clones' pushes to the public
    # origin, which this never touches. --prune carries snapshot retention.
    Invoke-Step 'push refs to private off-site repo' {
        $vis = (& gh repo view ($OffsiteUrl -replace '^https://github.com/', '' -replace '\.git$', '') --json visibility -q .visibility 2>$null)
        if ($vis -ne 'PRIVATE') { throw "off-site repo is not confirmed PRIVATE (got '$vis'); refusing to push" }
        $mirror = Join-Path $LocalRoot 'offsite.git'
        if (-not (Test-Path -LiteralPath $mirror)) { & git init -q --bare $mirror; if ($LASTEXITCODE) { throw 'git init failed' } }
        # Rebuild the ref set from tonight's bundles (objects stay, so this is
        # cheap). Only our own namespaces go: refs/remotes/* is already public
        # on origin, and Codex's internal refs (codex/turn-diffs/*) point at raw
        # trees holding >100 MB data files that GitHub refuses (measured on the
        # first off-site run, 2026-12-08: the whole push was declined).
        # One `update-ref -d` per ref, not `... | git update-ref --stdin`:
        # PowerShell ends each line it pipes to a native program with CRLF, and
        # git read "delete <ref>\r" and refused ("expected SP but got: ?").
        # That failed every off-site push from 2026-12-08 21:00 to 2026-12-14.
        foreach ($r in @(& git -C $mirror for-each-ref --format='%(refname)' refs/backup/)) {
            Invoke-Git $mirror @('update-ref', '-d', $r) | Out-Null
        }
        foreach ($b in $bundles) {
            $file = Join-Path $runDir "git-$($b.Name).bundle"
            if (-not (Test-Path -LiteralPath $file)) { continue }
            $specs = 'heads', 'tags', 'snapshots', 'saved-stashes' | ForEach-Object { "+refs/$_/*:refs/backup/$($b.Name)/$_/*" }
            Invoke-Git $mirror (@('fetch', '-q', '--no-tags', $file) + $specs) | Out-Null
        }
        # GitHub hard-refuses any blob over 100 MB and declines the WHOLE push.
        # Skip just the refs that reach one; they stay in the bundles on disk,
        # Dropbox and the card.
        $limit = 99MB
        $hasBig = @(& git -C $mirror rev-list --objects --all --filter=blob:limit=$limit --filter-print-omitted | Where-Object { $_ -like '~*' }).Count -gt 0
        $skip = [System.Collections.Generic.List[string]]::new()
        if ($hasBig) {
            foreach ($r in @(& git -C $mirror for-each-ref --format='%(refname)' refs/backup/)) {
                $om = @(& git -C $mirror rev-list --objects $r --filter=blob:limit=$limit --filter-print-omitted | Where-Object { $_ -like '~*' })
                if ($om.Count) { $skip.Add($r) | Out-Null; Write-Log "  skipped (blob over 100 MB, kept in bundles): $r" }
            }
            foreach ($r in $skip) { Invoke-Git $mirror @('update-ref', '-d', $r) | Out-Null }
        }
        $out = & git -C $mirror push --prune $OffsiteUrl '+refs/backup/*:refs/backup/*' 2>&1
        if ($LASTEXITCODE -ne 0) {
            $why = ($out | Where-Object { "$_" -notmatch 'warning: File|recommended maximum' }) -join ' '
            throw "push exited $LASTEXITCODE`: $why"
        }
        $n = @(& git -C $mirror for-each-ref refs/backup/).Count
        Write-Log "  -> $OffsiteUrl ($n refs)"
    }
}

if (-not $SkipCard) {
    $vol = Get-Volume -DriveLetter ($CardRoot.Substring(0, 1)) -ErrorAction SilentlyContinue
    if ($vol -and $vol.FileSystemLabel -eq $CardLabel) {
        Invoke-Step 'copy to card' {
            Invoke-Robocopy $runDir (Join-Path $CardRoot $stamp) @()
            Write-Log "  -> $CardRoot\$stamp"
            Remove-OldRuns $CardRoot $CardKeepDaily $CardKeepWeekly
        }
    } else {
        Write-Log "== card $CardLabel not mounted; skipped"
    }
}

Invoke-Step 'prune local runs' { Remove-OldRuns $LocalRoot }

# --- 7. Tell the watcher outside this machine ------------------------------
# A machine that is off cannot say so. A daily check in the private off-site repository
# emails the owner when this has not come for 26 hours. Sent for a whole run only.
if ((Test-RunComplete $runDir) -and -not $dataSuspect) {
    try { (& $Python (Join-Path $PSScriptRoot 'backup_heartbeat.py') whole_run_utc 2>&1) | ForEach-Object { Write-Log "$_" } }
    catch { Write-Log "WARN: heartbeat not sent: $($_.Exception.Message)" }
}

$final = if ($errors.Count) { 'PARTIAL' } else { 'OK' }
Write-Log "DONE status=$final errors=$($errors.Count) warnings=$($warnings.Count) (MANIFEST.json status covers steps before the copies)"
if ($errors.Count) {
    $subject = if ($dataSuspect) { 'Backup: the data folder is much smaller than last time' } else { 'Nightly backup finished with errors' }
    Write-Log (Send-Alert $subject (($errors -join "`n") + "`nLog: $logPath"))
    exit 1
}
exit 0
