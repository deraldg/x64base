# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: launch of any house app from its row in HOUSE_Apps, over the app's own data copy
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: .\house_app.run.ps1 [<App_ID>] [-Check] [-Reset] [-NoIndexBuild] [-Exe <path>] [-Server host:port/db [-Member <member.key>]] [-Web | -AsPublic]
# invoked_by: house_app.run.ps1 at the repo root; Start-CascadeApp.ps1 (the row named cascade)
#
# One row of HOUSE_Apps.dbf, beside this file, names the app, its database, its
# first screen and its menu (GUI app harness step 3; gui/uidef/uidef_app.hpp
# says what each column means). This script reads the row with house_app_check,
# which every app's build brings along. With no App_ID it lists the apps.
#
# The app always writes to a COPY (owner ruling 2026-12-17): the tables it comes
# from are also test and comparison data. The copy is data\ in the row's Folder
# (gitignored) and is kept between runs, so edits made in the app stay.
#
# First run (or -Reset): copies the row's tables, its CDX files and its display
# catalog into data\, stamps the row's keys on them, then builds each table's LMDB index once with BUILDLMDB
# through the house CLI (datarun.ps1). A database with no display catalog gets
# one from the captions the row names. The app keeps the indexes current on
# every write (PR 352). -Reset MOVES the old copy aside to data.old-<stamp>;
# its tables are never deleted. Only the newest old copy keeps its indexes, which are
# nearly all of a copy's size and can be built again (Clear-OldCopyIndexes.ps1).
#
# Layout the app expects (wx_host.cpp + the index attach step), in the row's Folder:
#   menu\<Menu>.dbf          the menu table that ships
#   data\dbf\                tables, their CDX containers, and the menu table's copy
#   data\schemas\SYSDISP*    captions/formats (DESCRIBE), beside dbf
#   data\<table>.cdx.d\      LMDB envs; the app runs with cwd = data
#
# The menu the app reads, and you change, is the copy in data\dbf. With -Server
# the same copy is read, or the shipped one when there is no data copy. Every
# start checks the row and the menu and names what to fix; -Check only checks,
# starts nothing, and ends with 0 when there is nothing to fix.
#
# Client mode (-Server, AIF-196 J1 step 4; owner 2026-12-17 "definitely go client
# mode"): the app opens no table itself and asks x64base_sqld over XWP instead.
#   .\house_app.run.ps1 cascade -Server 127.0.0.1:8766/cascade
# -Member names who logs in (default member.ai.cascadeapp, which needs the
# data.sql.read grant, and data.sql.write to edit); its token is read from the
# file USER TOKEN writes, %LOCALAPPDATA%\x64base\bbs\tokens\<member>.token. The
# token never goes on a command line. An app that builds its own tables (the
# student app) has nowhere else to keep them, so with a server on this computer
# its copy is made, as without -Server, for the server to open; the first time,
# the line for the server's sqld.json is printed. No other copy is made.
#
# Web page (-Web, DQ-0318; owner 2026-12-25): the app's menu, the designed screens its
# row names in Screens, and any of its tables in the browser, read-only, from the
# Next.js page in gui\web. It reads through the same server and login as -Server,
# which defaults to 127.0.0.1:8766/<App_ID> here, and only this computer can open it
# (http://127.0.0.1:3020). Needs Node.js 20.9 or later, and no built app program. The
# first start installs and builds the page. The window stays with the page: Ctrl+C
# stops it. Its SQL box, /sql, logs in as member.ai.sqlpage when that member has a
# token file (AIF-215; gui\web\README.md, "The SQL page").
#
# -AsPublic is the same page with the rules it would have on the internet: shorter
# queries, fewer rows, so many queries a minute. It is still only for this computer, at
# http://127.0.0.1:3021, so it can run beside -Web and the two be compared.
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$App = '',
    [switch]$Check,
    [switch]$Reset,
    [switch]$NoIndexBuild,
    [string]$Exe = '',
    [string]$Server = '',
    [string]$Member = 'member.ai.cascadeapp',
    [switch]$Web,
    [switch]$AsPublic
)
$ErrorActionPreference = 'Stop'
if ($AsPublic) { $Web = $true }
$PSNativeCommandUseErrorActionPreference = $false   # the checker answers with its exit code

$dataRoot = Split-Path -Parent $PSScriptRoot                # dottalkpp\data
$repo     = (Resolve-Path (Join-Path $dataRoot '..\..')).Path
# A solution (systems\solutions) has a table of its own, which solution.run.ps1 names.
$apps     = if ($env:HOUSE_APPS_TABLE) { $env:HOUSE_APPS_TABLE } else { Join-Path $PSScriptRoot 'HOUSE_Apps.dbf' }
$themesShipped = Join-Path $PSScriptRoot 'HOUSE_Themes.dbf'
$prefsShipped  = Join-Path $PSScriptRoot 'HOUSE_Prefs.dbf'
$regionsShipped = Join-Path $PSScriptRoot 'HOUSE_Regions.dbf'

