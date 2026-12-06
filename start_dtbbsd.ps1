# @dottalk.file v1
# subsystem: bbs
# layer: launcher
# owns: start, stop and status of the BBS daemon dottalk_bbsd through its DotTalkBBSD scheduled task
# project: project.x64base.runtime
# lane: AIF-052
# owner: member.derald
# status: candidate
# entry: .\start_dtbbsd.ps1 start|stop|status
# invoked_by: manual
# start_dtbbsd.ps1 -- start, stop or report the BBS daemon (dottalk_bbsd).
#
#   .\start_dtbbsd.ps1 start    start the DotTalkBBSD scheduled task, wait for 127.0.0.1:8765
#   .\start_dtbbsd.ps1 stop     end the task AND kill the process (the task stop alone leaves it running)
#   .\start_dtbbsd.ps1 status   show the process and the listener; needs no elevation
#
# start and stop need an ELEVATED shell: the task starts the daemon at logon, so an
# unelevated shell can neither start the task nor end the process (CLAUDE.md, BBS daemon).

param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet('start', 'stop', 'status')]
    [string]$Action
)

$ErrorActionPreference = 'Stop'
$taskName = 'DotTalkBBSD'
$port     = 8765

function Test-Elevated {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    (New-Object Security.Principal.WindowsPrincipal $id).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Show-DaemonState {
    $procs = @(Get-Process dottalk_bbsd -ErrorAction SilentlyContinue)
    $listen = @(Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue)
    if ($procs.Count -eq 0) { Write-Host "dottalk_bbsd: not running" }
    foreach ($p in $procs) { Write-Host ("dottalk_bbsd: running, pid {0}, {1}" -f $p.Id, $p.Path) }
    if ($listen.Count -eq 0) { Write-Host "port ${port}: not listening" }
    foreach ($l in $listen) { Write-Host ("port {0}: listening on {1}, pid {2}" -f $port, $l.LocalAddress, $l.OwningProcess) }
    $task = Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
    if ($task) { Write-Host ("task {0}: {1}" -f $taskName, $task.State) } else { Write-Host "task ${taskName}: not registered" }
    return ($procs.Count -gt 0)
}

if ($Action -eq 'status') {
    [void](Show-DaemonState)
    exit 0
}

if (-not (Test-Elevated)) {
    Write-Host "start_dtbbsd: '$Action' needs an ELEVATED PowerShell (Run as administrator)." -ForegroundColor Red
    Write-Host "  The daemon runs from a logon task, so an unelevated shell gets 'Access is denied'."
    Write-Host "  'status' works without elevation."
    exit 1
}

if ($Action -eq 'start') {
    if (@(Get-Process dottalk_bbsd -ErrorAction SilentlyContinue).Count -gt 0) {
        Write-Host "start_dtbbsd: already running."
        [void](Show-DaemonState)
        exit 0
    }
    Start-ScheduledTask -TaskName $taskName
    $deadline = (Get-Date).AddSeconds(20)
    while ((Get-Date) -lt $deadline) {
        if (@(Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue).Count -gt 0) { break }
        Start-Sleep -Milliseconds 500
    }
    $up = Show-DaemonState
    if (-not $up) {
        Write-Host "start_dtbbsd: the task started but no dottalk_bbsd process is running. See D:\code\_bbsd_logs\bbsd.log" -ForegroundColor Red
        exit 2
    }
    exit 0
}

if ($Action -eq 'stop') {
    Stop-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
    Get-Process dottalk_bbsd -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Seconds 1
    $still = Show-DaemonState
    if ($still) {
        Write-Host "start_dtbbsd: dottalk_bbsd is STILL running." -ForegroundColor Red
        exit 2
    }
    Write-Host "start_dtbbsd: stopped. Restart with: .\start_dtbbsd.ps1 start"
    exit 0
}
