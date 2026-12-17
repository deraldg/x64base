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
  Runs every due CHECK pass once a day, inside a HIDDEN console:
      conhost.exe --headless .venv312\Scripts\python.exe tools\passes\run_passes.py run --due --notify-bbs --notify-email
  from the clone this script lives in. 07:15 by default: after the 06:00 Codex
  tracker and the 06:30 daily reports, and the morning after the 21:00 backup
  and the 21:30 Copilot bridge, so a failed night is reported the same morning.

  Why a headless console and not pythonw (2026-12-17): the first scheduled run
  used pythonw, which has no console, so every console child (dottalkpp.exe,
  duckdb, git) opened a console window of its own -- dozens flashed up during
  the run. Several children died with 0xC000013A (STATUS_CONTROL_C_EXIT: their
  console was closed) or with empty stderr, failing four recipes and
  PASS.WORKTREE, while the same steps passed from a normal console the same
  morning. Under `conhost --headless` the runner and all its children share one
  console that is never shown, so nothing can pop up or be closed.
  If this Windows has no headless conhost, it falls back to pythonw and says so.

  Working directory = the clone root, runs only when the user is logged on
  (the email alert reads the user's Credential Manager). No elevation needed.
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
$py = Join-Path $root '.venv312\Scripts\python.exe'
if (-not (Test-Path $py)) { throw "No venv interpreter at $py (run make_venv.ps1 first)." }
$runArgs = 'tools\passes\run_passes.py run --due --notify-bbs --notify-email'

# Prove the headless console works here before relying on it: it must run a child
# and hand back that child's exit code.
$conhost = Join-Path $env:SystemRoot 'System32\conhost.exe'
$headless = $false
if (Test-Path $conhost) {
    $probe = Start-Process -FilePath $conhost -ArgumentList '--headless', 'cmd.exe', '/c', 'exit 7' `
        -Wait -PassThru -WindowStyle Hidden
    $headless = ($probe.ExitCode -eq 7)
}
if ($headless) {
    $exe = $conhost
    $arg = "--headless `"$py`" $runArgs"
    Write-Host "Using a hidden console: conhost --headless (probe exit 7 as expected)."
} else {
    $exe = Join-Path $root '.venv312\Scripts\pythonw.exe'
    $arg = $runArgs
    Write-Warning "conhost --headless is not available here; falling back to pythonw. Console children will open windows: do not close them during a run."
}
if (-not (Test-Path (Join-Path $root 'tools\passes\run_passes.py'))) {
    throw "tools\passes\run_passes.py is not in $root -- merge the AIF-193 PR and sync first."
}

$action = New-ScheduledTaskAction -Execute $exe -Argument $arg -WorkingDirectory $root
$trigger = New-ScheduledTaskTrigger -Daily -At $At
$settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -ExecutionTimeLimit (New-TimeSpan -Hours 2)
Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Settings $settings `
    -Description 'AIF-193 scheduled maintenance passes: runs every due CHECK pass, logs to SYSPASSRUN, alerts on a new FAIL.' `
    -Force | Out-Null

Get-ScheduledTask -TaskName $TaskName | Select-Object TaskName, State
Write-Host "Registered '$TaskName' daily at $At from $root. Try it now: Start-ScheduledTask -TaskName '$TaskName'"
