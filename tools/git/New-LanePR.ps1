# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: landing a lane as a pull request: worktree from origin/development, copy the named files, commit, gate table, push the lane branch, open the PR
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/git/New-LanePR.ps1 -Lane <agent>/<lane> -Files ... -MessageFile ... -DryRun
# invoked_by: commit scripts handed to the maintainer; Grimwood agents
<#
.SYNOPSIS
  Land a lane as a pull request into development (branch-and-PR workflow,
  owner ruling 2026-12-10; docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md).

.DESCRIPTION
  Replaces "commit on development in D:\code\ccode and push development".
  The edited files stay where they were written (the shared tree, by default);
  this script carries ONLY the named files into the lane's own worktree, so
  another session's staged or dirty work can never ride along.

    1. Takes the conch on the shared tree (locks, half-done ops, branch).
    2. Fetches origin/development.
    3. Creates (or reuses) the lane worktree under -WorktreeRoot, on branch
       -Lane cut from origin/development.
    4. Takes the conch again on the lane worktree with -Lane (lane name, linked
       worktree).
    5. Copies each -Files path from -Source into the worktree, removes each
       -Delete path, and stages exactly those (Assert-StagedOnly before and
       after).
    6. Commits. The managed pre-commit hook runs the role guard and
       prepush_gate.py, as on development.
       Then Assert-CommittedOnly reads the commit back and STOPS if it holds a
       path that was not named: the hook runs after the last staged check, and
       a file staged meanwhile would be committed too. Step 8 checks again.
    7. Builds the PR body with tools/git/pr_gate_table.py. A red gate STOPS
       here: the commit stays local and nothing is pushed.
    8. Pushes the lane branch (the pre-push hook checks the development-topic
       role) and opens the PR with gh, assigned to the owner. Without gh it
       prints the compare URL and the body file instead.

  The PR body opens with the merge note (tools/git/merge_note.py; owner "yes"
  2026-12-22 PT): safe to merge or not, the project, whether the lane adds a
  regression spec (measured), and what must merge first. -Project names the
  project (default x64base; LabTalk, ArcticTalk, ...). -NotYet "<why>" makes the
  note say "not yet: <why>".

  -DependsOn names open PRs that must merge before this one (for example
  -DependsOn 291,292). They become the note's "Depends-on: #N" line, which tools/git/pr_queue.py (.\PR-Queue.ps1) reads to put this PR
  after them in the merge queue. A lane cut from another lane's branch
  (-Base claude/<other-lane>) is ordered after that PR without it; say it
  anyway. Added 2026-12-16 (owner ask: merge PRs from several AIs in order).

  -Item names the dev-queue items this PR delivers (for example -Item DQ-0012
  or -Item DQ-0012,DQ-0013). Each becomes an "Item: DQ-nnnn" line. tools/git/dev_queue.py (.\Dev-Queue.ps1) reads it: while
  the PR is open the item shows DOING, and once it merges the item leaves the
  queue as done (AIF-208, ruling DQ-g). Set STATUS done in
  coordination\DEV_QUEUE.csv in the same PR when you can.

  -PushOnly resumes after a red gate was fixed: the lane worktree already
  holds the commits, so it skips steps 3 to 6 and runs the gate, the push and
  the PR. -Files and -Delete are then not needed. Without them there is no list
  to check the lane's files against, and the script says so and prints them. Give
  the lane's whole list to have the push stopped on any other path.

  -AllowData names data fixtures (a .dbf, .dtx, ... the gate reports as
  "data/runtime fixtures staged", exit 3) that the lane commits ON PURPOSE.
  Every path must also be in -Files. The acknowledgement is scoped: it is set
  (X64BASE_ALLOW_DATA=1, which prepush_gate.py reads) only around this
  script's commit and gate-table run, only after Assert-StagedOnly has shown
  that nothing but the named files is staged, and the PR body lists the paths.
  Added 2026-12-10: the accomplishments-ledger lane tracks x64 tables, and
  without a way to say so the hook stopped its commit with exit 3.
  -DryRun stops after step 4's checks and prints the plan: worktree, branch,
  each file with its size, the commit message, the PR title. It creates no
  worktree and writes nothing.

  Merging the PR is the owner's approval. After the merge run
  Sync-Development.ps1 (clone root) to bring D:\code\ccode up to date.