# The newest build of a program, or $null. It looks where a build puts its
# programs (build*, up to two folders down, and Release and the like below that);
# only when there is none are the build folders searched whole, which took 10
# seconds for each program on Grimwood (2026-12-25).
function Find-Program([string]$Name) {
    $roots = @(Get-ChildItem -LiteralPath $repo -Directory -Filter 'build*' -ErrorAction SilentlyContinue)
    $found = foreach ($r in $roots) {
        foreach ($depth in '', '*', '*\*', '*\*\*') {
            Get-ChildItem -Path (Join-Path (Join-Path $r.FullName $depth) "$Name.exe") -File -ErrorAction SilentlyContinue
        }
    }
    if (-not $found) {
        $found = foreach ($r in $roots) {
            Get-ChildItem -LiteralPath $r.FullName -Recurse -File -Filter "$Name.exe" -ErrorAction SilentlyContinue
        }
    }
    return $found | Sort-Object LastWriteTime -Descending | Select-Object -First 1
}
# The house Python, for an app whose rows or steps are a program (tables\make.py, work\work.py).
function Get-HousePython {
    $python = if ($IsWindows -or $env:OS -eq 'Windows_NT') { Join-Path $repo '.venv312\Scripts\python.exe' } else { 'python3' }
    if (($python -ne 'python3') -and -not (Test-Path -LiteralPath $python)) { throw "This app needs the house Python, which is not at $python. Make it: .\make_venv.ps1" }
    return $python
}
function Get-BuildHelp([string]$Target) {
    return ("Build it: python gui\uidef\build_workbench.py, then " +
            "cmake --build build\uidef-native --config Release --target $Target")
}

$checker = Find-Program 'house_app_check'
if (-not $checker) { throw ("house_app_check.exe, which reads the table of apps, is not built. " + (Get-BuildHelp 'house_app_check')) }

if (-not $App) {
    & $checker.FullName $apps
    Write-Host 'Start one with: .\house_app.run.ps1 <its name>'
    return
}
$said = @(& $checker.FullName $apps $App --row 2>&1 | ForEach-Object { "$_" })
if ($LASTEXITCODE -ne 0) { throw ($said -join [Environment]::NewLine) }
$row = @{}
foreach ($line in $said) { $name, $value = $line -split '=', 2; $row[$name] = $value }

function Join-Data([string]$Folder) { return Join-Path $dataRoot ($Folder -replace '/', [IO.Path]::DirectorySeparatorChar) }
$appDir      = Join-Data $row.Folder
$tablesDir   = Join-Data $row.Tables
$dataDir     = Join-Path $appDir 'data'
$dbfDir      = Join-Path $dataDir 'dbf'
$menuShipped = Join-Path (Join-Path $appDir 'menu') ($row.Menu + '.dbf')
$menuCopy    = Join-Path $dbfDir ($row.Menu + '.dbf')
$themesCopy  = Join-Path $dbfDir 'HOUSE_Themes.dbf'
$prefsCopy   = Join-Path $dbfDir 'HOUSE_Prefs.dbf'
$regionsCopy = Join-Path $dbfDir 'HOUSE_Regions.dbf'
# The app's own words in other languages, for an app that names a table of them.
$words        = if ($row.ContainsKey('Words')) { $row.Words } else { '' }
$wordsShipped = if ($words) { Join-Path (Join-Path $appDir 'words') "$words.dbf" } else { '' }
$wordsCopy    = if ($words) { Join-Path $dbfDir "$words.dbf" } else { '' }
function Get-Words { if ($words -and (Test-Path -LiteralPath $wordsCopy)) { $wordsCopy } else { $wordsShipped } }
$listed      = @($row.Table_List -split '\s+' | Where-Object { $_ })

# True when the app takes this file's table: every table, or the ones listed.
function Test-Listed($File) { return ($listed.Count -eq 0) -or ($listed -contains $File.BaseName) }

