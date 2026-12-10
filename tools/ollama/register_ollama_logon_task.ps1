# @dottalk.file v1
# subsystem: host
# layer: helper
# owns: the logon task that starts both house Ollama servers with cloud off
# project: project.x64base.local_ai
# lane: AIF-187
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools\ollama\register_ollama_logon_task.ps1
# invoked_by: maintainer, once
<#
.SYNOPSIS
  Register (or remove) the scheduled task "x64base-Ollama-Start", which runs
  start_house_ollama.ps1 -Action Start -Target both at logon, so both house
  Ollama servers come up with cloud OFF every time (AIF-187 ruling O-a as
  amended: cloud optional at startup, default off).

.DESCRIPTION
  The task runs as the current user, not elevated, after a short delay so the
  WSL distro and the AFB-Ollama-Startup task are up first. Output goes to
  %LOCALAPPDATA%\x64base\ollama\logon-start.log. A cloud-on start stays a
  deliberate manual step:
    pwsh -NoProfile -File tools\ollama\start_house_ollama.ps1 -Action Stop -Target windows
    pwsh -NoProfile -File tools\ollama\start_house_ollama.ps1 -Action Start -Target windows -Cloud on

.EXAMPLE
  pwsh -NoProfile -File tools\ollama\register_ollama_logon_task.ps1
  pwsh -NoProfile -File tools\ollama\register_ollama_logon_task.ps1 -Unregister
#>
[CmdletBinding()]
param(
  [switch]$Unregister,
  [int]$DelaySeconds = 45
)
$ErrorActionPreference = 'Stop'
$TaskName = 'x64base-Ollama-Start'

if ($Unregister) {
  Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false -ErrorAction SilentlyContinue
  Write-Host "Removed $TaskName (if it existed)."
  return
}

$script = Join-Path $PSScriptRoot 'start_house_ollama.ps1'
if (-not (Test-Path $script)) { throw "STOP: $script not found." }
$pwsh = (Get-Command pwsh -ErrorAction Stop).Source
$logDir = Join-Path $env:LOCALAPPDATA 'x64base\ollama'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$log = Join-Path $logDir 'logon-start.log'

$cmd = "& '$script' -Action Start -Target both *> '$log'"
$action = New-ScheduledTaskAction -Execute $pwsh -Argument "-NoProfile -WindowStyle Hidden -Command `"$cmd`""
$user = "$env:USERDOMAIN\$env:USERNAME"
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $user
$trigger.Delay = 'PT{0}S' -f $DelaySeconds
$principal = New-ScheduledTaskPrincipal -UserId $user -LogonType Interactive -RunLevel Limited
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
  -ExecutionTimeLimit (New-TimeSpan -Minutes 10) -MultipleInstances IgnoreNew

Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Principal $principal `
  -Settings $settings -Description 'AIF-187: start both house Ollama servers (WSL 11434, Windows 11435) with cloud off' -Force | Out-Null

$t = Get-ScheduledTask -TaskName $TaskName
Write-Host "Registered $TaskName for $user, $DelaySeconds s after logon. State: $($t.State)."
Write-Host "Action: $pwsh $($t.Actions[0].Arguments)"
Write-Host "Log: $log"