.EXAMPLE
  pwsh -NoProfile -File D:\code\ccode\tools\git\New-LanePR.ps1 `
    -Lane 'claude/aif-187-ollama-rulings' -Aif 'AIF-187' `
    -Files 'docs/maintenance/X.md','labtalk/registries/projects.yaml' `
    -MessageFile "$env:TEMP\aif187_msg.txt" -DryRun
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory)][string]$Lane,
  [string[]]$Files = @(),
  [string[]]$Delete = @(),
  [string]$Message,
  [string]$MessageFile,
  [string]$Title,
  [string]$Aif = '',
  [string]$Notes = '',
  [string]$Project = 'x64base',
  [string]$NotYet = '',
  [string[]]$DependsOn = @(),
  [string[]]$Item = @(),
  [string]$NotesFile,
  [string[]]$GateRow = @(),
  [string]$Source = 'D:\code\ccode',
  [string]$WorktreeRoot = 'D:\code\ccode.worktrees',
  [string]$Base = 'development',
  [string]$Owner = 'deraldg',
  [string]$RepoSlug = 'deraldg/x64base',
  [switch]$PushOnly,
  [string[]]$AllowData = @(),
  [switch]$NoConch,
  [switch]$RequireConch,
  [switch]$DryRun
)

$env:GIT_PAGER = 'cat'
. (Join-Path $Source 'tools/git/Assert-GitReady.ps1')

if ($MessageFile) { $Message = Get-Content -LiteralPath $MessageFile -Raw }
if ($PushOnly -and [string]::IsNullOrWhiteSpace($Message)) {
  $wt0 = Join-Path $WorktreeRoot ($Lane -replace '[\\/]', '-')
  if (Test-Path -LiteralPath $wt0) { $Message = (git -C $wt0 log -1 --format=%B) -join "`n" }
}
if ([string]::IsNullOrWhiteSpace($Message)) { throw 'STOP: give -Message or -MessageFile.' }
if ($NotesFile) { $Notes = Get-Content -LiteralPath $NotesFile -Raw }
if (-not $Title) { $Title = ($Message -split "`r?`n")[0].Trim() }
if (-not (Test-LaneBranchName $Lane)) {
  throw "STOP: '$Lane' is not a lane branch. Use <agent>/<lane>, for example claude/aif-187-ollama-rulings."
}

# `pwsh -File` passes `-Files a,b` as ONE string, so split on commas here.
$norm = { param($p) ($p -replace '\\', '/').Trim().TrimStart('/') }
$Files = @($Files | ForEach-Object { $_ -split ',' } | Where-Object { $_.Trim() } | ForEach-Object { & $norm $_ })
$Delete = @($Delete | ForEach-Object { $_ -split ',' } | Where-Object { $_.Trim() } | ForEach-Object { & $norm $_ })
if (-not $PushOnly -and $Files.Count -eq 0 -and $Delete.Count -eq 0) { throw 'STOP: name at least one -Files or -Delete path (or use -PushOnly).' }
$all = @($Files + $Delete)
# -DependsOn 291,292 also arrives as one string under pwsh -File; accept #291 too.
$dependsNums = @($DependsOn | ForEach-Object { $_ -split '[,\s]+' } | ForEach-Object { $_.Trim().TrimStart('#') } | Where-Object { $_ })
$badDep = @($dependsNums | Where-Object { $_ -notmatch '^\d+$' })
if ($badDep.Count -gt 0) { throw "STOP: -DependsOn takes PR numbers, not: $($badDep -join ', ')" }
# -Item DQ-0012,DQ-0013: the dev-queue items this PR delivers (AIF-208, DQ-g).
$itemIds = @($Item | ForEach-Object { $_ -split '[,\s]+' } | ForEach-Object { $_.Trim().ToUpper() } | Where-Object { $_ })
$badItem = @($itemIds | Where-Object { $_ -notmatch '^DQ-\d{4}$' })
if ($badItem.Count -gt 0) { throw "STOP: -Item takes dev-queue ids like DQ-0012, not: $($badItem -join ', ')" }
$itemLines = @($itemIds | Sort-Object -Unique | ForEach-Object { "Item: $_" })
$normPath = { param($x) ($x -replace '\\', '/').Trim() }
$undeclared = if ($PushOnly) { @() } else { @($AllowData | Where-Object { @($Files | ForEach-Object { & $normPath $_ }) -notcontains (& $normPath $_) }) }
if ($undeclared.Count -gt 0) {
  throw ("STOP: -AllowData names paths that are not in -Files:" + [Environment]::NewLine +
    (($undeclared | ForEach-Object { "  $_" }) -join [Environment]::NewLine))
}

