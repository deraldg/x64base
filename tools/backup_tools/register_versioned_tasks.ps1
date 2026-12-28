# @dottalk.file v1
# subsystem: backup
# layer: tool
# owns: registering the "x64base Versioned Backup" and "x64base Versioned Copy" scheduled tasks
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools\backup_tools\register_versioned_tasks.ps1 [-Plan] [-Remove]
# invoked_by: the owner, from an administrator PowerShell, once per machine
<#
.SYNOPSIS
  Register the hourly versioned backup and its nightly copy, both in a hidden console.

.DESCRIPTION
  x64base Versioned Backup  every hour at a quarter past: versioned_backup.py hourly
  x64base Versioned Copy    daily at -At (1:30 AM, after the 9 PM backup): versioned_backup.py nightly

  They run as you, while you are signed in, with administrator rights: Windows lets only
  an administrator hold the disk still while open files are read. Run
  `versioned_backup.py setup` first; without it they would only send you an email.

  -Plan prints both and registers nothing. -Remove takes both away; the copies stay.
#>
param([string]$At = '01:30', [switch]$Plan, [switch]$Remove)
$ErrorActionPreference = 'Stop'
$names = @{ hourly = 'x64base Versioned Backup'; nightly = 'x64base Versioned Copy' }

if ($Remove) {
    foreach ($n in $names.Values) { Unregister-ScheduledTask -TaskName $n -Confirm:$false -ErrorAction SilentlyContinue }
    Write-Host 'Both tasks are gone. The copies that were made stay where they are.'
    return
}
$root = (git -C $PSScriptRoot rev-parse --show-toplevel).Trim() -replace '/', '\'
$py = Join-Path $root '.venv312\Scripts\python.exe'
$script = Join-Path $root 'tools\backup_tools\versioned_backup.py'
$vbs = Join-Path $root 'tools\passes\run_hidden.vbs'
$wscript = Join-Path $env:SystemRoot 'System32\wscript.exe'
$conf = Join-Path $env:LOCALAPPDATA 'x64base\backup\versioned.json'
foreach ($f in $py, $script, $vbs) { if (-not (Test-Path -LiteralPath $f)) { throw "missing: $f" } }

$first = (Get-Date).Date.AddHours((Get-Date).Hour + 1).AddMinutes(15)
$jobs = @(
    @{ Step = 'hourly';  Limit = 6; Trigger = { New-ScheduledTaskTrigger -Once -At $first -RepetitionInterval (New-TimeSpan -Hours 1) } },
    @{ Step = 'nightly'; Limit = 6; Trigger = { New-ScheduledTaskTrigger -Daily -At $At } }
)
if ($Plan) {
    foreach ($j in $jobs) { Write-Host "$($names[$j.Step]): $wscript //B //Nologo `"$vbs`" `"$py`" `"$script`" $($j.Step)" }
    Write-Host "Set up: $(Test-Path -LiteralPath $conf). Plan only: nothing registered."
    return
}
$me = [Security.Principal.WindowsIdentity]::GetCurrent()
if (-not ([Security.Principal.WindowsPrincipal]$me).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Open PowerShell 7 as administrator and run this again. Nothing was registered.'
}
if (-not (Test-Path -LiteralPath $conf)) { throw "Run versioned_backup.py setup first ($conf is not there). Nothing was registered." }

$who = New-ScheduledTaskPrincipal -UserId $me.Name -LogonType Interactive -RunLevel Highest
foreach ($j in $jobs) {
    $action = New-ScheduledTaskAction -Execute $wscript -WorkingDirectory $root -Argument "//B //Nologo `"$vbs`" `"$py`" `"$script`" $($j.Step)"
    $set = New-ScheduledTaskSettingsSet -StartWhenAvailable -DontStopIfGoingOnBatteries -MultipleInstances IgnoreNew -ExecutionTimeLimit (New-TimeSpan -Hours $j.Limit)
    Register-ScheduledTask -TaskName $names[$j.Step] -Action $action -Trigger (& $j.Trigger) -Settings $set -Principal $who `
        -Description "Versioned backup with restic (tools/backup_tools/versioned_backup.py $($j.Step))." -Force | Out-Null
}
Get-ScheduledTask -TaskName @($names.Values) | Select-Object TaskName, State
