# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: syncing D:\code\ccode past arriving paths that carry other lanes' uncommitted edits, by set-aside and 3-way re-apply
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/git/Sync-SetAside.ps1 -DryRun
# invoked_by: the maintainer, when Sync-Development.ps1 stops on "different" paths
<#
.SYNOPSIS
  Fast-forward the shared development tree when Sync-Development.ps1 stops on
  "different" paths: arriving files that also carry someone's uncommitted
  local edits (another lane's unlanded work). The edits are set aside, the
  sync runs, and the edits are put back on top with a 3-way merge.

.DESCRIPTION
  Nothing is lost:
    1. BEFORE changing anything, every such file is test-merged (base =
       current HEAD, incoming = origin/development, local = the working copy).
       If any file would conflict, it STOPS and changes nothing.
    2. Every set-aside file is copied to %TEMP%\ccode_sync_aside_<stamp>.
    3. ONLY those files are stashed. If Sync-Development stops, the stash is
       popped back, so the tree ends where it started.
    4. After the fast-forward the stash is popped (3-way). On a conflict the
       stash stays saved and its id is printed.
  Paths are found automatically (arriving AND locally changed AND not
  identical to origin). -Paths adds more. Staged, untracked-different and
  locally deleted paths STOP the run; TIER0_STATE.md is left to Sync.
  The edits stay uncommitted afterwards; they land later by their lane PRs.
  Sync-Development.ps1 is taken from origin/development, so its newest
  version runs. -RemoveLane is passed through to it.

  Measured 2026-12-10 PT on Grimwood: synced past the USER INVITE edits in
  src/cli/cmd_user.cpp (4b4e84472 -> 957d29ff2), edits re-applied cleanly.

.EXAMPLE
  cd D:\code\ccode
  pwsh -NoProfile -File .\Sync-SetAside.ps1 -DryRun
  pwsh -NoProfile -File .\Sync-SetAside.ps1
#>
[CmdletBinding()]
param(
  [switch]$DryRun,
  [string[]]$Paths = @(),
  [string[]]$RemoveLane = @(),
  [string]$Repo = 'D:\code\ccode',
  [switch]$NoConch,
  [switch]$RequireConch
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:GIT_PAGER = 'cat'
$repo = $Repo
$rider = 'labtalk/ai_portal/TIER0_STATE.md'
Set-Location -LiteralPath $repo
. (Join-Path $repo 'tools/git/Assert-GitReady.ps1')
# The conch (AIF-195) is held for the whole set-aside; the Sync-Development
# child inherits it and does not release it.
Assert-GitReady -Repo $repo -Branch development -Conch:(-not $NoConch) -RequireConch:$RequireConch -ConchReason 'Sync-SetAside'
try {

git fetch --quiet origin development
$target = 'origin/development'
$head = git rev-parse HEAD
if ((git merge-base HEAD $target) -ne $head) { throw "STOP: local development is not an ancestor of $target (local commits?). Run Sync-Development.ps1 -DryRun to see." }
Write-Host ("HEAD $($head.Substring(0,9)) -> $target " + (git rev-parse --short $target) + ", " + (git rev-list --count "HEAD..$target") + " commit(s)")

$incoming = @(git diff --name-only HEAD $target)
$staged = @(git diff --cached --name-only)
$modified = @(git diff --name-only HEAD)
$untracked = @(git ls-files --others --exclude-standard)
$cand = @($incoming | Where-Object { $modified -contains $_ -or $untracked -contains $_ }) + @($Paths | ForEach-Object { $_ -split "," } | ForEach-Object { $_.Trim() } | Where-Object { $_ }) | Select-Object -Unique

function Get-OriginSha([string]$p) {
  $PSNativeCommandUseErrorActionPreference = $false
  $s = git rev-parse --verify --quiet "${target}:$p" 2>$null
  if ($LASTEXITCODE -ne 0) { return $null }; return $s
}
function Get-HeadSha([string]$p) {
  $PSNativeCommandUseErrorActionPreference = $false
  $s = git rev-parse --verify --quiet "HEAD:$p" 2>$null
  if ($LASTEXITCODE -ne 0) { return $null }; return $s
}

$work = Join-Path $env:TEMP ("ccode_sync_check_" + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Path $work | Out-Null
$aside = @(); $stops = @(); $i = 0
foreach ($p in $cand) {
  if ($p -eq $rider) { Write-Host "  rider       $p (Sync restores it)"; continue }
  $full = Join-Path $repo $p
  $o = Get-OriginSha $p; $h = Get-HeadSha $p
  if (-not (Test-Path -LiteralPath $full)) { $stops += "deleted locally: $p"; continue }
  $w = git hash-object --path=$p -- $full
  if ($o -and $w -eq $o) { Write-Host "  identical   $p (Sync clears it)"; continue }
  if ($staged -contains $p) { $stops += "staged: $p"; continue }
  if (-not $h) { $stops += "untracked and different from origin: $p"; continue }
  if (-not $o) { $stops += "deleted upstream but edited here: $p"; continue }
  $i++
  $b = Join-Path $work "$i.base"; $t = Join-Path $work "$i.origin"; $l = Join-Path $work "$i.local"
  git cat-file -p $h > $b
  git cat-file -p $o > $t
  $lsha = git hash-object -w --path=$p -- $full
  git cat-file -p $lsha > $l
  $PSNativeCommandUseErrorActionPreference = $false
  git merge-file -q -p $l $b $t > $null
  $rc = $LASTEXITCODE
  $PSNativeCommandUseErrorActionPreference = $true
  if ($rc -ne 0) { $stops += "would CONFLICT on re-apply ($rc hunk(s)): $p"; continue }
  Write-Host "  set aside   $p (local edits re-apply cleanly on top)"
  $aside += $p
}
if ($stops.Count -gt 0) { throw ("STOP: nothing was changed.`n  " + ($stops -join "`n  ")) }
if ($DryRun) { Write-Host "DRY RUN: would back up, stash and re-apply $($aside.Count) path(s), then run Sync-Development. Nothing changed."; return }

Assert-ConchHeld -Before 'stash and sync'
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$bak = Join-Path $env:TEMP "ccode_sync_aside_$stamp"
foreach ($p in $aside) {
  $dst = Join-Path $bak $p
  New-Item -ItemType Directory -Force -Path (Split-Path $dst) | Out-Null
  Copy-Item -LiteralPath (Join-Path $repo $p) -Destination $dst
}
if ($aside.Count -gt 0) { Write-Host "backup copies: $bak" }

$stashSha = $null
if ($aside.Count -gt 0) {
  git stash push -m "sync-aside $stamp unlanded lane edits" -- $aside
  $stashSha = git rev-parse 'stash@{0}'
  Write-Host "stashed $($aside.Count) path(s) as $stashSha"
}

# The newest Sync-Development AND the Assert-GitReady it needs, both from
# origin, in a folder of their own: the tree's Assert-GitReady may be older
# until this sync lands (first sync after PR 74 stopped on that).
$syncDir = Join-Path $env:TEMP ("ccode_sync_tools_" + $stamp)
New-Item -ItemType Directory -Force -Path $syncDir | Out-Null
$sync = Join-Path $syncDir 'Sync-Development.ps1'
git show "${target}:tools/git/Sync-Development.ps1" | Set-Content -LiteralPath $sync -Encoding utf8NoBOM
git show "${target}:tools/git/Assert-GitReady.ps1" | Set-Content -LiteralPath (Join-Path $syncDir 'Assert-GitReady.ps1') -Encoding utf8NoBOM
try {
  $syncArgs = @('-NoProfile', '-File', $sync, '-Repo', $repo)
  if ($NoConch) { $syncArgs += '-NoConch' }
  if ($RemoveLane.Count -gt 0) { $syncArgs += '-RemoveLane'; $syncArgs += ($RemoveLane -join ',') }
  pwsh @syncArgs
} catch {
  if ($stashSha) { Write-Host "Sync stopped; putting the set-aside files back as they were."; git stash pop }
  throw
}

if ($stashSha) {
  if ((git rev-parse 'stash@{0}') -ne $stashSha) { throw "STOP: stash@{0} is not ours; find $stashSha in git stash list and pop it by hand. Backups: $bak" }
  try { git stash pop } catch { Write-Host "CONFLICT re-applying. Stash still saved as $stashSha; backups in $bak."; throw }
  Write-Host "local edits re-applied on top of $target."
}
Write-Host ("now at " + (git rev-parse --short HEAD))
if ($aside.Count -gt 0) { git status --short -- $aside }
} finally { Release-Conch }
