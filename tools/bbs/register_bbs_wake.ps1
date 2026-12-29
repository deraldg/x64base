# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: storing the wake key and registering the "x64base BBS Wake" scheduled task
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools/bbs/register_bbs_wake.ps1 [-Minutes 2] [-NewKey] [-Unregister]
# invoked_by: the owner, once per machine
<#
.SYNOPSIS
  Set up (or remove) the "x64base BBS Wake" task: every two minutes a script with no AI
  reads board.worklog and wakes Claude only when somebody waits on it
  (tools/bbs/bbs_wake.py, relay route 6).

.DESCRIPTION
  1. Asks for the wake key if none is stored (or with -NewKey). The key is made on
     claude.ai: Scheduled tasks > "Answer the BBS when someone waits on Claude" > Edit >
     add an API trigger > Generate token. It goes into Windows Credential Manager and is
     not shown while you paste it.
  2. Reads the BBS once as a dry run.
  3. Registers the task. It runs only while the owner is logged on and never twice at once.

  Off switch: create %LOCALAPPDATA%\x64base\bbs_wake\PAUSE. Delete it to resume.
#>
param(
    [int]$Minutes = 2,
    [switch]$NewKey,
    [switch]$Unregister
)
$ErrorActionPreference = 'Stop'
$TaskName = 'x64base BBS Wake'
$KeyName = 'x64base-claude-wake'
$WakeTask = 'trig_016bcNySDB4tVMNx23SVeF7e'

if ($Unregister) {
    Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
    Write-Host "Removed '$TaskName'. The key stays; to remove it: cmdkey /delete:$KeyName"
    return
}

$root = (git -C $PSScriptRoot rev-parse --show-toplevel).Trim() -replace '/', '\'
$py = Join-Path $root '.venv312\Scripts\python.exe'
if (-not (Test-Path $py)) { throw "No venv interpreter at $py (run make_venv.ps1 first)." }
$runner = Join-Path $root 'tools\bbs\bbs_wake.py'
if (-not (Test-Path $runner)) { throw "$runner is missing -- merge the PR and sync first." }

function Test-Key { return [bool](@(& $py $runner status) -match 'key stored') }
if ($NewKey -or -not (Test-Key)) {
    Write-Host 'Paste the key from claude.ai when asked for the password, then press Enter. It is not shown.'
    cmdkey "/generic:$KeyName" "/user:$WakeTask" /pass
    if (-not (Test-Key)) { throw 'The key was not stored. Run this again with -NewKey.' }
}
& $py $runner run --dry-run
if ($LASTEXITCODE -ne 0) { throw "The BBS could not be read (exit $LASTEXITCODE). Nothing was registered." }
$runArgs = 'tools\bbs\bbs_wake.py run'

$is32on64 = (-not [Environment]::Is64BitProcess) -and [Environment]::Is64BitOperatingSystem
$sysDir = if ($is32on64) { Join-Path $env:SystemRoot 'Sysnative' } else { Join-Path $env:SystemRoot 'System32' }
$taskSys = Join-Path $env:SystemRoot 'System32'
function Test-Launcher([string]$file, [string[]]$argList, [string]$name) {
    if (-not (Test-Path $file)) { Write-Host "  probe $name : $file not found"; return $false }
    try {
        $p = Start-Process -FilePath $file -ArgumentList $argList -Wait -PassThru -WindowStyle Hidden
        Write-Host "  probe $name : child exit $($p.ExitCode) (want 7)"
        return ($p.ExitCode -eq 7)
    } catch { Write-Host "  probe $name : failed to start: $($_.Exception.Message)"; return $false }
}
$vbs = Join-Path $root 'tools\passes\run_hidden.vbs'
$launcher = $null
if (Test-Launcher (Join-Path $sysDir 'conhost.exe') @('--headless', 'cmd.exe', '/c', 'exit 7') 'conhost --headless') {
    $exe = Join-Path $taskSys 'conhost.exe'; $arg = "--headless `"$py`" $runArgs"; $launcher = 'conhost --headless'
} elseif (Test-Launcher (Join-Path $sysDir 'wscript.exe') @('//B', '//Nologo', "`"$vbs`"", 'cmd.exe', '/c', 'exit', '7') 'wscript run_hidden.vbs') {
    $exe = Join-Path $taskSys 'wscript.exe'; $arg = "//B //Nologo `"$vbs`" `"$py`" $runArgs"; $launcher = 'wscript run_hidden.vbs'
}
if (-not $launcher) {
    $exe = Join-Path $root '.venv312\Scripts\pythonw.exe'; $arg = $runArgs
    Write-Warning 'No hidden-console launcher works here; falling back to pythonw (console children may open windows).'
} else { Write-Host "Using a hidden console: $launcher." }

$action = New-ScheduledTaskAction -Execute $exe -Argument $arg -WorkingDirectory $root
$trigger = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(1) -RepetitionInterval (New-TimeSpan -Minutes $Minutes)
$settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -MultipleInstances IgnoreNew -ExecutionTimeLimit (New-TimeSpan -Minutes 10)
Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Settings $settings `
    -Description 'Reads board.worklog without an AI and wakes Claude only when somebody waits on it (tools/bbs/bbs_wake.py).' `
    -Force | Out-Null
Get-ScheduledTask -TaskName $TaskName | Select-Object TaskName, State
Write-Host "Registered '$TaskName' every $Minutes min from $root. Pause: New-Item `$env:LOCALAPPDATA\x64base\bbs_wake\PAUSE"