$py = Join-Path $Source '.venv312/Scripts/python.exe'
if (-not (Test-Path -LiteralPath $py)) { $py = 'python' }
$gh = Get-Command gh -ErrorAction SilentlyContinue

# 1. The shared tree: a worktree add writes to its .git, so take its conch:
# the BBS lease for the repository (AIF-195; -NoConch skips it, -RequireConch
# stops if the daemon cannot grant it), then the local lock checks.
# Everything after this runs inside try/finally so the lease is given back.
Assert-GitReady -Repo $Source -Branch $Base -Conch:(-not $NoConch) -RequireConch:$RequireConch -ConchReason "New-LanePR $Lane"
try {
git -C $Source fetch --quiet origin $Base
$baseRef = "origin/$Base"
$baseSha = (git -C $Source rev-parse --short $baseRef).Trim()

# 2. Every named file must exist in the source tree (deletes must not).
$missing = @($Files | Where-Object { -not (Test-Path -LiteralPath (Join-Path $Source $_) -PathType Leaf) })
if ($missing.Count -gt 0) { throw ("STOP: not found in ${Source}:`n" + ($missing | ForEach-Object { "  $_" } | Out-String)) }

$wt = Join-Path $WorktreeRoot ($Lane -replace '[\\/]', '-')
$PSNativeCommandUseErrorActionPreference = $false
git -C $Source show-ref --verify --quiet "refs/heads/$Lane"; $branchExists = ($LASTEXITCODE -eq 0)
$PSNativeCommandUseErrorActionPreference = $true

Write-Host ''
Write-Host "lane      : $Lane"
if ($AllowData.Count -gt 0) { Write-Host "data ack  : $($AllowData -join ', ')" }
Write-Host "worktree  : $wt $(if (Test-Path -LiteralPath $wt) { '(exists, reused)' } elseif ($branchExists) { '(new, on existing local branch)' } else { "(new, cut from $baseRef @ $baseSha)" })"
Write-Host "title     : $Title"
Write-Host "AIF       : $(if ($Aif) { $Aif } else { '(none given)' })"
Write-Host "gh        : $(if ($gh) { $gh.Source } else { 'NOT FOUND -- the script will print the compare URL instead' })"
Write-Host 'files     :'
foreach ($f in $Files) { Write-Host ('  copy    {0}  ({1} bytes)' -f $f, (Get-Item -LiteralPath (Join-Path $Source $f)).Length) }
foreach ($f in $Delete) { Write-Host "  delete  $f" }
Write-Host "project   : $Project"
if ($dependsNums.Count -gt 0) { Write-Host "depends   : #$($dependsNums -join ', #') (merge queue: .\PR-Queue.ps1)" }
if ($itemLines.Count -gt 0) { Write-Host "items     : $($itemIds -join ', ') (.\Dev-Queue.ps1)" }
Write-Host '--- commit message ---'
Write-Host $Message.TrimEnd()
Write-Host '----------------------'

if ($DryRun) {
  Write-Host 'DRY RUN OK: no worktree created, nothing copied, committed or pushed.'
  return
}

# 3. The lane worktree.
if ($PushOnly) {
  if (-not (Test-Path -LiteralPath $wt)) { throw "STOP: -PushOnly needs the lane worktree, and $wt does not exist." }
  Assert-GitReady -Repo $wt -Branch $Lane -Lane -Conch:(-not $NoConch) -RequireConch:$RequireConch
} else {
  if (-not (Test-Path -LiteralPath $wt)) {
    New-Item -ItemType Directory -Force -Path $WorktreeRoot | Out-Null
    if ($branchExists) { git -C $Source worktree add $wt $Lane }
    else { git -C $Source worktree add --no-track -b $Lane $wt $baseRef }
  }
  Assert-GitReady -Repo $wt -Branch $Lane -Lane -Conch:(-not $NoConch) -RequireConch:$RequireConch

  # 4. Carry exactly the named files.
  [void](Assert-StagedOnly -Allowed $all -Label 'lane, before add')
  foreach ($f in $Files) {
    $dst = Join-Path $wt $f
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dst) | Out-Null
    Copy-Item -LiteralPath (Join-Path $Source $f) -Destination $dst -Force
  }
  if ($Files.Count -gt 0) { git -C $wt add -- $Files }
  foreach ($f in $Delete) {
    if (Test-Path -LiteralPath (Join-Path $wt $f)) { git -C $wt rm -q -- $f }
  }
  [void](Assert-StagedOnly -Allowed $all -Label 'lane, after add')

  $PSNativeCommandUseErrorActionPreference = $false
  git -C $wt diff --cached --quiet; $nothing = ($LASTEXITCODE -eq 0)
  $PSNativeCommandUseErrorActionPreference = $true
  if ($nothing) { throw "STOP: the named files are identical to $Lane already; nothing to commit." }

  # 5. Commit (pre-commit hook: role guard + prepush_gate).
  if ($AllowData.Count -gt 0) { $env:X64BASE_ALLOW_DATA = '1' }
  $msgFile = Join-Path ([System.IO.Path]::GetTempPath()) ("lane_msg_{0}.txt" -f ([guid]::NewGuid().ToString('N')))
  Set-Content -LiteralPath $msgFile -Value $Message -Encoding utf8NoBOM
  $since = (git -C $wt rev-parse HEAD).Trim()
  Assert-ConchHeld -Before 'git commit'
  git -C $wt commit -q -F $msgFile
  git -C $wt --no-pager log -1 --format='committed %h %s'
  Assert-CommittedOnly -Repo $wt -Since $since -Allowed $all -Label 'lane, after commit'
}

