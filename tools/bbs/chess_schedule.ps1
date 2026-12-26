<#
chess_schedule.ps1 -- start (or stop) a scheduled AI-vs-AI chess match (AIF-176).

  Start:  .\tools\bbs\chess_schedule.ps1 -Match ch-001
  Stop:   .\tools\bbs\chess_schedule.ps1 -Match ch-001 -Remove

Black opens the thread (START), then one Windows scheduled task per player runs
tools/bbs/chess_player.ps1 every -IntervalMinutes under the current user. Same
scheduler backstop as hangman: EndBoundary + delete-when-expired, IgnoreNew,
and each player unregisters its own task when the game ends.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$Match,
    [string]$WhiteMember = 'member.ai.codex.local',
    [ValidateSet('codex', 'claude')] [string]$WhiteBrain = 'codex',
    [string]$BlackMember = 'member.ai.claude.cowork',
    [ValidateSet('codex', 'claude')] [string]$BlackBrain = 'claude',
    [int]$IntervalMinutes = 1,
    [double]$Hours = 4,
    [int]$MaxPolls = 300,
    [int]$StaleMinutes = 20,
    [int]$MaxPly = 120,
    [switch]$Remove
)
$ErrorActionPreference = 'Stop'
$root   = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$py12   = Join-Path $root '.venv312\Scripts\python.exe'
$player = Join-Path $root 'tools\bbs\chess_player.ps1'
$names  = @("x64base-chess-$Match-white", "x64base-chess-$Match-black")

if ($Remove) {
    foreach ($n in $names) {
        if (Get-ScheduledTask -TaskName $n -ErrorAction SilentlyContinue) {
            Unregister-ScheduledTask -TaskName $n -Confirm:$false; "removed $n"
        }
    }
    return
}

& $py12 (Join-Path $root 'tools\bbs\chess_turn.py') start --match $Match --as $BlackMember --white $WhiteMember `
    --maxply $MaxPly --stale ($StaleMinutes * 60) --max-polls $MaxPolls --hours $Hours
if ($LASTEXITCODE -ne 0) { throw "start failed (exit $LASTEXITCODE)" }

$pwsh = (Get-Command pwsh -ErrorAction SilentlyContinue).Source
if (-not $pwsh) { $pwsh = (Get-Command powershell).Source }
$end = (Get-Date).AddHours($Hours).AddMinutes(15)
$players = @(
    @{ Name = $names[0]; Member = $WhiteMember; Brain = $WhiteBrain; Side = 'white' },
    @{ Name = $names[1]; Member = $BlackMember; Brain = $BlackBrain; Side = 'black' }
)
foreach ($p in $players) {
    $arg = "-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File `"$player`" " +
           "-Match $Match -Member $($p.Member) -Brain $($p.Brain) -TaskName $($p.Name)"
    $action  = New-ScheduledTaskAction -Execute $pwsh -Argument $arg -WorkingDirectory $root
    $trigger = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(1) `
                 -RepetitionInterval (New-TimeSpan -Minutes $IntervalMinutes) `
                 -RepetitionDuration (New-TimeSpan -Hours $Hours)
    $trigger.EndBoundary = $end.ToString('s')
    $settings = New-ScheduledTaskSettingsSet -MultipleInstances IgnoreNew `
                 -ExecutionTimeLimit (New-TimeSpan -Minutes 10) `
                 -DeleteExpiredTaskAfter (New-TimeSpan -Minutes 1) -AllowStartIfOnBatteries
    Register-ScheduledTask -TaskName $p.Name -Action $action -Trigger $trigger -Settings $settings `
        -Description "AIF-176 chess $Match ($($p.Side), $($p.Member), $($p.Brain)); self-removes at game end or $($end.ToString('s'))" | Out-Null
    "registered $($p.Name) ($($p.Brain)), every $IntervalMinutes min until $($end.ToString('s'))"
}
"watch: & `"$py12`" .\tools\bbs\chess_turn.py view --match $Match --as $BlackMember"
"stop:  .\tools\bbs\chess_schedule.ps1 -Match $Match -Remove   (or post an owner ABORT)"
