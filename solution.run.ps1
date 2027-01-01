# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: root entry point for a solution: one file in, checked, tried, and its app opened
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: .\solution.run.ps1 [<name>] [-Check] [-Reset] [-Draw] [-As <person>] [-Google] [-Send [-ToMe]] | -Look <file>
# invoked_by: manual
#
#   .\solution.run.ps1                      lists the solutions
#   .\solution.run.ps1 book_shelf           checks solution.yaml, makes the app, tries every case, and opens the app
#   .\solution.run.ps1 book_shelf -Check    the same without opening it; ends with 0 when all went as expected
#   .\solution.run.ps1 book_shelf -Reset    opens it on the rows it started with; the old copy is moved aside
#   .\solution.run.ps1 book_shelf -Draw     draws its diagrams from solution.yaml and opens them in the browser; needs no build
#   .\solution.run.ps1 shared_purse -As P2  opens it as that person, without a sign-in; only an app with practice: yes allows it
#   .\solution.run.ps1 case_calendar -Google   asks for your DotTalk++ login, so that a button can put events on your own Google calendar
#   .\solution.run.ps1 toy_library -Send   shows each letter in its outbox, and sends the ones you say yes to
#   .\solution.run.ps1 toy_library -Send -ToMe   a trial: they go to your own mailbox, and stay in the outbox
#   .\solution.run.ps1 -Look C:\old\books.csv    shows what a customer's old file holds, and writes nothing
#                                           (-Separator semicolon, -Encoding windows-1252, -Table Books for SQLite)
#
# A thin wrapper: dottalkpp\data\systems\solutions\solution.py does the work, and
# house_app.run.ps1 opens the app. The app is not opened when a case went wrong.
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$Name = '',
    [switch]$Check,
    [switch]$Reset,
    [switch]$Draw,
    [string]$As = '',
    [switch]$Google,
    [switch]$Send,
    [switch]$ToMe,
    [string]$Look = '',
    [string]$Table = '',
    [string]$Separator = '',
    [string]$Encoding = ''
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false   # solution.py answers with its exit code
$solutions = Join-Path $PSScriptRoot 'dottalkpp\data\systems\solutions'
$python = Join-Path $PSScriptRoot '.venv312\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $python)) { throw "This needs the house Python, which is not at $python. Make it: .\make_venv.ps1" }
$maker = Join-Path $solutions 'solution.py'

if ($Look) {
    $more = @()
    if ($Table) { $more += '--table', $Table }
    if ($Separator) { $more += '--separator', $Separator }
    if ($Encoding) { $more += '--encoding', $Encoding }
    & $python -I $maker --look $Look @more
    exit $LASTEXITCODE
}
if (-not $Name) {
    & $python -I $maker
    Write-Host 'Start one with: .\solution.run.ps1 <its name>'
    return
}
if ($Draw) {
    & $python -I $maker $Name --draw
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Start-Process -FilePath (Join-Path (Join-Path (Join-Path $solutions $Name) 'app') 'diagrams.html')
    exit 0
}
$engine = Join-Path $PSScriptRoot 'dottalkpp\bin\dottalkpp.exe'
if ($Send -or $ToMe) {
    $how = @('--send')
    if ($ToMe) { $how += '--to-me' }
    & $python -I $maker $Name --engine $engine @how
    exit $LASTEXITCODE
}
$played = @()
if ($As) { $played = '--as', $As }
& $python -I $maker $Name --engine $engine @played
$code = $LASTEXITCODE
if ($Check) { exit $code }
if ($code -ne 0) { Write-Host 'The app is not opened until this is right.'; exit $code }

$memberBefore = $env:SOLUTION_MEMBER
$passwordBefore = $env:SOLUTION_PASSWORD
$env:SOLUTION_MEMBER = ''
$env:SOLUTION_PASSWORD = ''
if ($Google) {
    Write-Host 'The app may use the network for a member of DotTalk++ only. What you type is kept while the app is open, and in no file.'
    $env:SOLUTION_MEMBER = (Read-Host 'Your member name, such as member.somebody').Trim()
    $typed = Read-Host 'Your password (Enter when you have none)' -AsSecureString
    $env:SOLUTION_PASSWORD = [System.Net.NetworkCredential]::new('', $typed).Password
    & $python -I $maker $Name --engine $engine --google
    $code = $LASTEXITCODE
    if ($code -ne 0) {
        $env:SOLUTION_MEMBER = $memberBefore
        $env:SOLUTION_PASSWORD = $passwordBefore
        Write-Host 'The app is not opened. Without -Google it opens as always, and sends nothing.'
        exit $code
    }
}
$before = $env:HOUSE_APPS_TABLE
$playedBefore = $env:SOLUTION_AS
$env:SOLUTION_AS = $As
$env:HOUSE_APPS_TABLE = Join-Path (Join-Path (Join-Path $solutions $Name) 'app') 'HOUSE_Apps.dbf'
try { & (Join-Path $PSScriptRoot 'house_app.run.ps1') $Name -Reset:$Reset }
finally {
    $env:HOUSE_APPS_TABLE = $before; $env:SOLUTION_AS = $playedBefore
    $env:SOLUTION_MEMBER = $memberBefore; $env:SOLUTION_PASSWORD = $passwordBefore
}