# 6. Gate table. A red gate stops before the push.
if ($AllowData.Count -gt 0) { $env:X64BASE_ALLOW_DATA = '1' }   # same scoped ack (also on -PushOnly)
$table = Join-Path ([System.IO.Path]::GetTempPath()) ("lane_gate_{0}.md" -f ([guid]::NewGuid().ToString('N')))
$gateArgs = @((Join-Path $Source 'tools/git/pr_gate_table.py'), '--base', $baseRef)
foreach ($r in $GateRow) { $gateArgs += @('--row', $r) }
Push-Location -LiteralPath $wt
try {
  $PSNativeCommandUseErrorActionPreference = $false
  $tableText = & $py @gateArgs
  $gateRc = $LASTEXITCODE
  $PSNativeCommandUseErrorActionPreference = $true
} finally { Pop-Location }
Remove-Item Env:\X64BASE_ALLOW_DATA -ErrorAction SilentlyContinue
$tableText | Write-Host
if ($gateRc -ne 0) {
  throw "STOP: the gate is red (exit $gateRc). The commit is in $wt on $Lane and was NOT pushed. Fix it there, commit again there, and re-run with -PushOnly."
}

# 7. PR body, opened by the merge note.
$noteArgs = @((Join-Path $Source 'tools/git/merge_note.py'), '--project', $Project, '--base', $baseRef)
if ($dependsNums.Count -gt 0) { $noteArgs += @('--depends-on') + $dependsNums }
if ($NotYet) { $noteArgs += @('--not-yet', $NotYet) }
Push-Location -LiteralPath $wt
try {
  $PSNativeCommandUseErrorActionPreference = $false
  $noteText = & $py @noteArgs
  $noteRc = $LASTEXITCODE
  $PSNativeCommandUseErrorActionPreference = $true
} finally { Pop-Location }
if ($noteRc -ne 0) { throw "STOP: merge_note.py failed (exit $noteRc). Nothing was pushed; fix it and re-run with -PushOnly." }
$noteText | Write-Host
$bodyFile = Join-Path ([System.IO.Path]::GetTempPath()) ("lane_pr_{0}.md" -f ([guid]::NewGuid().ToString('N')))
$msgBody = (($Message -split "`r?`n") | Select-Object -Skip 1) -join "`n"
$fileList = @(git -C $wt -c core.quotePath=false diff --name-status "$baseRef...HEAD" |
  ForEach-Object { $f = $_ -split "`t"; "- $($f[0]) ``$($f[-1])``" })
