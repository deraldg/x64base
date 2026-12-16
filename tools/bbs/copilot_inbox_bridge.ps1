# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: the scheduled entry for the Copilot BBS bridge (runs back then out, logs, keeps 30 days)
# project: project.ai_systems.integration
# lane: AIF-191
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/bbs/copilot_inbox_bridge.ps1 [-DryRun] [-Register]
# invoked_by: scheduled task "x64base Copilot BBS Bridge" (daily 9:30 PM, after the 9 PM Grimwood backup)
<#
.SYNOPSIS
  Nightly run of tools/bbs/copilot_inbox_bridge.py (AIF-191 part C).
.DESCRIPTION
  Runs "both --apply" (back first, so answers are filed before new mail goes
  out) and appends the output to %LOCALAPPDATA%\x64base\bridge\bridge.log.
  -DryRun runs without --apply. -Register creates or updates the scheduled
  task (current user, logon not required to be interactive, daily 21:30).
  The first real run only records the newest BBS post id; nothing older is
  ever sent to GitHub.
#>
[CmdletBinding()]
param(
  [switch]$DryRun,
  [switch]$Register
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$script = Join-Path $root 'tools\bbs\copilot_inbox_bridge.py'

if ($Register) {
  $pwsh = 'C:\Program Files\PowerShell\7\pwsh.exe'
  $action = New-ScheduledTaskAction -Execute $pwsh -Argument "-NoProfile -File `"$PSCommandPath`"" -WorkingDirectory $root
  $trigger = New-ScheduledTaskTrigger -Daily -At '21:30'
  $settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -ExecutionTimeLimit (New-TimeSpan -Minutes 30)
  Register-ScheduledTask -TaskName 'x64base Copilot BBS Bridge' -Action $action -Trigger $trigger -Settings $settings -Force | Out-Null
  Write-Host "registered: x64base Copilot BBS Bridge, daily 21:30 -> $PSCommandPath"
  return
}

$py = Join-Path $root '.venv312\Scripts\python.exe'
if (-not (Test-Path $py)) { $py = (Get-Command python -ErrorAction Stop).Source }
$logDir = Join-Path $env:LOCALAPPDATA 'x64base\bridge'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$log = Join-Path $logDir 'bridge.log'

$argv = @($script, 'both')
if (-not $DryRun) { $argv += '--apply' }
$stamp = (Get-Date).ToString('s')
$out = & $py @argv 2>&1 | Out-String
$rc = $LASTEXITCODE
Add-Content -LiteralPath $log -Value "=== $stamp rc=$rc dry=$([bool]$DryRun)`n$out"
Write-Host $out

# Keep the log to roughly the last 30 runs.
$lines = Get-Content -LiteralPath $log
$starts = @(for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -like '=== *') { $i } })
if ($starts.Count -gt 30) { $lines[$starts[-30]..($lines.Count - 1)] | Set-Content -LiteralPath $log }
exit $rc
