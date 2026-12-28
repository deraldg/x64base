# @dottalk.file v1
# subsystem: backup
# layer: tool
# owns: registering the "x64base Grimwood Backup" and "x64base Backup Catch-up" scheduled tasks
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools\backup_tools\register_backup_tasks.ps1 [-At 21:00] [-Plan]
# invoked_by: the owner (or a Remote Control session with his go), once per machine
<#
.SYNOPSIS
  Register the nightly backup and its hourly catch-up, both in a hidden console.

.DESCRIPTION
  x64base Grimwood Backup   daily at -At, as before, but in a console that is never
                            shown (tools\passes\run_hidden.vbs). On 2026-12-26 the run
                            ended with 0xC000013A, the code a closed console window
                            gives; a window that is not there cannot be closed.
  x64base Backup Catch-up   every hour: grimwood_backup.ps1 -CatchUp. It ends at once
                            when the last night has a whole run, and does not start on
                            battery. 2026-12-27: the battery ran out in mid-backup.

  Task Scheduler's own "start when available" covers a start that was missed, not a
  run that was cut off, so the second task is needed.

  The task as it was is saved first, in D:\backups\grimwood\logs. Put it back with:
    Register-ScheduledTask -TaskName 'x64base Grimwood Backup' -Xml (Get-Content <file> -Raw) -Force

  -Plan prints both tasks and registers nothing.
#>
param(
    [string]$At = '21:00',
    [string]$LogDir = 'D:\backups\grimwood\logs',
    [switch]$Plan
)
$ErrorActionPreference = 'Stop'
$Nightly = 'x64base Grimwood Backup'
$CatchUp = 'x64base Backup Catch-up'

$root = (git -C $PSScriptRoot rev-parse --show-toplevel).Trim() -replace '/', '\'
$script = Join-Path $root 'tools\backup_tools\grimwood_backup.ps1'
$vbs = Join-Path $root 'tools\passes\run_hidden.vbs'
$pf = if ($env:ProgramW6432) { $env:ProgramW6432 } else { $env:ProgramFiles }
$pwsh = Join-Path $pf 'PowerShell\7\pwsh.exe'
foreach ($f in $script, $vbs, $pwsh) { if (-not (Test-Path -LiteralPath $f)) { throw "missing: $f" } }

$wscript = Join-Path $env:SystemRoot 'System32\wscript.exe'
$run = "//B //Nologo `"$vbs`" `"$pwsh`" -NoProfile -ExecutionPolicy Bypass -File `"$script`""
$limit = New-TimeSpan -Hours 3
$jobs = @(
    @{ Name = $Nightly; Args = $run
       Trigger = New-ScheduledTaskTrigger -Daily -At $At
       Settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit $limit
       Text = 'Nightly off-disk backup (tools/backup_tools/grimwood_backup.ps1).' },
    @{ Name = $CatchUp; Args = "$run -CatchUp"
       Trigger = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(5) -RepetitionInterval (New-TimeSpan -Hours 1)
       Settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -DontStopIfGoingOnBatteries -MultipleInstances IgnoreNew -ExecutionTimeLimit $limit
       Text = 'Runs the nightly backup again when the last night has no whole run; ends at once otherwise.' }
)
if ($Plan) {
    foreach ($j in $jobs) { Write-Host "$($j.Name): $wscript $($j.Args)" }
    Write-Host 'Plan only: nothing registered.'
    return
}

$old = Get-ScheduledTask -TaskName $Nightly -ErrorAction SilentlyContinue
if ($old) {
    if ($old.State -eq 'Running') { throw "'$Nightly' is running now; run this again when it has finished." }
    $keep = Join-Path $LogDir ("task_before_{0}.xml" -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
    $old | Export-ScheduledTask | Set-Content -LiteralPath $keep -Encoding Unicode
    Write-Host "The task as it was: $keep"
}
foreach ($j in $jobs) {
    $action = New-ScheduledTaskAction -Execute $wscript -Argument $j.Args -WorkingDirectory $root
    Register-ScheduledTask -TaskName $j.Name -Action $action -Trigger $j.Trigger -Settings $j.Settings -Description $j.Text -Force | Out-Null
}
Get-ScheduledTask -TaskName $Nightly, $CatchUp | Select-Object TaskName, State
