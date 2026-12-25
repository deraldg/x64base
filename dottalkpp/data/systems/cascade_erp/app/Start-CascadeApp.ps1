# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: launch of cascade_app (the generated Cascade ERP sample app) over its own data copy
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: .\cascade_app.run.ps1 [-CheckMenu] [-Reset] [-NoIndexBuild] [-Exe <path>] [-Server host:port/db [-Member <member.key>]]
# invoked_by: cascade_app.run.ps1 at the repo root (portal launcher.cascade_app)
#
# The app always writes to a COPY (owner ruling 2026-12-17): Cascade's own files
# in ..\dbf, ..\indexes and ..\schemas are also the ODBC, Access and SQLite
# comparison data. The copy lives in .\data (gitignored) and is kept between
# runs, so edits made in the app stay.
#
# First run (or -Reset): copies ..\dbf\*, ..\indexes\*.cdx and ..\schemas into
# .\data, then builds each table's LMDB index once with BUILDLMDB through the
# house CLI (datarun.ps1). The app keeps those indexes current on every write
# (PR 352). -Reset MOVES the old copy aside to data.old-<stamp>; nothing is
# deleted.
#
# Layout the app expects (wx_host.cpp + the index attach step):
#   data\dbf\CASCADE_*.dbf + CASCADE_*.cdx   tables and their CDX containers
#   data\schemas\SYSDISP*.dbf                captions/formats (DESCRIBE), beside dbf
#   data\CASCADE_*.cdx.d\                    LMDB envs; the app runs with cwd = data
#
# The app's menu is a table (GUI app harness step 1): menu\CASCADE_App_Menu.dbf
# is the one that ships, data\dbf\CASCADE_App_Menu.dbf the copy the app reads
# and you change. UIDEF_MENU names it. With -Server the same copy is read, or
# the shipped one when there is no data copy. Every start checks it and names the
# rows to fix (cascade_menu_check, built with the app); -CheckMenu only checks,
# starts nothing, and ends with 0 when there is nothing to fix.
#
# Client mode (-Server, AIF-196 J1 step 4; owner 2026-12-17 "definitely go client
# mode"): the app opens no table itself and asks x64base_sqld over XWP instead.
#   .\cascade_app.run.ps1 -Server 127.0.0.1:8766/cascade
# -Member names who logs in (default member.ai.cascadeapp, which needs the
# data.sql.read grant); its token is read from the file USER TOKEN writes,
# %LOCALAPPDATA%\x64base\bbs\tokens\<member>.token. The token never goes on a
# command line. No data copy is made or touched in this mode; grids are read-only
# until writes by primary key (J5).
[CmdletBinding()]
param(
    [switch]$CheckMenu,
    [switch]$Reset,
    [switch]$NoIndexBuild,
    [string]$Exe = '',
    [string]$Server = '',
    [string]$Member = 'member.ai.cascadeapp'
)
$ErrorActionPreference = 'Stop'

$appDir  = $PSScriptRoot
$sysDir  = Split-Path -Parent $appDir                       # systems\cascade_erp
$repo    = (Resolve-Path (Join-Path $appDir '..\..\..\..\..')).Path
$dataDir = Join-Path $appDir 'data'
$dbfDir  = Join-Path $dataDir 'dbf'
$menuShipped = Join-Path $appDir 'menu\CASCADE_App_Menu.dbf'
$menuCopy    = Join-Path $dbfDir 'CASCADE_App_Menu.dbf'

function Find-AppExe {
    if ($Exe) {
        if (-not (Test-Path -LiteralPath $Exe)) { throw "No cascade_app at -Exe $Exe" }
        return Get-Item -LiteralPath $Exe
    }
    $roots = Get-ChildItem -LiteralPath $repo -Directory -Filter 'build*' -ErrorAction SilentlyContinue
    $found = foreach ($r in $roots) {
        Get-ChildItem -LiteralPath $r.FullName -Recurse -File -Filter 'cascade_app.exe' -ErrorAction SilentlyContinue
    }
    $pick = $found | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $pick) {
        throw ("cascade_app.exe is not built. Run: python gui\uidef\build_workbench.py, then " +
               "cmake --build build\uidef-native --config Release --target cascade_app")
    }
    return $pick
}

