# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: registering the x64base Pass Runner scheduled task (ruling P-c: one new task)
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/passes/register_pass_runner.ps1 [-At 07:15] [-Unregister]
# invoked_by: the owner, once per machine, after the AIF-193 PR is merged
<#
.SYNOPSIS
  Register (or remove) the daily "x64base Pass Runner" task.

.DESCRIPTION
  Runs every due CHECK pass once a day:
      .venv312\Scripts\pythonw.exe tools\passes\run_passes.py run --due --notify-bbs --notify-email
  from the clone this script lives in. 07:15 by default: after the 06:00 Codex
  tracker and the 06:30 daily reports, and the morning after the 21:00 backup
  and the 21:30 Copilot bridge, so a failed night is reported the same morning.

  Same shape as the DotTalkDailyReports task (pythonw, working directory = the
  clone root, runs only when the user is logged on). No elevation needed.
  BBS posts go as member.svc.passes; until the owner mints its token
  (USER TOKEN member.svc.passes) the post is skipped and logged, and the email
  alert still goes.
#>
param(
    [string]$At = '07:15',
    [switch]$Unregister
)
$ErrorActionPreference = 'Stop'
$TaskName = 'x64base Pass Runner'

if ($Unregister) {
    Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
    Write-Host "Removed '$TaskName'."
    return
}

$root = (git -C $PSScriptRoot rev-parse --show-toplevel).Trim() -replace '/', '\'
$py = Join-Path $root '.venv312\Scripts\pythonw.exe'
if (-not (Test-Path $py)) { throw "No venv interpreter at $py (run make_venv.ps1 first)." }
if (-not (Test-Path (Join-Path $root 'tools\passes\run_passes.py'))) {
    throw "tools\passes\run_passes.py is not in $root -- merge the AIF-193 PR and sync first."
}

$action = New-ScheduledTaskAction -Execute $py `
    -Argument 'tools\passes\run_passes.py run --due --notify-bbs --notify-email' `
    -WorkingDirectory $root
$trigger = New-ScheduledTaskTrigger -Daily -At $At
$settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -ExecutionTimeLimit (New-TimeSpan -Minutes 30)
Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Settings $settings `
    -Description 'AIF-193 scheduled maintenance passes: runs every due CHECK pass, logs to SYSPASSRUN, alerts on a new FAIL.' `
    -Force | Out-Null

Get-ScheduledTask -TaskName $TaskName | Select-Object TaskName, State
Write-Host "Registered '$TaskName' daily at $At from $root. Try it now: Start-ScheduledTask -TaskName '$TaskName'"
