# @dottalk.file v1
# subsystem: coordination
# layer: launcher
# owns: root entry point for tools/git/dev_queue.py, the dev queue (what to work on next)
# project: project.coordination
# lane: AIF-208
# owner: member.derald
# status: candidate
# entry: .\Dev-Queue.ps1 -Next
# invoked_by: the maintainer and the agents, before picking up work
# Dev-Queue.ps1 -- what to work on next, and in what order.
#
#   .\Dev-Queue.ps1                    the whole queue, recorded in the x64 tables
#   .\Dev-Queue.ps1 -Next              only the one item to pick up now
#   .\Dev-Queue.ps1 -Next -Agent codex only small items with no deadline (Codex rule)
#   .\Dev-Queue.ps1 -All               also the open items that only wait for their next look
#   .\Dev-Queue.ps1 -Markdown          the queue as a Markdown table
#   .\Dev-Queue.ps1 -NoRecord          read only; write nothing to the tables
#   .\Dev-Queue.ps1 -Offline           do not ask GitHub about #N dependencies
#   .\Dev-Queue.ps1 -Mode lint         check coordination\DEV_QUEUE.csv
#   .\Dev-Queue.ps1 -Mode history      items that left the queue, read through SQLSEL
#   .\Dev-Queue.ps1 -Mode check        the tables equal their log CSVs
#   .\Dev-Queue.ps1 -Mode rebuild      rebuild the tables from the log CSVs
#
# A thin wrapper (AIF-208): the logic, the ordering rules and the ledger notes
# live in tools/git/dev_queue.py; the items live in coordination\DEV_QUEUE.csv
# (edited by pull request) and coordination\OPEN_ITEMS.md. The ledger (SYSQRUN,
# SYSQITEM, SYSQDONE) lives in dottalkpp\data\metadata\reports and is rebuilt
# with the staged engine dottalkpp\bin\dottalkpp.exe (run .\datarun.ps1 once
# after a build to stage it).
[CmdletBinding()]
param(
  [ValidateSet('show', 'lint', 'rebuild', 'check', 'history')][string]$Mode = 'show',
  [switch]$Next,
  [string]$Agent,
  [switch]$All,
  [switch]$Markdown,
  [switch]$Json,
  [switch]$NoRecord,
  [switch]$Offline,
  [string]$Repo = 'deraldg/x64base',
  [string]$Exe
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$py = Join-Path $root '.venv312\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $py)) { $py = 'python' }
$argsList = @((Join-Path $root 'tools/git/dev_queue.py'), $Mode, '--repo', $Repo, '--root', $root)
if ($Next) { $argsList += '--next' }
if ($Agent) { $argsList += @('--agent', $Agent) }
if ($All) { $argsList += '--all' }
if ($Markdown) { $argsList += '--markdown' }
if ($Json) { $argsList += '--json' }
if ($NoRecord) { $argsList += '--no-record' }
if ($Offline) { $argsList += '--offline' }
if ($Exe) { $argsList += @('--exe', $Exe) }
& $py @argsList
exit $LASTEXITCODE
