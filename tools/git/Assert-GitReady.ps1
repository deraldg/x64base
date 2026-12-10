# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: taking the conch: the preflight every commit or landing script runs before it writes to a shared git tree
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: . .\tools\git\Assert-GitReady.ps1
# invoked_by: commit and landing scripts handed to the maintainer
<#
.SYNOPSIS
  Preflight for commit and landing scripts in D:\code\ccode. Dot-source it,
  then call Assert-GitReady before the first git write and Assert-StagedOnly
  around every `git add`.

  House term: this is how a script TAKES THE CONCH (labtalk/ai_portal/AI_GLOSSARY_V1.md,
  after the conch in William Golding's Lord of the Flies, 1954: only the one
  holding the conch may speak). In git the physical conch is .git\index.lock.
  A lock with no git running is a conch nobody holds: everyone waits on it.

.DESCRIPTION
  Why this exists (2026-12-10): two handed-over commit scripts hit a zero-byte
  .git\index.lock left by a cloud thread that ran git over the mount. One kept
  going after `git add` failed, because in PowerShell 7 $ErrorActionPreference
  does not cover native commands, and ran its push anyway.

  Dot-sourcing this file does two things in the CALLER's scope:
    * $ErrorActionPreference = 'Stop'
    * $PSNativeCommandUseErrorActionPreference = $true
      -> any git (or other exe) that exits non-zero now THROWS and stops the
         script. A command that is allowed to exit non-zero (for example
         `git diff --quiet`) must be wrapped:
           $PSNativeCommandUseErrorActionPreference = $false; git diff --quiet; $rc = $LASTEXITCODE
           $PSNativeCommandUseErrorActionPreference = $true

  Assert-GitReady checks, in order, and throws with plain instructions:
    1. the repo is a git work tree;
    2. no git lock file (index.lock, HEAD.lock, config.lock, packed-refs.lock,
       the branch ref lock). It waits up to -WaitSeconds for a live git to
       finish, then stops and says whether the lock looks stale (no git process
       running on this computer) and prints the exact Move-Item line. It never
       moves or deletes a lock itself: git's own rule, and a cloud thread's git
       over the mount is invisible to this computer's process list;
    3. no rebase, merge, cherry-pick, revert or bisect in progress;
    4. HEAD is on the expected branch (default: development).
    5. With -Lane (branch-and-PR workflow, owner ruling 2026-12-10): the
       branch is a lane name `<agent>/<lane>` (not development, main,
       codex/work, promote/* or promotion/*), and the repo is a LINKED
       worktree, never the shared D:\code\ccode tree. Each lane has its own
       index, so two sessions can no longer stage into one commit.
       Workflow: docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md.

  Assert-StagedOnly prints `git diff --cached --name-status` and throws if any
  staged path (both sides of a rename) is not in -Allowed. Call it BEFORE
  `git add` (catches another session's staged files) and AFTER it.

.EXAMPLE
  param([switch]$DryRun)
  . 'D:\code\ccode\tools\git\Assert-GitReady.ps1'
  Assert-GitReady -Repo 'D:\code\ccode' -Branch 'development'
  $mine = @('docs/foo.md')
  Assert-StagedOnly -Allowed $mine -Label 'before add'
  if ($DryRun) { Write-Host 'DRY RUN OK'; return }
  git add -- $mine
  Assert-StagedOnly -Allowed $mine -Label 'after add'
  git commit -m 'docs: foo' -- $mine
#>

if ($PSVersionTable.PSVersion -lt [version]'7.3') {
  throw "STOP: Assert-GitReady needs PowerShell 7.3 or newer (this is $($PSVersionTable.PSVersion)). Run the script with pwsh, not Windows PowerShell 5.1."
}
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

function Get-GitReadyPath {
  # Resolve a path inside the git dir the way git does (handles worktrees).
  param([Parameter(Mandatory)][string]$Name)
  $p = (& git rev-parse --git-path $Name).Trim()
  if (-not [System.IO.Path]::IsPathRooted($p)) { $p = Join-Path (Get-Location).Path $p }
  return [System.IO.Path]::GetFullPath($p)
}

function Get-GitReadyProcesses {
  # Every git-family process on THIS computer. A cloud VM's git is not visible.
  $procs = @()
  if ($IsWindows) {
    try {
      $procs = @(Get-CimInstance Win32_Process -Filter "Name LIKE 'git%'" -ErrorAction Stop |
        ForEach-Object { '{0,7}  {1}' -f $_.ProcessId, ($(if ($_.CommandLine) { $_.CommandLine } else { $_.Name })) })
    } catch { $procs = @() }
  }
  if ($procs.Count -eq 0) {
    $procs = @(Get-Process -ErrorAction SilentlyContinue |
      Where-Object { $_.ProcessName -like 'git*' } |
      ForEach-Object { '{0,7}  {1}' -f $_.Id, $_.ProcessName })
  }
  return ,$procs
}

function Test-LaneBranchName {
  # Mirrors is_lane_branch_name() in tools/staging/repository_role_guard.py.
  param([string]$Name)
  if ([string]::IsNullOrWhiteSpace($Name)) { return $false }
  if (@('main', 'development', 'codex/work') -contains $Name) { return $false }
  if ($Name -notmatch '/' -or $Name.StartsWith('/') -or $Name.EndsWith('/')) { return $false }
  if ($Name.StartsWith('promote/') -or $Name.StartsWith('promotion/')) { return $false }
  return $true
}

function Assert-GitReady {
  [CmdletBinding()]
  param(
    [string]$Repo = 'D:\code\ccode',
    [string]$Branch = 'development',
    [ValidateRange(0, 600)][int]$WaitSeconds = 10,
    [switch]$Lane
  )

  if (-not (Test-Path -LiteralPath $Repo)) { throw "STOP: repo folder not found: $Repo" }
  Set-Location -LiteralPath $Repo

  # 1. A work tree at all.
  $PSNativeCommandUseErrorActionPreference = $false
  $inside = (& git rev-parse --is-inside-work-tree 2>$null)
  $PSNativeCommandUseErrorActionPreference = $true
  if ($inside -ne 'true') { throw "STOP: $Repo is not a git work tree." }

  # 2. Locks. Wait briefly for a live git to finish; never remove one ourselves.
  $lockNames = @('index.lock', 'HEAD.lock', 'config.lock', 'packed-refs.lock', "refs/heads/$Branch.lock")
  $lockPaths = @($lockNames | ForEach-Object { Get-GitReadyPath $_ } | Select-Object -Unique)
  $deadline = (Get-Date).AddSeconds($WaitSeconds)
  $announced = $false
  while ($true) {
    $present = @($lockPaths | Where-Object { Test-Path -LiteralPath $_ })
    if ($present.Count -eq 0) { break }
    if ((Get-Date) -ge $deadline) { break }
    if (-not $announced) {
      Write-Host "conch: someone holds it (lock present); waiting up to $WaitSeconds s: $($present -join ', ')"
      $announced = $true
    }
    Start-Sleep -Milliseconds 1000
  }
  if ($present.Count -gt 0) {
    $procs = Get-GitReadyProcesses
    $stamp = Get-Date -Format 'yyyyMMddTHHmmss'
    $lines = @('', "STOP: cannot take the conch: a git lock file is still present after waiting $WaitSeconds s.")
    foreach ($p in $present) {
      $fi = Get-Item -LiteralPath $p -Force
      $age = [int]((Get-Date) - $fi.LastWriteTime).TotalSeconds
      $lines += ('  {0}  ({1} bytes, last written {2:yyyy-MM-dd HH:mm:ss}, {3} s ago)' -f $p, $fi.Length, $fi.LastWriteTime, $age)
    }
    if ($procs.Count -eq 0) {
      $lines += ''
      $lines += 'It looks STALE (a conch nobody holds): no git process is running on this computer.'
      $lines += 'Usual cause: a cloud thread ran git over the mount and could not unlink its lock.'
      $lines += 'Move it aside (house rule: move, do not delete), then re-run this script:'
    } else {
      $lines += ''
      $lines += 'git IS running on this computer, so the lock may be live:'
      $lines += $procs
      $lines += 'Wait for it to finish (or close the program that started it) and re-run.'
      $lines += 'Only if you are sure none of those is working in this repo, move the lock aside:'
    }
    foreach ($p in $present) {
      $lines += "  Move-Item -LiteralPath '$p' -Destination '$p.stale-$stamp'"
    }
    throw ($lines -join [Environment]::NewLine)
  }

  # 3. Half-finished history operations.
  $ops = [ordered]@{
    'rebase-merge'     = 'a rebase (git rebase --continue, or --abort to abandon it)'
    'rebase-apply'     = 'a rebase or git am (git rebase --continue / git am --continue, or --abort)'
    'MERGE_HEAD'       = 'a merge (commit it, or git merge --abort)'
    'CHERRY_PICK_HEAD' = 'a cherry-pick (git cherry-pick --continue, or --abort)'
    'REVERT_HEAD'      = 'a revert (git revert --continue, or --abort)'
    'BISECT_LOG'       = 'a bisect (git bisect reset when done)'
  }
  $busy = @()
  foreach ($k in $ops.Keys) {
    if (Test-Path -LiteralPath (Get-GitReadyPath $k)) { $busy += "  $k -> $($ops[$k])" }
  }
  if ($busy.Count -gt 0) {
    throw ((@('STOP: cannot take the conch: a git operation is half finished in this repo:') + $busy +
      @('Find out who started it before you continue or abort it; another session may own it.')) -join [Environment]::NewLine)
  }

  # 4. Branch.
  $cur = (& git rev-parse --abbrev-ref HEAD).Trim()
  if ($cur -eq 'HEAD') { throw "STOP: HEAD is detached; expected branch '$Branch'. Run: git switch $Branch" }
  if ($cur -ne $Branch) { throw "STOP: on branch '$cur'; expected '$Branch'. Do not switch branches in a shared tree without asking who is on '$cur'." }

  # 5. Lane work: own branch, own worktree.
  if ($Lane) {
    if (-not (Test-LaneBranchName $Branch)) {
      throw "STOP: '$Branch' is not a lane branch. Use <agent>/<lane>, for example claude/aif-187-ollama-rulings (not development, main, codex/work, promote/* or promotion/*)."
    }
    $gitDir = [System.IO.Path]::GetFullPath((& git rev-parse --absolute-git-dir).Trim())
    $common = (& git rev-parse --git-common-dir).Trim()
    if (-not [System.IO.Path]::IsPathRooted($common)) { $common = Join-Path (Get-Location).Path $common }
    $common = [System.IO.Path]::GetFullPath($common)
    if ($gitDir.TrimEnd('\', '/') -eq $common.TrimEnd('\', '/')) {
      throw "STOP: $Repo is the main worktree. Lane work happens in its own linked worktree (git worktree add), never in the shared tree."
    }
  }

  $top = (& git rev-parse --show-toplevel).Trim()
  Write-Host "conch: TAKEN: $top on $Branch; no lock files; no rebase/merge/cherry-pick in progress."
}

function Assert-StagedOnly {
  [CmdletBinding()]
  param(
    [Parameter(Mandatory)][AllowEmptyCollection()][string[]]$Allowed,
    [string]$Label = ''
  )
  $norm = { param($s) ($s -replace '\\', '/').Trim() }
  $allow = @($Allowed | ForEach-Object { & $norm $_ })
  $hdr = '--- git diff --cached --name-status' + $(if ($Label) { " ($Label)" } else { '' }) + ' ---'
  Write-Host $hdr
  $staged = @(& git -c core.quotePath=false diff --cached --name-status)
  if ($staged.Count -eq 0) { Write-Host '(nothing staged)' } else { $staged | ForEach-Object { Write-Host $_ } }
  $foreign = @()
  foreach ($line in $staged) {
    $fields = $line -split "`t"
    if ($fields.Count -lt 2) { continue }
    foreach ($path in $fields[1..($fields.Count - 1)]) {
      $p = & $norm $path
      if ($p -and ($allow -notcontains $p)) { $foreign += $p }
    }
  }
  $foreign = @($foreign | Select-Object -Unique)
  if ($foreign.Count -gt 0) {
    throw ((@("STOP: foreign paths are staged ($Label). They belong to another session; this script will not commit them:") +
      ($foreign | ForEach-Object { "  $_" }) +
      @('Leave them alone. Ask that session, or unstage only with its owner''s OK.')) -join [Environment]::NewLine)
  }
  return ,$staged
}
