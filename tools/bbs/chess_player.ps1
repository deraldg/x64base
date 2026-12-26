<#
chess_player.ps1 -- one scheduled wake of one chess player (AIF-176).

Run by the Windows scheduled task that tools/bbs/chess_schedule.ps1 registers.
Each wake: `chess_turn.py poll`; WAIT -> exit; OVER/STOPPED -> unregister this
player's own task; YOUR_TURN -> ask the player's AI for ONE move from the legal
list and post it with `move`. An illegal answer gets one more try in the same
wake; a second illegal answer forfeits (chess charter rule 3). An unusable or
empty answer skips the wake -- the poll budget ends the game if it never
resolves. The AI sees only the position, never the token or the BBS.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$Match,
    [Parameter(Mandatory)] [string]$Member,
    [ValidateSet('codex', 'claude')] [string]$Brain = 'codex',
    [string]$TaskName = ''
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$py12 = Join-Path $root '.venv312\Scripts\python.exe'
$turn = Join-Path $root 'tools\bbs\chess_turn.py'
$dir  = Join-Path $env:LOCALAPPDATA "x64base\bbs\matches\$Match"
$brainDir = Join-Path $dir "$Member.brain"      # empty working dir for the AI
New-Item -ItemType Directory -Force $brainDir | Out-Null
$log  = Join-Path $dir "$Member.log"
function Write-Log([string]$m) { Add-Content -Path $log -Value ("{0:s} {1}" -f (Get-Date), $m) }

function Remove-OwnSchedule {
    if ($TaskName -and (Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue)) {
        Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
        Write-Log "unregistered own task $TaskName"
    }
}

function Ask-Brain([string]$prompt) {
    $answerFile = Join-Path $dir "$Member.answer.txt"
    Remove-Item $answerFile -ErrorAction SilentlyContinue
    if ($Brain -eq 'codex') {
        codex exec -s read-only --skip-git-repo-check --ephemeral -C $brainDir -o $answerFile $prompt *> $null
    } else {
        Push-Location $brainDir
        try { claude -p $prompt --output-format text 2>$null | Set-Content $answerFile } finally { Pop-Location }
    }
    if (Test-Path $answerFile) { return ((Get-Content $answerFile -Raw) -split "`n")[0].Trim().Trim('`', '"', "'", '.') }
    return ''
}

$text = (& $py12 $turn poll --match $Match --as $Member --json 2>&1 | Out-String)
$code = $LASTEXITCODE
Write-Log "poll exit=$code"
if ($code -eq 10) { exit 0 }
if ($code -eq 20) { Write-Log ($text.Trim()); Remove-OwnSchedule; exit 0 }
if ($code -ne 0)  { Write-Log "poll failed: $($text.Trim())"; exit 0 }
$state = $text | ConvertFrom-Json

$base = @"
You are playing chess as $($state.side) in a casual game over a bulletin board.
Play at a BEGINNER level: sensible, simple moves; you do not need to find the best move.
Here is the position (uppercase = white, lowercase = black; the legal moves are listed):

$($state.view)

Reply with EXACTLY one move copied from the legal list, in SAN, and nothing else. Example: Nf3
"@
$note = ''
foreach ($try in 1, 2) {
    $answer = Ask-Brain ($base + $note)
    Write-Log "brain=$Brain try=$try answer=$answer"
    if (-not $answer) { Write-Log 'empty answer; skipping this wake'; exit 0 }
    $out = & $py12 $turn move --match $Match --as $Member --san $answer 2>&1 | Out-String
    $mc = $LASTEXITCODE
    Write-Log "move exit=$mc $($out.Trim())"
    if ($mc -ne 31) { exit 0 }          # posted, refused, or over -- nothing more this wake
    $note = "`n`nYour previous answer '$answer' is NOT legal in this position. Choose from the legal list."
}
$out = & $py12 $turn forfeit --match $Match --as $Member 2>&1 | Out-String
Write-Log "two illegal answers -> forfeit: $($out.Trim())"