# Says what is wrong with the row and the menu, by the rules the app uses.
# Returns the checker's exit code: 0 nothing to fix, 1 something, 2 unreadable.
function Test-App([switch]$Quiet) {
    $with = @($apps, $App, '--data', $dataRoot)
    if (Test-Path -LiteralPath $menuCopy) { $with += @('--copy', $dbfDir) }
    $out = @(& $checker.FullName @with 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    if ($rc -ne 0 -or -not $Quiet) { $out | ForEach-Object { Write-Host $_ } }
    return $rc
}

# A data copy without the menu table (made before the menu was one) or the table of
# themes gets it, and for the web page the table of designed screens too. The server on this computer
# reads that copy, so the page finds them there. A table the copy has is left as it is.
function Add-AppTables {
    if ((Test-Path -LiteralPath $dbfDir) -and -not (Test-Path -LiteralPath $menuCopy)) {
        Copy-Item -LiteralPath $menuShipped -Destination $menuCopy
        Write-Host "Added the menu table to the app's data copy: $menuCopy"
    }
    if (-not (Test-Path -LiteralPath $dbfDir)) { return }
    # The house's themes: the row's Theme names one, and the app takes its colors from it.
    $themes = $themesCopy
    if (-not (Test-Path -LiteralPath $themes)) {
        Copy-Item -LiteralPath $themesShipped -Destination $themes
        Write-Host "Added the table of themes to the app's data copy: $themes"
    } elseif ((Get-FileHash -LiteralPath $themes).Hash -ne (Get-FileHash -LiteralPath $themesShipped).Hash) {
        Write-Host "The themes in the app's data copy are not the ones that ship; the app uses the copy: $themes"
    }
    # The lines of the Preferences window, for an app whose menu has it.
    if (-not (Test-Path -LiteralPath $prefsCopy) -and (Select-String -LiteralPath $menuCopy -Pattern 'edit.preferences' -SimpleMatch -Quiet)) {
        Copy-Item -LiteralPath $prefsShipped -Destination $prefsCopy
        Write-Host "Added the table of preferences to the app's data copy: $prefsCopy"
    }
    if ($row.ContainsKey('Region') -and $row.Region -and -not (Test-Path -LiteralPath $regionsCopy)) {
        Copy-Item -LiteralPath $regionsShipped -Destination $regionsCopy
        Write-Host "Added the table of regions to the app's data copy: $regionsCopy"
    }
    if ($words -and -not (Test-Path -LiteralPath $wordsCopy)) {
        Copy-Item -LiteralPath $wordsShipped -Destination $wordsCopy
        Write-Host "Added the table of the app's own words to the app's data copy: $wordsCopy"
    } elseif ($words -and (Get-Item -LiteralPath $wordsShipped).LastWriteTimeUtc -gt (Get-Item -LiteralPath $wordsCopy).LastWriteTimeUtc) {
        # A newer table with more of them takes the older one's place, which is kept beside dbf\.
        if ((Get-FileHash -LiteralPath $wordsShipped).Hash -ne (Get-FileHash -LiteralPath $wordsCopy).Hash) {
            Copy-Item -LiteralPath $wordsCopy -Destination (Join-Path (Split-Path -Parent $dbfDir) "$words.before.dbf") -Force
            Write-Host "The app's data copy has the new table of the app's own words: $wordsCopy"
        }
        Copy-Item -LiteralPath $wordsShipped -Destination $wordsCopy -Force
    }
    # An app with a region or a language needs a table of preferences with a line for it, which
    # an older data copy does not have.
    foreach ($piece in @(@('Region', 'DATE_FORMAT'), @('Language', 'LANGUAGE'))) {
        if (-not ($row.ContainsKey($piece[0]) -and $row[$piece[0]])) { continue }
        if ((Test-Path -LiteralPath $prefsCopy) -and -not (Select-String -LiteralPath $prefsCopy -Pattern $piece[1] -SimpleMatch -Quiet)) {
            try {
                Copy-Item -LiteralPath $prefsShipped -Destination $prefsCopy -Force
                Write-Host "The app's data copy has the new table of preferences: $prefsCopy"
            } catch { Write-Warning "The table of preferences is in use, so Preferences has no line $($piece[0]) yet; the next start tries again. $_" }
        }
    }
    if (-not $Web -or -not $row.Screens) { return }
    $shipped = Join-Path (Join-Path $appDir 'screens') ($row.Screens + '.dbf')
    $copy    = Join-Path $dbfDir ($row.Screens + '.dbf')
    if (-not (Test-Path -LiteralPath $copy)) {
        foreach ($end in '.dtx', '.dbf') {   # the long text first: a table without it cannot be read
            Copy-Item -LiteralPath ([IO.Path]::ChangeExtension($shipped, $end)) -Destination $dbfDir
        }
        Write-Host "Added the table of designed screens to the app's data copy: $copy"
    } elseif ((Get-FileHash -LiteralPath $copy).Hash -ne (Get-FileHash -LiteralPath $shipped).Hash) {
        Write-Host "The screens in the app's data copy are not the ones that ship; the page draws the copy: $copy"
    }
}

if ($Check) { exit (Test-App) }

if ($Web) {
    # Its rows come through the server, never from a program of the app's own.
    if (-not $Server) { $Server = '127.0.0.1:8766/' + $row.App_ID }
} elseif ($Exe) {
    if (-not (Test-Path -LiteralPath $Exe)) { throw "There is no program at -Exe $Exe" }
    $program = Get-Item -LiteralPath $Exe
} else {
    $program = Find-Program $row.Program
    if (-not $program) { throw ("$($row.Program).exe is not built. " + (Get-BuildHelp $row.Program)) }
}
$env:UIDEF_DATA_ROOT = $dataRoot
$env:UIDEF_APPS      = $apps
$env:UIDEF_APP       = $row.App_ID

function Start-App([string]$RunDir, [string]$Where) {
    $logDir = Join-Path $RunDir 'logs'
    New-Item -ItemType Directory -Path $logDir -Force | Out-Null
    $log = Join-Path $logDir ($row.Program + '-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.log')
    $env:PATH = $program.DirectoryName + [IO.Path]::PathSeparator + $env:PATH
    Write-Host ("{0}: {1} (built {2})" -f $row.Title, $program.FullName, $program.LastWriteTime)
    Write-Host $Where
    Start-Process -FilePath $program.FullName -WorkingDirectory $RunDir `
        -RedirectStandardOutput $log -RedirectStandardError ($log + '.err')
    Write-Host "Console output: $log"
}

# The page in gui\web, as a server on this computer until Ctrl+C.
function Start-Web {
    if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Start the web page from PowerShell 7 (pwsh).' }
    $port = if ($AsPublic) { 3021 } else { 3020 }
    $url  = "http://127.0.0.1:$port"
    $page = Join-Path $repo 'gui' 'web'
    $next = Join-Path $page 'node_modules' 'next' 'dist' 'bin' 'next'
    $node = Get-Command node -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $node) { throw 'The web page needs Node.js 20.9 or later, from https://nodejs.org' }
    $version = (& $node.Source --version).TrimStart('v')
    if ([version]$version -lt [version]'20.9') { throw "The web page needs Node.js 20.9 or later; this is $version" }
    function Test-Port {
        $c = [Net.Sockets.TcpClient]::new()
        try { $c.Connect('127.0.0.1', $port); return $true } catch { return $false } finally { $c.Dispose() }
    }
    if (Test-Port) { throw "Port $port is in use. If the page is already running, open $url or stop it with Ctrl+C in its window." }

    # Written later than what it was made from, or there is nothing to do.
    function Test-Fresh([string]$Made, $From) {
        if (-not (Test-Path -LiteralPath $Made)) { return $false }
        $when = (Get-Item -LiteralPath $Made -Force).LastWriteTime
        return -not ($From | Where-Object { $_.LastWriteTime -gt $when })
    }
    $env:NEXT_TELEMETRY_DISABLED = '1'
    Push-Location -LiteralPath $page
    try {
        if (-not (Test-Fresh (Join-Path 'node_modules' '.package-lock.json') (Get-Item -LiteralPath 'package-lock.json'))) {
            Write-Host 'Installing what the page needs (Next.js and React)'
            & $(if ($IsWindows) { 'npm.cmd' } else { 'npm' }) ci --no-audit --no-fund
            if ($LASTEXITCODE -ne 0) { throw 'npm ci failed; its message is above.' }
        }
        $sources = @(Get-ChildItem -Path '*.*' -File) + @(Get-ChildItem -Path 'app', 'components', 'lib', (Join-Path $repo 'bindings' 'js' 'src') -Recurse -File)
        if (-not (Test-Fresh (Join-Path '.next' 'BUILD_ID') $sources)) {
            Write-Host 'Building the page'
            & $node.Source $next build
            if ($LASTEXITCODE -ne 0) { throw 'The page was not built; the reason is above.' }
        }
        $env:UIDEF_WEB_PUBLIC = if ($AsPublic) { $url } else { '' }
        $env:UIDEF_WEB_TITLE = $row.Title
        $env:UIDEF_WEB_ABOUT = $row.About
        $env:UIDEF_WEB_MENU  = $row.Menu
        $env:UIDEF_WEB_SCREENS = $row.Screens
        $env:UIDEF_WEB_THEMES = 'HOUSE_Themes'
        $env:UIDEF_WEB_PREFS = 'HOUSE_Prefs'
        $env:UIDEF_WEB_REGIONS = 'HOUSE_Regions'
        $env:UIDEF_WEB_LANGUAGE = if ($row.ContainsKey('Language')) { $row.Language } else { '' }
        $env:UIDEF_WEB_WORDS = $words
        $env:UIDEF_WEB_REGION = if ($row.ContainsKey('Region')) { $row.Region } else { '' }
        $env:UIDEF_WEB_TIME_ZONE = if ($row.ContainsKey('Time_Zone')) { $row.Time_Zone } else { '' }
        # A checker built before the column Theme does not say it: then the house's usual one.
        $env:UIDEF_WEB_THEME = if ($row.ContainsKey('Theme')) { $row.Theme } else { 'GREENBAR' }
        $env:UIDEF_WEB_FIRST = if ($row.First_Action -eq 'open.screen') { $row.First_Target } else { '' }
        $env:UIDEF_WEB_FIRST_TABLE = if ($row.First_Action -eq 'open.table') { $row.First_Target } else { '' }
        $env:UIDEF_WEB_APPS = ''   # one app; the page can hold several (gui\web\README.md)
        # The SQL page has its own login on the same database (AIF-215). No token file, no SQL page.
        $sqlToken = Join-Path $env:LOCALAPPDATA 'x64base\bbs\tokens\member.ai.sqlpage.token'
        $hasSql = Test-Path -LiteralPath $sqlToken
        $env:UIDEF_WEB_SQL_MEMBER     = if ($hasSql) { 'member.ai.sqlpage' } else { '' }
        $env:UIDEF_WEB_SQL_TOKEN_FILE = if ($hasSql) { $sqlToken } else { '' }
        $running = Start-Process -FilePath $node.Source -ArgumentList "`"$next`"", 'start', '-H', '127.0.0.1', '-p', $port -NoNewWindow -PassThru
        try {
            for ($i = 0; $i -lt 100 -and -not $running.HasExited -and -not (Test-Port); ++$i) { Start-Sleep -Milliseconds 200 }
            if ($running.HasExited) { throw 'The page did not start; the reason is above.' }
            Write-Host "$($row.Title): $url (server $Server as $Member, read-only). Ctrl+C stops the page."
            Write-Host $(if ($hasSql) { "SQL box: $url/sql (as member.ai.sqlpage)" } else { 'SQL box: no login yet; see "The SQL page" in gui\web\README.md' })
            if ($AsPublic) { Write-Host 'This is a trial of the public rules; nobody else can open it.' }
            if ($IsWindows) { Start-Process $(if ($AsPublic -and $hasSql) { "$url/sql" } else { $url }) }
            $running.WaitForExit()
        } finally {
            if (-not $running.HasExited) { $running.Kill($true) }
        }
    } finally { Pop-Location }
}

