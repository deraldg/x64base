# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: bringing D:\code\ccode up to origin/development after a lane PR merges, clearing only local copies identical to what arrived
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/git/Sync-Development.ps1 -DryRun
# invoked_by: the maintainer, after merging a lane PR
<#
.SYNOPSIS
  Fast-forward the shared development tree to origin/development after a lane
  pull request merges (branch-and-PR workflow, owner ruling 2026-12-10).

.DESCRIPTION
  New-LanePR.ps1 copies files OUT of the shared tree, so after the merge those
  same edits sit in D:\code\ccode as local changes, and `git merge --ff-only`
  refuses ("would be overwritten"). This script clears ONLY the local copies
  that are byte-identical to what origin/development now holds, then
  fast-forwards. Anything that differs -- another session's newer edit, a
  half-finished change -- is listed and the script STOPS without touching it.

    1. Takes the conch on the shared tree (development, no locks, no half-done ops).
    2. Fetches origin/development and lists the paths that arrive.
    3. For each arriving path that is dirty or untracked here:
         identical to origin/development  -> cleared (tracked: git restore;
                                             untracked: moved to a backup folder)
         staged by anyone                 -> STOP
         different                        -> STOP
    4. git merge --ff-only origin/development. If local development is AHEAD
       of origin (commits never pushed) it stops first and prints how to land
       them as a lane PR.
    5. -RemoveLane <name>: removes that lane's worktree and local branch, only
       when the branch is fully merged.

  -DryRun prints steps 2 and 3 and changes nothing.
#>
[CmdletBinding()]
param(
  [string]$Repo = 'D:\code\ccode',
  [string]$Branch = 'development',
  [string[]]$RemoveLane = @(),
  [string]$WorktreeRoot = 'D:\code\ccode.worktrees',
  [switch]$DryRun
)

$env:GIT_PAGER = 'cat'
. (Join-Path $Repo 'tools/git/Assert-GitReady.ps1')
Assert-GitReady -Repo $Repo -Branch $Branch
git fetch --quiet origin $Branch
$target = "origin/$Branch"

# A shared tree AHEAD of origin cannot fast-forward. Its local commits are
# not on GitHub, and once the development ruleset is on they reach it only
# through a lane PR. Stop and say how, rather than merge locally.
$ahead = [int](git rev-list --count "$target..HEAD")
if ($ahead -gt 0) {
  $lines = @("STOP: local $Branch has $ahead commit(s) that are not on ${target}:")
  $lines += @(git --no-pager log --oneline "$target..HEAD" | ForEach-Object { "  $_" })
  $lines += @(
    'Land them as a lane PR first, then re-run this script:',
    "  git worktree add -b derald/<lane> $WorktreeRoot\derald-<lane> HEAD",
    '  git -C <that worktree> push -u origin derald/<lane>',
    '  open the PR into development and merge it (merge commit).',
    "After that merge, local $Branch is only behind, and this script fast-forwards it.")
  throw ($lines -join [Environment]::NewLine)
}

$incoming = @(git -c core.quotePath=false diff --name-only HEAD $target)
Write-Host "incoming  : $($incoming.Count) path(s) from $target ($((git rev-parse --short $target).Trim()))"
if ($incoming.Count -eq 0) { Write-Host 'Already up to date.' }

$staged = @(git -c core.quotePath=false diff --cached --name-only)
$dirty = @{}
foreach ($line in @(git -c core.quotePath=false status --porcelain=v1 -uall -- $incoming)) {
  if ($line.Length -gt 3) { $dirty[$line.Substring(3).Trim('"')] = $line.Substring(0, 2) }
}

$clearTracked = @(); $clearUntracked = @(); $stop = @()
foreach ($p in $incoming) {
  if (-not $dirty.ContainsKey($p)) { continue }
  if ($staged -contains $p) { $stop += "  staged      $p"; continue }
  $PSNativeCommandUseErrorActionPreference = $false
  $want = (git rev-parse --verify --quiet "${target}:$p" 2>$null)
  $PSNativeCommandUseErrorActionPreference = $true
  $local = if (Test-Path -LiteralPath $p -PathType Leaf) { (git hash-object -- $p).Trim() } else { '' }
  if ($want -and $local -and ($want.Trim() -eq $local)) {
    if ($dirty[$p] -eq '??') { $clearUntracked += $p } else { $clearTracked += $p }
  } elseif (-not $want -and -not $local) {
    $clearTracked += $p
  } else {
    $stop += "  different   $p"
  }
}

foreach ($p in $clearTracked) { Write-Host "  identical   $p  (tracked: restore)" }
foreach ($p in $clearUntracked) { Write-Host "  identical   $p  (untracked: move to backup)" }
if ($stop.Count -gt 0) {
  throw ((@("STOP: these arriving paths have local changes that are not what $target holds. Nothing was changed:") + $stop +
    @('Find out whose they are. Commit them on a lane, or set them aside with their owner, then re-run.')) -join [Environment]::NewLine)
}
if ($DryRun) { Write-Host 'DRY RUN OK: nothing restored, moved or merged.'; return }

if ($clearTracked.Count -gt 0) { git restore --worktree -- $clearTracked }
if ($clearUntracked.Count -gt 0) {
  $bk = Join-Path ([System.IO.Path]::GetTempPath()) ("ccode_sync_{0}" -f (Get-Date -Format 'yyyyMMddTHHmmss'))
  foreach ($p in $clearUntracked) {
    $dst = Join-Path $bk $p
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dst) | Out-Null
    Move-Item -LiteralPath $p -Destination $dst
  }
  Write-Host "untracked identical copies moved to $bk"
}
git merge --ff-only $target
git --no-pager log -1 --format='development now at %h %s'

foreach ($lane in $RemoveLane) {
  $PSNativeCommandUseErrorActionPreference = $false
  git merge-base --is-ancestor "refs/heads/$lane" HEAD; $merged = ($LASTEXITCODE -eq 0)
  $PSNativeCommandUseErrorActionPreference = $true
  if (-not $merged) { Write-Host "kept lane $lane : not fully merged into $Branch"; continue }
  $wt = Join-Path $WorktreeRoot ($lane -replace '[\\/]', '-')
  if (Test-Path -LiteralPath $wt) { git worktree remove $wt }
  git branch -d $lane
  Write-Host "removed lane $lane"
}
