# @dottalk.file v1
# subsystem: coordination
# layer: launcher
# owns: root entry point for tools/git/pr_queue.py, the local PR merge-order queue
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: .\PR-Queue.ps1 -Next
# invoked_by: the maintainer, before merging pull requests
# PR-Queue.ps1 -- which open pull request to merge next, and in what order.
#
#   .\PR-Queue.ps1                 the whole queue, recorded in the x64 tables
#   .\PR-Queue.ps1 -Next           only the one PR to merge now
#   .\PR-Queue.ps1 -Markdown       the queue as a Markdown table
#   .\PR-Queue.ps1 -NoRecord       read only; write nothing to the tables
#   .\PR-Queue.ps1 -Mode history   merged and closed PRs, read through SQLSEL
#   .\PR-Queue.ps1 -Mode judge     fill in how each earlier merge stood (once; later runs do it)
#   .\PR-Queue.ps1 -Mode check     the tables equal their log CSVs
#   .\PR-Queue.ps1 -Mode rebuild   rebuild the tables from the log CSVs
#
# A thin wrapper (owner ask 2026-12-16): the logic, the ordering rules and the
# ledger notes live in tools/git/pr_queue.py. It only reads GitHub (gh api
# GET); it never merges. The ledger (SYSQRUN, SYSQITEM, SYSQDONE, QUEUE = 'pr';
# shared with .\Dev-Queue.ps1 since AIF-208 Q4) lives in
# dottalkpp\data\metadata\reports and is rebuilt with the staged engine
# dottalkpp\bin\dottalkpp.exe (run .\datarun.ps1 once after a build to stage it).
[CmdletBinding()]
param(
  [ValidateSet('show', 'rebuild', 'check', 'history', 'judge')][string]$Mode = 'show',
  [switch]$Next,
  [switch]$Markdown,
  [switch]$Json,
  [switch]$NoRecord,
  [string]$Repo = 'deraldg/x64base',
  [string]$Exe
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$py = Join-Path $root '.venv312\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $py)) { $py = 'python' }
$argsList = @((Join-Path $root 'tools/git/pr_queue.py'), $Mode, '--repo', $Repo, '--root', $root)
if ($Next) { $argsList += '--next' }
if ($Markdown) { $argsList += '--markdown' }
if ($Json) { $argsList += '--json' }
if ($NoRecord) { $argsList += '--no-record' }
if ($Exe) { $argsList += @('--exe', $Exe) }
if ($Mode -eq 'show') {
  # While someone holds the site conch (a publish, usually), site PRs wait
  # (owner "yea" 2026-12-22). Read-only; no answer from the daemon means no hold.
  $hold = & {
    try {
      . (Join-Path $root 'tools/git/Assert-GitReady.ps1')
      $r = Invoke-ConchLine -Line 'STATUS git:x64base-site' -Cred (Get-ConchCredential) -TimeoutMs 5000
      if ($r.Error) { throw $r.Error }
      foreach ($l in $r.Lines) {
        if ($l -match '^git:x64base-site HELD ') { "$(Get-ConchField $l 'holder') holds the site conch ($(Get-ConchField $l 'session'))" }
      }
    } catch { Write-Warning "site conch not checked: $($_.Exception.Message)" }
  }
  if ($hold) { $argsList += @('--site-hold', "$hold") }
}
& $py @argsList
exit $LASTEXITCODE
