# @dottalk.file v1
# subsystem: coordination
# layer: launcher
# owns: x64de front door: lists the house processes (land, sync, build, docs) from
#       coordination/X64DE_PROCESSES.csv, shows their ordered steps, runs one step on
#       request, and lists every root script with its banner status
# project: project.coordination
# lane:
# owner: member.derald
# status: candidate
# entry: .\x64de.ps1
# invoked_by: the maintainer and the agents, when they need to know which script to run next
# x64de.ps1 -- the x64base development environment front door (DQ-0067).
#
#   .\x64de.ps1                        the processes, and what else this can do
#   .\x64de.ps1 land                   the ordered steps of one process
#   .\x64de.ps1 land -Step 2           one step in full (who, command, proof, note)
#   .\x64de.ps1 build -Step 4 -Run     run that step's command from the repo root
#   .\x64de.ps1 scripts                every root script with its banner status
#   .\x64de.ps1 scripts -Status retired   only the scripts with that status
#   .\x64de.ps1 check                  the registry check (tools/x64de/check_x64de.py)
#
# A thin reader, not a second copy of the process. The steps live in
# coordination\X64DE_PROCESSES.csv (edited by pull request); each script's status
# lives in its own @dottalk.file banner. A new process or step is a new CSV row:
# this script needs no change for it.
#
# -Run refuses a step whose command still has a <placeholder> (land 2, docs 1):
# copy the command, fill in the parts in angle brackets, and run it yourself.
# A leading "python" in a command runs under .venv312 when it exists.
#
# Scoping and rulings: docs/maintenance/DEVTALK_SCOPING_V1.md (DQ-0064).
[CmdletBinding()]
param(
  [Parameter(Position = 0)][string]$Verb,
  [int]$Step,
  [switch]$Run,
  [string]$Status
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$table = Join-Path $root 'coordination/X64DE_PROCESSES.csv'

$py = Join-Path $root '.venv312\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $py)) { $py = Join-Path $root '.venv312/bin/python' }
if (-not (Test-Path -LiteralPath $py)) {
  $py = if (Get-Command python -ErrorAction SilentlyContinue) { 'python' } else { 'python3' }
}

function Get-Steps {
  if (-not (Test-Path -LiteralPath $table)) { throw "x64de: process table not found: $table" }
  Import-Csv -LiteralPath $table
}

function Get-Banner([string]$path) {
  $lines = @(Get-Content -LiteralPath $path -TotalCount 60 -ErrorAction SilentlyContinue)
  $limit = [Math]::Min(20, $lines.Count)
  for ($i = 0; $i -lt $limit; $i++) {
    if ($lines[$i].StartsWith('# @dottalk.file')) {
      $fields = @{}
      for ($j = $i + 1; $j -lt $lines.Count; $j++) {
        if (-not $lines[$j].StartsWith('#')) { break }
        if ($lines[$j] -match '^#\s*([A-Za-z_]+):\s*(.*)$') { $fields[$Matches[1]] = $Matches[2].Trim() }
      }
      return $fields
    }
  }
  return $null
}

function Get-RootScripts {
  $names = $null
  if (Get-Command git -ErrorAction SilentlyContinue) {
    $names = @(& git -C $root ls-files -- '*.ps1' 2>$null | Where-Object { $_ -notmatch '/' })
    if ($LASTEXITCODE -ne 0) { $names = $null }
  }
  if ($null -eq $names) { $names = @(Get-ChildItem -LiteralPath $root -Filter '*.ps1' -File | ForEach-Object Name) }
  foreach ($n in ($names | Sort-Object)) {
    $b = Get-Banner (Join-Path $root $n)
    [pscustomobject]@{
      Script = $n
      Status = if ($b -and $b['status']) { $b['status'] } else { '(no banner)' }
      Entry  = if ($b) { $b['entry'] } else { '' }
    }
  }
}

function Show-Step($s) {
  ''
  "  $($s.PROCESS) $($s.STEP). $($s.TITLE)"
  "    who:     $($s.WHO)"
  "    command: $($s.COMMAND)"
  if ($s.SCRIPT) { "    script:  $($s.SCRIPT)" }
  "    proof:   $($s.PROOF)"
  if ($s.NOTE) { "    note:    $($s.NOTE)" }
}

$steps = @(Get-Steps)
$processes = @($steps | ForEach-Object PROCESS | Select-Object -Unique)

if (-not $Verb) {
  'x64base development environment (x64de) -- the house processes'
  ''
  foreach ($p in $processes) {
    $mine = @($steps | Where-Object PROCESS -eq $p)
    '  {0,-13} {1} steps, starting: {2}' -f $p, $mine.Count, $mine[0].TITLE
  }
  ''
  '  .\x64de.ps1 <process>              the steps of one process'
  '  .\x64de.ps1 <process> -Step N      one step in full'
  '  .\x64de.ps1 <process> -Step N -Run run that step'
  '  .\x64de.ps1 scripts [-Status S]    root scripts with their banner status'
  '  .\x64de.ps1 check                  the registry check'
  ''
  "Steps: coordination\X64DE_PROCESSES.csv. Scoping: docs\maintenance\DEVTALK_SCOPING_V1.md."
  exit 0
}

switch ($Verb) {
  'scripts' {
    $rows = @(Get-RootScripts)
    if ($Status) { $rows = @($rows | Where-Object Status -eq $Status) }
    $rows | Format-Table -AutoSize | Out-String -Width 200 | Write-Output
    $counts = (Get-RootScripts | Group-Object Status | Sort-Object Name | ForEach-Object { "$($_.Name) $($_.Count)" }) -join ', '
    "root scripts: $counts"
    exit 0
  }
  'check' {
    & $py (Join-Path $root 'tools/x64de/check_x64de.py') --root $root
    exit $LASTEXITCODE
  }
}

if ($processes -notcontains $Verb) {
  Write-Host "x64de: unknown process or verb '$Verb'. Processes: $($processes -join ', '); verbs: scripts, check." -ForegroundColor Red
  exit 1
}

$mine = @($steps | Where-Object PROCESS -eq $Verb | Sort-Object { [int]$_.STEP })
if (-not $PSBoundParameters.ContainsKey('Step')) {
  if ($Run) { Write-Host 'x64de: -Run needs -Step N (one step at a time).' -ForegroundColor Red; exit 1 }
  "x64de process '$Verb' -- $($mine.Count) steps, in order"
  foreach ($s in $mine) { Show-Step $s }
  ''
  "Run one: .\x64de.ps1 $Verb -Step N -Run"
  exit 0
}

$s = $mine | Where-Object { [int]$_.STEP -eq $Step } | Select-Object -First 1
if (-not $s) {
  Write-Host "x64de: process '$Verb' has no step $Step (it has 1..$($mine.Count))." -ForegroundColor Red
  exit 1
}
Show-Step $s
if (-not $Run) { exit 0 }

$cmd = $s.COMMAND
if ($cmd -match '<[^>]+>') {
  ''
  Write-Host "x64de: not run. The command has parts to fill in ($($Matches[0]) ...). Copy it, fill them, and run it yourself." -ForegroundColor Yellow
  exit 3
}
if ($cmd -match '^python\s') { $cmd = '& ' + "'" + $py + "'" + $cmd.Substring(6) }
''
"x64de: running $Verb $Step from $root"
"  > $cmd"
Push-Location -LiteralPath $root
try {
  $global:LASTEXITCODE = 0
  Invoke-Expression $cmd
  $code = $LASTEXITCODE
} finally {
  Pop-Location
}
if ($code -ne 0) { Write-Host "x64de: $Verb $Step exited $code. Check its proof: $($s.PROOF)" -ForegroundColor Red; exit $code }
"x64de: $Verb $Step finished. Proof to check: $($s.PROOF)"
exit 0