function Start-Client {
    $tokenFile = Join-Path $env:LOCALAPPDATA ('x64base\bbs\tokens\' + $Member + '.token')
    if (-not (Test-Path -LiteralPath $tokenFile)) {
        throw ("No token file for $Member at $tokenFile. As the owner, in the CLI: " +
               "USER ADD $Member AI ; USER GRANT data.sql.read TO $Member ; USER GRANT data.sql.write TO $Member ; " +
               "USER TOKEN $Member ; USER SAVE  (without data.sql.write the app only shows the rows)")
    }
    Remove-Item Env:UIDEF_DBF_ROOT, Env:UIDEF_LMDB_ROOT -ErrorAction SilentlyContinue
    $env:UIDEF_SERVER            = $Server
    $env:UIDEF_SERVER_MEMBER     = $Member
    $env:UIDEF_SERVER_TOKEN_FILE = $tokenFile
    if ($Web) { Start-Web; return }
    $env:UIDEF_MENU = if (Test-Path -LiteralPath $menuCopy) { $menuCopy } else { $menuShipped }
    $env:UIDEF_THEMES = if (Test-Path -LiteralPath $themesCopy) { $themesCopy } else { $themesShipped }
    $env:UIDEF_PREFS = if (Test-Path -LiteralPath $prefsCopy) { $prefsCopy } else { $prefsShipped }
    $env:UIDEF_REGIONS = if (Test-Path -LiteralPath $regionsCopy) { $regionsCopy } else { $regionsShipped }
    $env:UIDEF_WORDS = Get-Words
    $null = Test-App -Quiet
    Start-App (Join-Path $appDir 'client') "Client mode: server $Server as $Member (no local tables opened)"
}

# How many rows a DBF file holds, from its header; deleted rows count. -1: no such file.
function Get-RowCount([string]$Dbf) {
    if (-not (Test-Path -LiteralPath $Dbf)) { return -1 }
    # The app may have the table open for writing.
    $file = [IO.File]::Open($Dbf, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    try {
        $head = [byte[]]::new(8)
        if ($file.Read($head, 0, 8) -lt 8) { return 0 }
        return [BitConverter]::ToUInt32($head, 4)
    } finally { $file.Dispose() }
}

# The rows each table starts with: the lines of the file it is filled from, less the
# heading, or the rows of the table it is a copy of. -1: that file is gone.
function Get-StartRows {
    $rows = [ordered]@{}
    if ($buildTables) {
        foreach ($line in Get-Content -LiteralPath $buildTables.FullName) {
            if ($line -notmatch '^\s*IMPORTSQL\s+FILE\s+(\S+)\s+TO\s+(\w+)') { continue }
            $table = $Matches[2]
            $feed = Join-Data $Matches[1]
            if (-not (Test-Path -LiteralPath $feed)) { $rows[$table] = -1; continue }
            $lines = 0
            foreach ($text in [IO.File]::ReadLines($feed)) { if ($text) { ++$lines } }
            $rows[$table] = [Math]::Max(0, $lines - 1)
        }
    } elseif (Test-Path -LiteralPath $tablesDir) {
        foreach ($t in Get-ChildItem -LiteralPath $tablesDir -Filter '*.dbf' -File | Where-Object { Test-Listed $_ }) {
            $rows[$t.BaseName] = Get-RowCount $t.FullName
        }
    }
    return $rows
}

# How many entries an LMDB index file holds. -1: there is no such file, or it is no index.
# Neither the folder nor the size tells: a clean-up on 2026-12-27 emptied such folders and
# left them there, and the engine makes a new, blank file when it opens one (8 KB on Linux,
# 1 MB on Windows). So it is read from the file. LMDB keeps two copies of its header, one at
# the start and one a page later, and the one with the higher transaction number counts.
function Get-IndexEntries([string]$Folder) {
    $path = Join-Path $Folder 'data.mdb'
    if (-not (Test-Path -LiteralPath $path)) { return -1 }
    $file = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    try {
        $entries, $newest, $at = -1, -1, 0
        foreach ($copy in 1, 2) {
            $head = [byte[]]::new(152)
            $null = $file.Seek($at, [IO.SeekOrigin]::Begin)
            if ($file.Read($head, 0, 152) -lt 152 -or [BitConverter]::ToUInt32($head, 16) -ne 3203383518) { break }   # 0xBEEFC0DE
            $transaction = [BitConverter]::ToInt64($head, 144)
            if ($transaction -gt $newest) { $newest, $entries = $transaction, [BitConverter]::ToInt64($head, 120) }
            if ($copy -eq 1) { $at = [BitConverter]::ToUInt32($head, 40) }   # the page size
        }
        return $entries
    } finally { $file.Dispose() }
}

# A table's index is built when its file holds at least one tag.
function Test-Index([string]$Folder) { return (Get-IndexEntries $Folder) -gt 0 }

# An app with its own table definitions (tables\*.dts in its folder) builds its
# tables from them; the others copy theirs. tables.stamp in the copy says which
# definitions made it: a copy made from others, or from none, is moved aside once.
$madeCopy = $false
$buildTables = Get-ChildItem -Path (Join-Path (Join-Path $appDir 'tables') '*.dts') -ErrorAction SilentlyContinue | Select-Object -First 1
if ($Server) {
    if ($Server -notmatch '^([^:/]+):\d+/(.+)$') { throw "-Server must be host:port/database, e.g. 127.0.0.1:8766/cascade" }
    $database = $Matches[2]
    if ($Matches[1] -in '127.0.0.1', 'localhost') { Add-AppTables }
    if (-not $buildTables -or $Matches[1] -notin '127.0.0.1', 'localhost') { Start-Client; return }
}
$tablesLog = Join-Path $dataDir 'tables.log'
$stampFile = Join-Path $dataDir 'tables.stamp'
$stamp = if ($buildTables) { (Get-ChildItem -LiteralPath (Join-Path $appDir 'tables') -File | Sort-Object Name | Get-FileHash).Hash -join ' ' } else { '' }
$madeFrom = if (Test-Path -LiteralPath $stampFile) { (Get-Content -LiteralPath $stampFile -Raw).Trim() } else { '' }
$oldTables = $stamp -ne $madeFrom
if (($Reset -or $oldTables) -and (Test-Path -LiteralPath $dataDir)) {
    if (-not $Reset) {
        $why = if ($madeFrom) { "This app's tables have new definitions" } else { "This app's copy was not finished, or is from before its tables had definitions" }
        Write-Host "$why, so it gets a new copy."
    }
    $aside = Join-Path $appDir ('data.old-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
    try { Move-Item -LiteralPath $dataDir -Destination $aside }
    catch { throw "The old copy $dataDir could not be moved aside, something has it open. Close the app and stop the SQL server (start_sqld.ps1 stop), then start this again. $($_.Exception.Message)" }
    Write-Host "Old copy moved aside (not deleted): $aside"
    try { & (Join-Path $PSScriptRoot 'Clear-OldCopyIndexes.ps1') -AppDir $appDir }
    catch { Write-Warning "The indexes of the older copies were not removed: $($_.Exception.Message)" }
}

$makeRows = Join-Path (Join-Path $appDir 'tables') 'make.py'
if (-not (Test-Path -LiteralPath $dbfDir)) {
    # Rows a program makes: tables\make.py runs before there is a copy to build.
    if ($buildTables -and (Test-Path -LiteralPath $makeRows)) {
        & (Get-HousePython) -I $makeRows | ForEach-Object { Write-Host $_ }
        if ($LASTEXITCODE -ne 0) { throw "The app's rows were not made; the reason is above." }
    }
    Write-Host "Making the app's data copy in $dataDir"
    $madeCopy = $true
    New-Item -ItemType Directory -Path $dbfDir -Force | Out-Null
    if ($buildTables) {
        New-Item -ItemType Directory -Path (Join-Path $dataDir 'schemas') -Force | Out-Null
        $lines = @("SET PATH DBF $dbfDir", "SET PATH INDEXES $dbfDir", "SET PATH LMDB $dataDir", "SET PATH TMP $dbfDir",
                   "DOTSCRIPT $($row.Folder)/tables/$($buildTables.Name)")   # from the data root, where datarun runs it
        & (Join-Path $repo 'datarun.ps1') -CommandLines $lines *> $tablesLog
        # Every table the row lists, or every one that has a definition.
        $made = if ($listed.Count) { $listed } else {
            Get-ChildItem -LiteralPath (Join-Path $appDir 'tables') -Filter '*.schema.json' | ForEach-Object { $_.Name -replace '\.schema\.json$', '' }
        }
        foreach ($t in $made) {
            if (-not (Test-Path -LiteralPath (Join-Path $dbfDir "$t.dbf"))) { Write-Warning "$t was not built. See $tablesLog" }
        }
        # A table can be built and its rows refused, or cut off when memory runs out. No
        # stamp is written then, so the next start moves this copy aside and builds again.
        $start = Get-StartRows
        $short = foreach ($t in $start.Keys) {
            $has = Get-RowCount (Join-Path $dbfDir "$t.dbf")
            if ($start[$t] -lt 0) { "the file with the rows of $t is gone" }
            elseif ($has -ne $start[$t]) { '{0} has {1} of {2} rows' -f $t, [Math]::Max(0, $has), $start[$t] }
        }
        if ($short) { throw "The app's tables are not complete: $($short -join '; '). The reason is in $tablesLog. Start the app again to build them again." }
        Set-Content -LiteralPath $stampFile -Value $stamp
    } else {
        Get-ChildItem -LiteralPath $tablesDir -File | Where-Object { Test-Listed $_ } | Copy-Item -Destination $dbfDir
    }
    # The display catalog: the database's own, or one made from the row's captions.
    $schemas = Join-Path (Split-Path -Parent $tablesDir) 'schemas'
    $captions = if ($row.Captions) { Join-Data $row.Captions } else { '' }
    if (Test-Path -LiteralPath (Join-Path $schemas 'SYSDISPFLD.dbf')) {
        Copy-Item -LiteralPath $schemas -Destination (Join-Path $dataDir 'schemas') -Recurse
    } elseif ($captions -and (Test-Path -LiteralPath $captions)) {
        # Domains first: a field's display can name one.
        $first = (Get-ChildItem -LiteralPath $dbfDir -Filter '*.dbf' | Select-Object -First 1).FullName
        New-Item -ItemType Directory -Path (Join-Path $dataDir 'schemas') -Force | Out-Null
        $lines = @(Get-ChildItem -LiteralPath $captions -Filter '*.domains.json' | ForEach-Object { "DDL DISPLAY FROM $($_.FullName) TO $first" })
        foreach ($j in Get-ChildItem -LiteralPath $captions -Filter '*.display.json') {
            $table = Join-Path $dbfDir ($j.Name -replace '\.display\.json$', '.dbf')
            if (Test-Path -LiteralPath $table) { $lines += "DDL DISPLAY FROM $($j.FullName) TO $table" }
        }
        $captionLog = Join-Path $dataDir 'captions.log'
        & (Join-Path $repo 'datarun.ps1') -CommandLines $lines *> $captionLog
        if (-not (Test-Path -LiteralPath (Join-Path $dataDir 'schemas\SYSDISPFLD.dbf'))) {
            Write-Warning "The captions were not stored, so the lists will show field names. See $captionLog"
        }
    } else {
        Write-Warning "This database has no captions, so the lists will show field names."
    }
}

# A copy made earlier can have lost tables or rows since. Nothing is repaired here: the
# copy may hold work that is nowhere else, so what to do with it is the user's choice.
if (-not $madeCopy) {
    $start = Get-StartRows
    $empty = @($start.Keys | Where-Object { $start[$_] -gt 0 -and (Get-RowCount (Join-Path $dbfDir "$_.dbf")) -le 0 })
    if ($empty) {
        Write-Warning ("{0} table(s) that started with rows have none now: {1}. -Reset makes a new copy and moves this one aside; work done in the app stays in the old one." -f $empty.Count, ($empty -join ' '))
    }
}

# The index of a unique key lies in <table>.kix, and the engine trusts the stamp.txt beside
# it, also when the index is gone: a repeated key would then be accepted (measured on Linux,
# 2026-12-28). The stamp says how many rows the index was made of. Without the stamp the
# engine builds the index again.
$lost = foreach ($stamped in Get-ChildItem -Path (Join-Path $dataDir '*.kix/*/stamp.txt') -File) {
    if ((Get-IndexEntries $stamped.DirectoryName) -gt 0) { continue }
    if ((Get-Content -LiteralPath $stamped.FullName -Raw) -notmatch '\srows=[1-9]') { continue }   # made of no rows
    Move-Item -LiteralPath $stamped.FullName -Destination ($stamped.FullName + '.old') -Force
    $stamped.Directory.Name
}
if ($lost) { Write-Host "Key indexes that were lost, which the engine builds again when it next needs them: $($lost -join ' ')" }

# The row's primary keys, stamped on the copy once.
$keyLog = Join-Path $dataDir 'keys.log'
if ($row.Keys -and -not (Test-Path -LiteralPath $keyLog)) {
    $lines = @("SET PATH DBF $dbfDir")
    foreach ($k in ($row.Keys -split '\s+')) {
        $table, $field = $k -split '\.', 2
        $lines += @("USE $table NOINDEX", "SET UNIQUE FIELD $field PRIMARY", 'CLOSE ALL')
    }
    & (Join-Path $repo 'datarun.ps1') -CommandLines $lines *> $keyLog
}

Add-AppTables

# Every run: a table with a CDX in the copy but no LMDB index gets one, built from
# the copy's CURRENT rows (BUILDLMDB reads the table, so edits are kept). A CDX
# is copied in only where the copy has none.
if ($row.Indexes -and -not $NoIndexBuild) {
    foreach ($c in Get-ChildItem -LiteralPath (Join-Data $row.Indexes) -Filter '*.cdx') {
        $dest = Join-Path $dbfDir $c.Name
        if ((Test-Path -LiteralPath (Join-Path $dbfDir ($c.BaseName + '.dbf'))) -and -not (Test-Path -LiteralPath $dest)) {
            Copy-Item -LiteralPath $c.FullName -Destination $dest
        }
    }
    $tables = Get-ChildItem -LiteralPath $dbfDir -Filter '*.cdx' |
        Where-Object { -not (Test-Index (Join-Path $dataDir ($_.Name + '.d'))) } |
        ForEach-Object { $_.BaseName }
    if ($tables) {
        $lines = @(
            "SET PATH DBF $dbfDir",
            "SET PATH INDEXES $dbfDir",
            "SET PATH LMDB $dataDir"
        )
        foreach ($t in $tables) { $lines += @("USE $t", 'BUILDLMDB YES QUIET', 'CLOSE ALL') }
        Write-Host ("Building LMDB indexes for {0} table(s) that have none yet" -f @($tables).Count)
        $buildLog = Join-Path $dataDir 'index_build.log'
        & (Join-Path $repo 'datarun.ps1') -CommandLines $lines *> $buildLog
        Write-Host "Index build log: $buildLog"
        $total = @(Get-ChildItem -LiteralPath $dbfDir -Filter '*.cdx').Count
        $built = @(Get-ChildItem -LiteralPath $dataDir -Directory -Filter '*.cdx.d' | Where-Object { Test-Index $_.FullName }).Count
        Write-Host ("LMDB envs in the copy: {0} of {1}" -f $built, $total)
        if ($built -lt $total) {
            Write-Warning "Some indexes were not built; the app will name them when it opens those tables."
        }
    }
}

if ($Server) {
    if ($madeCopy) {
        Write-Host "These tables are new. The server on this computer finds them by this line in dottalkpp\data\sqld.json, under databases (then: .\start_sqld.ps1 restart):"
        Write-Host ('    "{0}": {{ "path": "{1}", "access": "read_write", "lmdb": "{2}" }}' -f $database, ($dbfDir -replace '\\', '/'), ($dataDir -replace '\\', '/'))
    }
    Start-Client
    return
}

# The app starts the way the shell starts (wx_host.cpp boot()): the house data
# root names the BIN slot, so INIT runs dottalkpp\bin\dottalkpp.ini and init.ini;
# the copy's own folders are the DBF/INDEXES and LMDB slots.
Remove-Item Env:UIDEF_SERVER, Env:UIDEF_SERVER_MEMBER, Env:UIDEF_SERVER_TOKEN_FILE -ErrorAction SilentlyContinue
$env:UIDEF_DBF_ROOT  = $dbfDir
$env:UIDEF_LMDB_ROOT = $dataDir
$env:UIDEF_MENU      = $menuCopy
$env:UIDEF_THEMES    = $themesCopy
$env:UIDEF_PREFS     = if (Test-Path -LiteralPath $prefsCopy) { $prefsCopy } else { $prefsShipped }
$env:UIDEF_REGIONS   = if (Test-Path -LiteralPath $regionsCopy) { $regionsCopy } else { $regionsShipped }
$env:UIDEF_WORDS     = Get-Words
if ($row.Work) {   # an app with input forms: what runs work\work.py, and what writes its tables
    $env:UIDEF_PYTHON = Get-HousePython
    $env:UIDEF_ENGINE = Join-Path $repo 'dottalkpp\bin\dottalkpp.exe'
}
$null = Test-App -Quiet
Start-App $dataDir "Data copy: $dataDir"
