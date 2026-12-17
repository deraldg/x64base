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
  If headless conhost does not work, tools\passes\run_hidden.vbs does the same job
  through wscript (a console started with window style 0); pythonw is the last resort,
  and the script prints each probe's result so a fallback says why.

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

# Pick a launcher that gives the runner ONE HIDDEN console its children share, and prove
# it here before relying on it: each must run a child and hand back its exit code (7).
#   1. conhost.exe --headless          (Windows 10 1809+; undocumented flag)
#   2. wscript.exe run_hidden.vbs      (WshShell.Run with window style 0: a console that
#                                       exists but is never shown; works on every Windows)
#   3. pythonw.exe                     (no console at all: children pop windows -- last resort)
# 2026-12-17 on Grimwood the conhost probe failed and the old script fell straight to
# pythonw. Likely cause: Grimwood's default pwsh is 32-bit, and a 32-bit process asking
# for System32\conhost.exe is redirected to SysWOW64, which has none. The probe now asks
# through Sysnative from a 32-bit shell, and says why it failed instead of only that it did.
$is32on64 = (-not [Environment]::Is64BitProcess) -and [Environment]::Is64BitOperatingSystem
$sysDir = if ($is32on64) { Join-Path $env:SystemRoot 'Sysnative' } else { Join-Path $env:SystemRoot 'System32' }
$taskSys = Join-Path $env:SystemRoot 'System32'      # Task Scheduler runs native: no redirection
Write-Host ("Shell: {0}-bit pwsh on {1}-bit Windows {2}" -f ($(if ([Environment]::Is64BitProcess) {64} else {32})),
    ($(if ([Environment]::Is64BitOperatingSystem) {64} else {32})), [Environment]::OSVersion.Version)

function Test-Launcher([string]$file, [string[]]$argList, [string]$name) {
    if (-not (Test-Path $file)) { Write-Host "  probe $name : $file not found"; return $false }
    try {
        $p = Start-Process -FilePath $file -ArgumentList $argList -Wait -PassThru -WindowStyle Hidden
        Write-Host "  probe $name : child exit $($p.ExitCode) (want 7)"
        return ($p.ExitCode -eq 7)
    } catch {
        Write-Host "  probe $name : failed to start: $($_.Exception.Message)"
        return $false
    }
}

$vbs = Join-Path $PSScriptRoot 'run_hidden.vbs'
$launcher = $null
if (Test-Launcher (Join-Path $sysDir 'conhost.exe') @('--headless', 'cmd.exe', '/c', 'exit 7') 'conhost --headless') {
    $exe = Join-Path $taskSys 'conhost.exe'
    $arg = "--headless `"$py`" $runArgs"
    $launcher = 'conhost --headless'
} elseif (Test-Launcher (Join-Path $sysDir 'wscript.exe') @('//B', '//Nologo', "`"$vbs`"", 'cmd.exe', '/c', 'exit', '7') 'wscript run_hidden.vbs') {
    $exe = Join-Path $taskSys 'wscript.exe'
    $arg = "//B //Nologo `"$vbs`" `"$py`" $runArgs"
    $launcher = 'wscript run_hidden.vbs'
}
if ($launcher) {
    Write-Host "Using a hidden console: $launcher (probe returned 7 as expected)."
} else {
    $exe = Join-Path $root '.venv312\Scripts\pythonw.exe'
    $arg = $runArgs
    Write-Warning "No hidden-console launcher works here (see the probe lines above); falling back to pythonw. Console children will open windows: do not close them during a run."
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