# Says what is wrong with a menu table, by the rules the app uses. Returns the
# checker's exit code: 0 nothing to fix, 1 rows to fix, 2 it cannot be read.
function Test-MenuTable([string]$Menu, [switch]$Quiet) {
    $PSNativeCommandUseErrorActionPreference = $false
    $exe = Join-Path (Find-AppExe).DirectoryName 'cascade_menu_check.exe'
    if (-not (Test-Path -LiteralPath $exe)) {
        if ($Quiet) { return 0 }
        throw "The menu checker is not built ($exe). Build cascade_app again; it comes with it."
    }
    $tables = if (Test-Path -LiteralPath $dbfDir) { $dbfDir } else { Join-Path $sysDir 'dbf' }
    $said = @(& $exe $Menu --tables $tables 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    if ($rc -ne 0 -or -not $Quiet) { $said | ForEach-Object { Write-Host $_ } }
    return $rc
}

if ($CheckMenu) {
    $menu = if (Test-Path -LiteralPath $menuCopy) { $menuCopy } else { $menuShipped }
    exit (Test-MenuTable $menu)
}

if ($Server) {
    if ($Server -notmatch '^[^:/]+:\d+/.+$') { throw "-Server must be host:port/database, e.g. 127.0.0.1:8766/cascade" }
    $tokenFile = Join-Path $env:LOCALAPPDATA ('x64base\bbs\tokens\' + $Member + '.token')
    if (-not (Test-Path -LiteralPath $tokenFile)) {
        throw ("No token file for $Member at $tokenFile. As the owner, in the CLI: " +
               "USER ADD $Member AI ; USER GRANT data.sql.read TO $Member ; USER TOKEN $Member ; USER SAVE")
    }
    $app = Find-AppExe
    $runDir = Join-Path $appDir 'client'
    $logDir = Join-Path $runDir 'logs'
    New-Item -ItemType Directory -Path $logDir -Force | Out-Null
    $log = Join-Path $logDir ('cascade_app-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.log')
    Remove-Item Env:UIDEF_DBF_ROOT, Env:UIDEF_LMDB_ROOT -ErrorAction SilentlyContinue
    $env:UIDEF_DATA_ROOT         = Join-Path $repo 'dottalkpp\data'
    $env:UIDEF_SERVER            = $Server
    $env:UIDEF_SERVER_MEMBER     = $Member
    $env:UIDEF_SERVER_TOKEN_FILE = $tokenFile
    $env:UIDEF_MENU = if (Test-Path -LiteralPath $menuCopy) { $menuCopy } else { $menuShipped }
    $null = Test-MenuTable $env:UIDEF_MENU -Quiet
    $env:PATH = $app.DirectoryName + [IO.Path]::PathSeparator + $env:PATH
    Write-Host ("cascade_app: {0} (built {1})" -f $app.FullName, $app.LastWriteTime)
    Write-Host "Client mode: server $Server as $Member (no local tables opened)"
    Start-Process -FilePath $app.FullName -WorkingDirectory $runDir `
        -RedirectStandardOutput $log -RedirectStandardError ($log + '.err')
    Write-Host "Console output: $log"
    return
}

if ($Reset -and (Test-Path -LiteralPath $dataDir)) {
    $aside = Join-Path $appDir ('data.old-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
    Move-Item -LiteralPath $dataDir -Destination $aside
    Write-Host "Old copy moved aside (not deleted): $aside"
}

if (-not (Test-Path -LiteralPath $dbfDir)) {
    Write-Host "Making the app's data copy in $dataDir"
    New-Item -ItemType Directory -Path $dbfDir -Force | Out-Null
    Copy-Item -Path (Join-Path $sysDir 'dbf\*') -Destination $dbfDir
    Copy-Item -Path (Join-Path $sysDir 'indexes\*.cdx') -Destination $dbfDir
    $schemas = Join-Path $sysDir 'schemas'
    if (Test-Path -LiteralPath (Join-Path $schemas 'SYSDISPFLD.dbf')) {
        Copy-Item -LiteralPath $schemas -Destination (Join-Path $dataDir 'schemas') -Recurse
    } else {
        Write-Warning ("No display catalog in $schemas (it is not committed): the grids will show field " +
                       "names. Run scripts\cascade_erp_display.dts, then .\cascade_app.run.ps1 -Reset.")
    }

}

# A copy without the menu table (made before the menu was one) gets it.
if (-not (Test-Path -LiteralPath $menuCopy)) { Copy-Item -LiteralPath $menuShipped -Destination $menuCopy }

# Every run: a table with a CDX in the copy but no LMDB env gets one, built from
# the copy's CURRENT rows (BUILDLMDB reads the table, so edits are kept). This
# also fills in a copy made before the launcher existed, which had no CDX files:
# the system's CDX containers are copied in only where the copy has none.
if (-not $NoIndexBuild) {
    foreach ($c in Get-ChildItem -LiteralPath (Join-Path $sysDir 'indexes') -Filter '*.cdx') {
        $dest = Join-Path $dbfDir $c.Name
        if ((Test-Path -LiteralPath (Join-Path $dbfDir ($c.BaseName + '.dbf'))) -and -not (Test-Path -LiteralPath $dest)) {
            Copy-Item -LiteralPath $c.FullName -Destination $dest
        }
    }
    $tables = Get-ChildItem -LiteralPath $dbfDir -Filter '*.cdx' |
        Where-Object { -not (Test-Path -LiteralPath (Join-Path $dataDir ($_.Name + '.d'))) } |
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
        $built = @(Get-ChildItem -LiteralPath $dataDir -Directory -Filter '*.cdx.d').Count
        Write-Host ("LMDB envs in the copy: {0} of {1}" -f $built, $total)
        if ($built -lt $total) {
            Write-Warning "Some indexes were not built; the app will name them when it opens those tables."
        }
    }
}

$app = Find-AppExe
Write-Host ("cascade_app: {0} (built {1})" -f $app.FullName, $app.LastWriteTime)
Write-Host "Data copy:   $dataDir"
$logDir = Join-Path $dataDir 'logs'
New-Item -ItemType Directory -Path $logDir -Force | Out-Null
$log = Join-Path $logDir ('cascade_app-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.log')

# The app starts the way the shell starts (wx_host.cpp boot()): the house data
# root names the BIN slot, so INIT runs dottalkpp\bin\dottalkpp.ini and init.ini;
# the copy's own folders are the DBF/INDEXES and LMDB slots.
Remove-Item Env:UIDEF_SERVER, Env:UIDEF_SERVER_MEMBER, Env:UIDEF_SERVER_TOKEN_FILE -ErrorAction SilentlyContinue
$env:UIDEF_DATA_ROOT = Join-Path $repo 'dottalkpp\data'
$env:UIDEF_DBF_ROOT  = $dbfDir
$env:UIDEF_LMDB_ROOT = $dataDir
$env:UIDEF_MENU      = $menuCopy
$null = Test-MenuTable $menuCopy -Quiet
$env:PATH = $app.DirectoryName + [IO.Path]::PathSeparator + $env:PATH
Start-Process -FilePath $app.FullName -WorkingDirectory $dataDir `
    -RedirectStandardOutput $log -RedirectStandardError ($log + '.err')
Write-Host "Console output: $log"
