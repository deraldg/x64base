# @dottalk.file v1
# subsystem: documentation
# layer: helper
# owns: one-command HELP store refresh: lane worktree from origin/development, the full-stack driver's helpstore stage, commit, pull request
# project: project.x64base.runtime
# lane: DQ-0069
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/fullstack_docs/Rebuild-HelpStore.ps1 [-DryRun]
# invoked_by: owner, after a PR that changes usage contracts merges
<#
.SYNOPSIS
  Rebuild the published HELP store from origin/development and open a PR with it.

.DESCRIPTION
  The rebuild itself is not here. run_fullstack_docs.py --stages helpstore
  builds the engine, runs both CMDHELP builds over src, include and bindings,
  and requires clean contract drift, no lost help and a fresh fingerprint. This
  script adds only what the driver leaves to a person: the worktree before it,
  and the commit and PR after it.

  It never builds in, or writes to, the shared tree's files. The commit carries
  only tracked files under dottalkpp/data/help; anything else is reported.
  A cold build of the engine is part of it, because the worktree is new.
  When the store does not move, nothing is committed and no PR is opened.

  -DryRun prints the plan and changes nothing.
#>
[CmdletBinding()]
param(
  [string]$Root = 'D:\code\ccode',
  [string]$WorktreeRoot = 'D:\code\ccode.worktrees',
  [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$lane = "claude/help-store-$stamp"
$wt = Join-Path $WorktreeRoot ($lane -replace '/', '-')
$logDir = Join-Path $Root 'tmp'
$transcript = Join-Path $logDir "help_store_$stamp.log"
$verdicts = [ordered]@{}
$failed = $false

New-Item -ItemType Directory -Force -Path $logDir | Out-Null
Start-Transcript -Path $transcript | Out-Null
try {
  . (Join-Path $Root 'tools/git/Assert-GitReady.ps1')
  Assert-GitReady -Repo $Root
  $verdicts['Git ready'] = 'PASS'

  $py = Join-Path $Root '.venv312/Scripts/python.exe'
  $vcpkg = Join-Path $Root 'build/vcpkg_installed'
  foreach ($p in $py, $vcpkg) { if (-not (Test-Path -LiteralPath $p)) { throw "STOP: missing $p" } }

  if ($DryRun) {
    Write-Host "DRY RUN: would add worktree $wt on $lane from origin/development,"
    Write-Host '  run run_fullstack_docs.py --stages helpstore there, commit dottalkpp/data/help, open a PR.'
    $verdicts['Dry run'] = 'PASS (nothing changed)'
    return
  }

  git -C $Root fetch --quiet origin development
  $sha = (git -C $Root rev-parse --short=9 origin/development).Trim()
  New-Item -ItemType Directory -Force -Path $WorktreeRoot | Out-Null
  git -C $Root worktree add --no-track -b $lane $wt origin/development
  $verdicts['Worktree'] = "PASS ($sha)"

  Write-Host 'Building the engine and the HELP store (cold build, quiet until it ends)...'
  $driver = Join-Path $wt 'tools/fullstack_docs/run_fullstack_docs.py'
  $PSNativeCommandUseErrorActionPreference = $false
  & $py $driver --worktree $wt --base $sha --branch $lane --stages helpstore --vcpkg-installed ($vcpkg -replace '\\', '/') --run-id $stamp --python $py | Out-Host
  $rc = $LASTEXITCODE
  $PSNativeCommandUseErrorActionPreference = $true
  $report = Join-Path $wt "tmp/fullstack_run/$stamp/helpstore/report.md"
  if (Test-Path -LiteralPath $report) { Get-Content -LiteralPath $report | Out-Host }
  if ($rc -ne 0) { throw "STOP: the helpstore stage did not pass (exit $rc); read $report" }
  $verdicts['HELP store rebuilt'] = 'PASS'

  $status = @(git -C $wt --no-pager status --porcelain -uall)
  $new = @($status | Where-Object { $_ -match '^\?\? "?dottalkpp/data/help/' })
  if ($new.Count -gt 0) { throw "STOP: the rebuild left untracked files in the store: $($new -join ', ')" }
  $changed = @($status | Where-Object { $_ -match '^ M "?dottalkpp/data/help/' } | ForEach-Object { $_.Substring(3).Trim('"') })
  $other = @($status | Where-Object { $_ -notmatch 'dottalkpp/data/help/' })
  if ($other.Count -gt 0) { Write-Host 'Other files the run touched (not committed):'; $other | Out-Host }
  if (@($changed | Where-Object { $_ -match '\.db[ft]$' }).Count -eq 0) {
    $verdicts['Pull request'] = 'NOT NEEDED (the store did not change)'
    return
  }

  $msg = Join-Path $wt "tmp/fullstack_run/$stamp/commit_message.txt"
  Set-Content -LiteralPath $msg -Encoding ascii -Value @"
data(help): rebuild the HELP store at $sha

Rebuilt by tools/fullstack_docs/Rebuild-HelpStore.ps1 in a clean worktree of
origin/development $sha (Windows, MSVC Release, preset pro-md), through the
full-stack driver's helpstore stage: contract drift CLEAN, help_store_check
clean, producer fingerprint stamped. No source file changes.
"@
  Set-Location -LiteralPath $wt
  [void](Assert-StagedOnly -Allowed $changed -Label 'help store, before add')
  git add -- $changed
  [void](Assert-StagedOnly -Allowed $changed -Label 'help store, after add')
  $env:X64BASE_ALLOW_DATA = '1'
  try { git commit -q -F $msg } finally { Remove-Item Env:\X64BASE_ALLOW_DATA -ErrorAction SilentlyContinue }
  $verdicts['Commit'] = "PASS ($($changed.Count) files)"

  & (Join-Path $Root 'tools/git/New-LanePR.ps1') -Lane $lane -PushOnly -AllowData $changed -Source $Root -WorktreeRoot $WorktreeRoot | Out-Host
  $verdicts['Pull request'] = 'PASS (link above)'
}
catch {
  $failed = $true
  $verdicts['Script stopped'] = "FAIL ($($_.Exception.Message))"
}
finally {
  Set-Location -LiteralPath $Root
  Write-Host ''
  Write-Host '==== HELP store rebuild summary ===='
  foreach ($k in $verdicts.Keys) { Write-Host ('{0,-24} {1}' -f $k, $verdicts[$k]) }
  if (Test-Path -LiteralPath $wt) { Write-Host "Build worktree kept: $wt" }
  Write-Host "Full log: $transcript"
  Stop-Transcript | Out-Null
}
if ($failed) { exit 1 }
