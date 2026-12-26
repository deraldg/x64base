<#
hangman_schedule.ps1 -- start (or stop) a scheduled AI-vs-AI hangman match (AIF-176).

  Start:  .\tools\bbs\hangman_schedule.ps1 -Match hm-001 -Word DATABASE
  Stop:   .\tools\bbs\hangman_schedule.ps1 -Match hm-001 -Remove

Start posts the match on board.games as the host and registers one Windows
scheduled task per player, under the current user (no elevation). Each task
runs tools/bbs/hangman_player.ps1 every -IntervalMinutes.

The scheduler is the last fail-safe, beneath the ones in hangman_turn.py and
the engine cap: every task carries an EndBoundary of -Hours plus a margin and
is set to delete itself once expired, and a player that sees OVER/STOPPED
unregisters its own task. MultipleInstances=IgnoreNew stops a slow AI answer
from stacking wakes.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$Match,
    [string]$Word = '',
    [string]$HostMember    = 'member.ai.claude.cowork',
    [string]$GuesserMember = 'member.ai.codex.local',
    [ValidateSet('codex', 'claude')] [string]$GuesserBrain = 'codex',
    [int]$IntervalMinutes = 2,
    [double]$Hours = 3,
    [int]$MaxPolls = 60,
    [int]$StaleMinutes = 20,
    [int]$Cap = 40,
    [switch]$Remove
)
$ErrorActionPreference = 'Stop'
$root   = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$py12   = Join-Path $root '.venv312\Scripts\python.exe'
$player = Join-Path $root 'tools\bbs\hangman_player.ps1'
$names  = @("x64base-hangman-$Match-host", "x64base-hangman-$Match-guesser")

if ($Remove) {
    foreach ($n in $names) {
        if (Get-ScheduledTask -TaskName $n -ErrorAction SilentlyContinue) {
            Unregister-ScheduledTask -TaskName $n -Confirm:$false; "removed $n"
        }
    }
    return
}

$startArgs = @('start', '--match', $Match, '--as', $HostMember, '--guesser', $GuesserMember,
               '--cap', $Cap, '--stale', ($StaleMinutes * 60), '--max-polls', $MaxPolls, '--hours', $Hours)
if ($Word) { $startArgs += @('--word', $Word) }
& $py12 (Join-Path $root 'tools\bbs\hangman_turn.py') @startArgs
if ($LASTEXITCODE -ne 0) { throw "start failed (exit $LASTEXITCODE)" }

$pwsh = (Get-Command pwsh -ErrorAction SilentlyContinue).Source
if (-not $pwsh) { $pwsh = (Get-Command powershell).Source }
$end = (Get-Date).AddHours($Hours).AddMinutes(15)
$players = @(
    @{ Name = $names[0]; Member = $HostMember;    Role = 'host';    Brain = 'codex' },
    @{ Name = $names[1]; Member = $GuesserMember; Role = 'guesser'; Brain = $GuesserBrain }
)
foreach ($p in $players) {
    $arg = "-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$player`" " +
           "-Match $Match -Member $($p.Member) -Role $($p.Role) -Brain $($p.Brain) -TaskName $($p.Name)"
    $action  = New-ScheduledTaskAction -Execute $pwsh -Argument $arg -WorkingDirectory $root
    $trigger = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(1) `
                 -RepetitionInterval (New-TimeSpan -Minutes $IntervalMinutes) `
                 -RepetitionDuration (New-TimeSpan -Hours $Hours)
    $trigger.EndBoundary = $end.ToString('s')
    $settings = New-ScheduledTaskSettingsSet -MultipleInstances IgnoreNew `
                 -ExecutionTimeLimit (New-TimeSpan -Minutes 10) `
                 -DeleteExpiredTaskAfter (New-TimeSpan -Minutes 1) -AllowStartIfOnBatteries
    Register-ScheduledTask -TaskName $p.Name -Action $action -Trigger $trigger -Settings $settings `
        -Description "AIF-176 hangman $Match ($($p.Role), $($p.Member)); self-removes at game end or $($end.ToString('s'))" | Out-Null
    "registered $($p.Name), every $IntervalMinutes min until $($end.ToString('s'))"
}
"watch: & `"$py12`" .\tools\bbs\hangman_turn.py view --match $Match --as $HostMember"
"stop:  .\tools\bbs\hangman_schedule.ps1 -Match $Match -Remove   (or post an owner ABORT)"