$body = @(
  ($noteText -join "`n"),
  '',
  "Lane ``$Lane``$(if ($Aif) { ", $Aif" }). **Do not merge without owner review.**",
  '',
  $(if ($itemLines.Count -gt 0) { ($itemLines -join "`n") + "`n" } else { '' }),
  '## What and why',
  $(if ($msgBody.Trim()) { $msgBody.Trim() } else { $Title }),
  '',
  $(if ($AllowData.Count -gt 0) { "Data fixtures committed on purpose (-AllowData): " + (($AllowData | ForEach-Object { "``$_``" }) -join ', ') + [Environment]::NewLine } else { '' }),
  '## Gate results',
  ($tableText -join "`n"),
  '',
  '## Files',
  ($fileList -join "`n"),
  '',
  '## Notes for the reviewer',
  $(if ($Notes.Trim()) { $Notes.Trim() } else { '- None.' }),
  '',
  'Merge with a merge commit (the only method enabled), so the commit hashes cited in docs survive. After merging, run .\Sync-Development.ps1 from D:\code\ccode on Grimwood.'
) -join "`n"
Set-Content -LiteralPath $bodyFile -Value $body -Encoding utf8NoBOM

# 8. Push the lane branch, open the PR. The committed files are checked once more:
# the gate table above takes a while, and -PushOnly comes here without step 5.
if ($PushOnly) { $since = (git -C $wt merge-base $baseRef HEAD).Trim() }
if ($all.Count -gt 0) {
  Assert-CommittedOnly -Repo $wt -Since $since -Allowed $all -Label 'lane, before push' -WholeLane:$PushOnly
} else {
  Write-Warning "-PushOnly without -Files or -Delete: the lane's files were not checked against a list. It pushes:$([Environment]::NewLine)$($fileList -join [Environment]::NewLine)"
}
Assert-ConchHeld -Before 'git push'
git -C $wt push -u origin $Lane
if ($gh) {
  $PSNativeCommandUseErrorActionPreference = $false
  $existing = (& gh pr list --repo $RepoSlug --head $Lane --state open --json url --jq '.[0].url' 2>$null)
  $PSNativeCommandUseErrorActionPreference = $true
  if ($existing) {
    Write-Host "PR already open, branch updated: $existing"
  } else {
    $url = (& gh pr create --repo $RepoSlug --base $Base --head $Lane --title $Title --body-file $bodyFile).Trim()
    Write-Host "PR opened: $url"
    $PSNativeCommandUseErrorActionPreference = $false
    & gh pr edit $url --add-assignee $Owner 2>$null | Out-Null
    $PSNativeCommandUseErrorActionPreference = $true
  }
} else {
  Write-Host "gh not found. Open the PR here: https://github.com/$RepoSlug/compare/$Base...$Lane`?expand=1"
  Write-Host "PR body: $bodyFile"
}
} finally { Release-Conch }
