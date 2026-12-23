# @dottalk.file v1
# subsystem: coordination
# layer: launcher
# owns: root entry point for tools/git/pr_batch.py: join the ready pull requests into one, so there is one merge
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: .\PR-Batch.ps1
# invoked_by: the maintainer, or anyone landing work; no AI needed
# PR-Batch.ps1 -- join the ready pull requests into one batch pull request.
#
#   .\PR-Batch.ps1                          show what a batch would hold; changes nothing
#   .\PR-Batch.ps1 -Open                    open the batch pull request; it prints the one link to merge
#   .\PR-Batch.ps1 -Open -Replace 780 -Without 772
#                                           batch 780 failed because of 772: a new batch without it
#   .\PR-Batch.ps1 -Site [-Open]            the same for the x64base.com branch
#
# After merging a batch: .\Sync-Development.ps1. After merging a site batch, update
# D:\dev\x64base-site (git pull --ff-only) and review it there; publishing is separate.
#
# A thin wrapper (owner "Start with batches" 2026-12-22 PT): the rules are in
# tools/git/pr_batch.py. It never merges. It works in a scratch worktree, so the
# shared tree is not touched; -Open takes the conch, as New-LanePR.ps1 does.
[CmdletBinding()]
param(
  [switch]$Open,
  [switch]$Site,
  [string[]]$Without = @(),
  [int]$Replace = 0,
  [int]$MaxCode = 6,
  [string]$Repo = 'deraldg/x64base',
  [switch]$NoConch,
  [switch]$RequireConch
)
$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
$root = $PSScriptRoot
. (Join-Path $root 'tools/git/Assert-GitReady.ps1')
$py = Join-Path $root '.venv312\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $py)) { $py = 'python' }
$argsList = @((Join-Path $root 'tools/git/pr_batch.py'), '--root', $root, '--repo', $Repo, '--max-code', $MaxCode)
if ($Without.Count -gt 0) { $argsList += @('--without') + $Without }
if ($Replace) { $argsList += @('--replace', $Replace) }
if ($Open) { $argsList += '--open' }
if ($Site) {
  $argsList += @('--base', 'site')
  # A publish holds the site conch; no answer from the daemon means no hold (as PR-Queue.ps1).
  try {
    $r = Invoke-ConchLine -Line 'STATUS git:x64base-site' -Cred (Get-ConchCredential) -TimeoutMs 5000
    if ($r.Error) { throw $r.Error }
    $held = @($r.Lines | Where-Object { $_ -match '^git:x64base-site HELD ' })
    if ($held.Count -gt 0) { $argsList += @('--site-hold', "$(Get-ConchField $held[0] 'holder') holds the site conch") }
  } catch { Write-Warning "site conch not checked: $($_.Exception.Message)" }
}
$rc = 1
try {
  if ($Open) {
    Assert-GitReady -Repo $root -Branch 'development' -Conch:(-not $NoConch) -RequireConch:$RequireConch -ConchReason 'PR-Batch'
  }
  $PSNativeCommandUseErrorActionPreference = $false
  & $py @argsList
  $rc = $LASTEXITCODE
} finally {
  if ($Open) { Release-Conch }
}
exit $rc
