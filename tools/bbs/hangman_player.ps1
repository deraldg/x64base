<#
hangman_player.ps1 -- one scheduled wake of one hangman player (AIF-176).

Run by the Windows scheduled task that tools/bbs/hangman_schedule.ps1 registers,
once per interval. Each wake:

  1. `hangman_turn.py poll` reads the match thread and applies every fail-safe.
  2. WAIT (10)         -> nothing to do; exit.
     OVER/STOPPED (20) -> the match ended or this player's budget is spent:
                          unregister this player's own scheduled task and exit.
     YOUR_TURN (0)    -> host: `score` (the rules decide; no judgment needed).
                          guesser: ask the player's AI for ONE letter (or a solve),
                          then `guess`. The AI sees only the board -- never the
                          token, never the BBS. Read-only sandbox for Codex.
  3. Anything malformed is skipped, not retried in a loop: the next wake tries
     again, and the poll budget ends the match if it never resolves.

The player authenticates with its OWN token (%LOCALAPPDATA%\x64base\bbs\tokens).
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$Match,
    [Parameter(Mandatory)] [string]$Member,
    [Parameter(Mandatory)] [ValidateSet('host', 'guesser')] [string]$Role,
    [ValidateSet('codex', 'claude')] [string]$Brain = 'codex',
    [string]$TaskName = ''
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$py12 = Join-Path $root '.venv312\Scripts\python.exe'
$turn = Join-Path $root 'tools\bbs\hangman_turn.py'
$dir  = Join-Path $env:LOCALAPPDATA "x64base\bbs\matches\$Match"
New-Item -ItemType Directory -Force $dir | Out-Null
$log  = Join-Path $dir "$Member.log"
function Write-Log([string]$m) { Add-Content -Path $log -Value ("{0:s} {1}" -f (Get-Date), $m) }

function Remove-OwnSchedule {
    if ($TaskName -and (Get-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue)) {
        Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
        Write-Log "unregistered own task $TaskName"
    }
}

$json = & $py12 $turn poll --match $Match --as $Member --json 2>&1
$code = $LASTEXITCODE
$text = ($json | Out-String)
Write-Log "poll exit=$code"
if ($code -eq 10) { exit 0 }
if ($code -eq 20) { Write-Log ($text.Trim()); Remove-OwnSchedule; exit 0 }
if ($code -ne 0)  { Write-Log "poll failed: $($text.Trim())"; exit 0 }
$state = $text | ConvertFrom-Json

if ($Role -eq 'host') {
    $out = & $py12 $turn score --match $Match --as $Member 2>&1 | Out-String
    Write-Log "score: $($out.Trim().Split("`n")[-1])"
    exit 0
}

# Guesser: the AI chooses; the script enforces.
$prompt = @"
You are the guesser in a game of hangman played over a bulletin board. The category is a
common English noun. A correct letter fills every position it occupies; six wrong guesses lose.
Here is the board (underscores are unknown letters, the log is the history):

$($state.view)

Reply with EXACTLY one line and nothing else:
  a single uppercase letter you have not already guessed, e.g.  E
  or, only if you are confident of the whole word,  SOLVE:WORD
"@
$answerFile = Join-Path $dir "$Member.answer.txt"
Remove-Item $answerFile -ErrorAction SilentlyContinue
# The AI runs in an EMPTY directory, not the match directory, where the host keeps its secret.
# (Both players run as the same Windows account, so this keeps the secret out of the AI's
# way rather than out of its reach; the START commitment proves the HOST did not cheat.)
$brainDir = Join-Path $dir "$Member.brain"
New-Item -ItemType Directory -Force $brainDir | Out-Null
if ($Brain -eq 'codex') {
    codex exec -s read-only --skip-git-repo-check --ephemeral -C $brainDir -o $answerFile $prompt *> $null
} else {
    Push-Location $brainDir; try { claude -p $prompt --output-format text 2>$null | Set-Content $answerFile } finally { Pop-Location }
}
$answer = if (Test-Path $answerFile) { (Get-Content $answerFile -Raw).Trim().ToUpperInvariant() } else { '' }
Write-Log "brain=$Brain answer=$answer"

if ($answer -cmatch '^[A-Z]$') {
    $out = & $py12 $turn guess --match $Match --as $Member --letter $answer 2>&1 | Out-String
} elseif ($answer -cmatch '^SOLVE:([A-Z]{3,20})$') {
    $out = & $py12 $turn guess --match $Match --as $Member --solve $Matches[1] 2>&1 | Out-String
} else {
    Write-Log "unusable answer; skipping this wake"
    exit 0
}
Write-Log "guess: $($out.Trim().Split("`n")[-1])"
