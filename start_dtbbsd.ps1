# @dottalk.file v1
# subsystem: bbs
# layer: launcher
# owns: start, stop, restart, rebuild and status of the BBS daemon dottalk_bbsd through its DotTalkBBSD scheduled task
# project: project.x64base.runtime
# lane: AIF-052
# owner: member.derald
# status: candidate
# entry: .\start_dtbbsd.ps1 start|stop|restart|rebuild|status
# invoked_by: manual; build.ps1 (rebuild)
# start_dtbbsd.ps1 -- start, stop, rebuild or report the BBS daemon (dottalk_bbsd).
#
#   .\start_dtbbsd.ps1 start    start the DotTalkBBSD scheduled task, wait for 127.0.0.1:8765
#   .\start_dtbbsd.ps1 stop     end the task AND kill the process (the task stop alone leaves it running)
#   .\start_dtbbsd.ps1 restart  stop then start: puts a freshly linked exe live
#   .\start_dtbbsd.ps1 rebuild  relink the daemon (Release) WHILE IT RUNS, then restart it
#   .\start_dtbbsd.ps1 status   show the process, the listener, and whether the running copy is stale
#
# start, stop and restart need an ELEVATED shell: the task starts the daemon at logon, so an
# unelevated shell can neither start the task nor end the process (CLAUDE.md, BBS daemon).
# rebuild needs elevation ONLY for its final restart; unelevated it links and then says,
# loudly, that the old copy is still the one serving.
#
# WHY REBUILD MOVES THE EXE ASIDE (2026-12-13). A running daemon holds dottalk_bbsd.exe open,
# so a plain `cmake --build ... --target dottalk_bbsd` fails LNK1104 (cannot open OUTPUT).
# Windows refuses to overwrite or delete a running image but DOES allow it to be renamed:
# the process keeps its mapped image, and the linker writes a new file at the old name.
# Measured 2026-12-13: daemon pid 5348 kept serving through rename + link, downtime zero;
# the only downtime is the restart. The moved-aside copy stays in use until that restart,
# so this script never deletes it -- it lists the leftovers instead.
#
# WHY STATUS CHECKS STALENESS. build.ps1 rebuilds the daemon since 2026-12-24 (it left it
# out before, OI-022), but only an elevated build can restart it, and a bare cmake build
# of another target does not touch it. So the daemon can still fall behind. status compares the running process's start time with the exe on
# disk, and the exe with the static libraries it links, and says which one is behind.

param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet('start', 'stop', 'restart', 'rebuild', 'status')]
    [string]$Action,

    # rebuild only: link, but leave the running daemon alone.
    [switch]$NoRestart,

    # rebuild only: the CMake build tree. Default: the one the scheduled task runs from.
    [string]$BuildDir = ''
)

$ErrorActionPreference = 'Stop'
$taskName = 'DotTalkBBSD'
$port     = 8765
$config   = 'Release'      # house rule: builds are always Release
$bbsdLibs = @('xbase', 'memo', 'dottalk_inx_payload', 'xindex')

function Test-Elevated {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    (New-Object Security.Principal.WindowsPrincipal $id).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

# The exe the scheduled task actually launches, read from the task, so this script follows
# the task if it is ever re-registered. Falls back to this clone's default output path.
function Get-DaemonExePath {
    $task = Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
    if ($task) {
        foreach ($a in $task.Actions) {
            $text = "$($a.Execute) $($a.Arguments)"
            $m = [regex]::Match($text, '(?i)("?)([A-Za-z]:\\[^"]*?dottalk_bbsd\.exe)\1')
            if ($m.Success) { return $m.Groups[2].Value }
        }
    }
    return (Join-Path $PSScriptRoot "build\$config\dottalk_bbsd.exe")
}

# build\Release\dottalk_bbsd.exe -> build
function Get-BuildDir([string]$exe) { Split-Path -Parent (Split-Path -Parent $exe) }

function Get-ProcessStart([int]$procId) {
    $p = Get-CimInstance Win32_Process -Filter "ProcessId=$procId" -ErrorAction SilentlyContinue
    if ($p) { return $p.CreationDate }
    return $null
}

function Show-Staleness {
    $exe = Get-DaemonExePath
    if (-not (Test-Path -LiteralPath $exe)) {
        Write-Host "exe: $exe is MISSING" -ForegroundColor Red
        return
    }
    $exeTime = (Get-Item -LiteralPath $exe).LastWriteTime
    Write-Host ("exe: {0}, linked {1:yyyy-MM-dd HH:mm:ss}" -f $exe, $exeTime)

    $stale = $false
    foreach ($p in @(Get-Process dottalk_bbsd -ErrorAction SilentlyContinue)) {
        $started = Get-ProcessStart $p.Id
        if ($null -eq $started) { continue }
        if ($started -lt $exeTime) {
            Write-Host ("STALE: pid {0} started {1:yyyy-MM-dd HH:mm:ss}, BEFORE the exe on disk was linked." -f $p.Id, $started) -ForegroundColor Yellow
            Write-Host "  The daemon is serving an older copy. Put the new one live (elevated): .\start_dtbbsd.ps1 restart" -ForegroundColor Yellow
            $stale = $true
        }
    }

    $buildDir = Get-BuildDir $exe
    $newer = @()
    foreach ($lib in $bbsdLibs) {
        $hit = Get-ChildItem -Path (Join-Path $buildDir 'src') -Recurse -Filter "$lib.lib" -ErrorAction SilentlyContinue |
               Where-Object { $_.DirectoryName -like "*\$config" } | Select-Object -First 1
        if ($hit -and $hit.LastWriteTime -gt $exeTime) { $newer += $hit }
    }
    if ($newer.Count -gt 0) {
        foreach ($n in $newer) {
            Write-Host ("STALE: {0} ({1:yyyy-MM-dd HH:mm:ss}) is newer than the daemon exe." -f $n.Name, $n.LastWriteTime) -ForegroundColor Yellow
        }
        Write-Host "  The engine was rebuilt but the daemon was not. Run: .\start_dtbbsd.ps1 rebuild" -ForegroundColor Yellow
        $stale = $true
    }
    if (-not $stale) { Write-Host "fresh: the running daemon matches the exe, and the exe is newer than its libraries." }
}

# The daemon's own listener: 127.0.0.1:$port owned by a dottalk_bbsd process.
# Other processes may hold $port on other addresses -- `tailscale serve` (PR 25)
# binds it on the Tailscale IPs as tailscaled -- and must not count as the daemon
# being up (2026-12-17: they ended the start wait at once and restart reported
# a false failure while the daemon was still launching).
function Get-DaemonListener {
    $ids = @(Get-Process dottalk_bbsd -ErrorAction SilentlyContinue | ForEach-Object { $_.Id })
    if ($ids.Count -eq 0) { return @() }
    return @(Get-NetTCPConnection -LocalAddress 127.0.0.1 -LocalPort $port -State Listen -ErrorAction SilentlyContinue |
        Where-Object { $ids -contains $_.OwningProcess })
}

function Show-DaemonState {
    $procs = @(Get-Process dottalk_bbsd -ErrorAction SilentlyContinue)
    $listen = @(Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue)
    if ($procs.Count -eq 0) { Write-Host "dottalk_bbsd: not running" }
    foreach ($p in $procs) {
        $started = Get-ProcessStart $p.Id
        $when = if ($started) { $started.ToString('yyyy-MM-dd HH:mm:ss') } else { 'start time unknown' }
        Write-Host ("dottalk_bbsd: running, pid {0}, started {1}" -f $p.Id, $when)
    }
    $daemonIds = @($procs | ForEach-Object { $_.Id })
    if ($listen.Count -eq 0) { Write-Host "port ${port}: not listening" }
    foreach ($l in $listen) {
        $owner = if ($daemonIds -contains $l.OwningProcess) { 'dottalk_bbsd' } else {
            $o = Get-Process -Id $l.OwningProcess -ErrorAction SilentlyContinue
            if ($o) { "$($o.Name), not the daemon" } else { 'not the daemon' }
        }
        Write-Host ("port {0}: listening on {1}, pid {2} ({3})" -f $port, $l.LocalAddress, $l.OwningProcess, $owner)
    }
    $task = Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
    if ($task) { Write-Host ("task {0}: {1}" -f $taskName, $task.State) } else { Write-Host "task ${taskName}: not registered" }
    return ($procs.Count -gt 0)
}

function Assert-Elevated([string]$what) {
    if (Test-Elevated) { return }
    Write-Host "start_dtbbsd: '$what' needs an ELEVATED PowerShell (Run as administrator)." -ForegroundColor Red
    Write-Host "  The daemon runs from a logon task, so an unelevated shell gets 'Access is denied'."
    Write-Host "  'status' works without elevation; 'rebuild' links without it."
    exit 1
}

function Start-Daemon {
    if (@(Get-Process dottalk_bbsd -ErrorAction SilentlyContinue).Count -gt 0) {
        Write-Host "start_dtbbsd: already running."
        [void](Show-DaemonState)
        return 0
    }
    Start-ScheduledTask -TaskName $taskName | Out-Null
    $deadline = (Get-Date).AddSeconds(20)
    while ((Get-Date) -lt $deadline) {
        if ((Get-DaemonListener).Count -gt 0) { break }
        Start-Sleep -Milliseconds 500
    }
    $up = Show-DaemonState
    if (-not $up) {
        Write-Host "start_dtbbsd: the task started but no dottalk_bbsd process is running. See D:\code\_bbsd_logs\bbsd.log" -ForegroundColor Red
        # The daemon says why it will not serve a lost store; show that line here.
        Get-Content -LiteralPath 'D:\code\_bbsd_logs\bbsd.log' -Tail 5 -ErrorAction SilentlyContinue |
            Where-Object { $_ -match 'REFUSED TO START' } | Select-Object -Last 1 | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
        return 2
    }
    if ((Get-DaemonListener).Count -eq 0) {
        Write-Host "start_dtbbsd: dottalk_bbsd is running but not listening on 127.0.0.1:${port} after 20s. See D:\code\_bbsd_logs\bbsd.log" -ForegroundColor Red
        return 2
    }
    return 0
}

function Stop-Daemon {
    Stop-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue | Out-Null
    Get-Process dottalk_bbsd -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Seconds 1
    $still = Show-DaemonState
    if ($still) {
        Write-Host "start_dtbbsd: dottalk_bbsd is STILL running." -ForegroundColor Red
        return 2
    }
    Write-Host "start_dtbbsd: stopped."
    return 0
}

function Test-FileLocked([string]$path) {
    try {
        $fs = [IO.File]::Open($path, 'Open', 'ReadWrite', 'None')
        $fs.Close()
        return $false
    } catch {
        return $true
    }
}

function Invoke-Rebuild {
    $exe = Get-DaemonExePath
    if ($BuildDir) {
        # Another tree's build (a lane worktree) never restarts the house daemon.
        $own = Join-Path (Resolve-Path -LiteralPath $BuildDir).Path "$config\dottalk_bbsd.exe"
        if ($own -ne $exe) { $script:NoRestart = $true; $exe = $own }
    }
    $buildDir = Get-BuildDir $exe
    if (-not (Test-Path -LiteralPath (Join-Path $buildDir 'CMakeCache.txt'))) {
        Write-Host "start_dtbbsd: no CMakeCache.txt in $buildDir -- configure the build tree first." -ForegroundColor Red
        return 1
    }

    $before = if (Test-Path -LiteralPath $exe) { (Get-Item -LiteralPath $exe).LastWriteTime } else { $null }

    # First pass in place. If the exe is up to date MSBuild never opens it, so nothing is
    # moved and nothing needs a restart. Only a link that hits the running image's lock
    # (LNK1104) earns the move-aside -- a compile error must not be "fixed" by renaming.
    Write-Host ">>> cmake --build $buildDir --config $config --target dottalk_bbsd"
    $out = @(cmake --build $buildDir --config $config --target dottalk_bbsd 2>&1 | ForEach-Object { "$_" })
    $rc = $LASTEXITCODE
    # A held exe is expected here and handled below, so it is not shown as a fatal error.
    $exeHeld = (Test-Path -LiteralPath $exe) -and (Test-FileLocked $exe)
    $out | ForEach-Object {
        if ($exeHeld -and $_ -match 'LNK1104' -and $_ -match 'dottalk_bbsd\.exe') { '  (the daemon is running and holds its exe: expected, handled next)' } else { $_ }
    } | Out-Host

    $aside = $null
    $lockedLink = ($rc -ne 0) -and ($out -match 'LNK1104') -and $exeHeld
    if ($lockedLink) {
        # Running image: rename it out of the linker's way. Never delete it; it is in use.
        $aside = '{0}.prev-{1:yyyyMMdd-HHmmss}' -f $exe, (Get-Date)
        Move-Item -LiteralPath $exe -Destination $aside
        Write-Host "start_dtbbsd: the running daemon holds its exe; moved it aside to $aside and relinking"
        cmake --build $buildDir --config $config --target dottalk_bbsd | Out-Host
        $rc = $LASTEXITCODE
    }

    if ($rc -eq 0 -and $null -ne $before -and (Get-Item -LiteralPath $exe).LastWriteTime -eq $before) {
        Write-Host "start_dtbbsd: dottalk_bbsd is already up to date; nothing relinked, no restart needed."
        Show-Staleness
        return 0
    }

    if ($rc -ne 0) {
        Write-Host "start_dtbbsd: BUILD FAILED (exit $rc). The running daemon is untouched." -ForegroundColor Red
        if ($aside -and -not (Test-Path -LiteralPath $exe)) {
            Move-Item -LiteralPath $aside -Destination $exe
            Write-Host "  Put the previous exe back at $exe so the task can still start it."
        }
        return 3
    }
    Write-Host ("start_dtbbsd: linked {0} at {1:yyyy-MM-dd HH:mm:ss}" -f $exe, (Get-Item -LiteralPath $exe).LastWriteTime)

    $running = @(Get-Process dottalk_bbsd -ErrorAction SilentlyContinue).Count -gt 0
    $result = 0
    if ($NoRestart) {
        Write-Host "start_dtbbsd: -NoRestart given; the running daemon is still the OLD copy." -ForegroundColor Yellow
    } elseif (-not (Test-Elevated)) {
        if ($running) {
            Write-Host "start_dtbbsd: NEW EXE LINKED, BUT THE DAEMON STILL SERVING IS THE OLD COPY." -ForegroundColor Yellow
            Write-Host "  This shell is not elevated, so it cannot restart the task. From an elevated PowerShell:" -ForegroundColor Yellow
            Write-Host "    cd $PSScriptRoot; .\start_dtbbsd.ps1 restart" -ForegroundColor Yellow
        } else {
            Write-Host "start_dtbbsd: daemon is not running; start it (elevated): .\start_dtbbsd.ps1 start"
        }
    } else {
        if ($running) { $result = Stop-Daemon; if ($result -ne 0) { return $result } }
        $result = Start-Daemon
    }

    $left = @(Get-ChildItem -Path (Split-Path -Parent $exe) -Filter 'dottalk_bbsd.exe.prev-*' -ErrorAction SilentlyContinue)
    if ($left.Count -gt 0) {
        Write-Host "Moved-aside copies (safe to delete once the daemon has restarted onto the new exe):"
        foreach ($f in $left) { Write-Host ("  {0}  {1:yyyy-MM-dd HH:mm:ss}" -f $f.FullName, $f.LastWriteTime) }
    }
    return $result
}

switch ($Action) {
    'status'  { [void](Show-DaemonState); Show-Staleness; exit 0 }
    'rebuild' { exit (Invoke-Rebuild) }
    'start'   { Assert-Elevated $Action; exit (Start-Daemon) }
    'stop'    { Assert-Elevated $Action; $rc = Stop-Daemon; if ($rc -eq 0) { Write-Host "Restart with: .\start_dtbbsd.ps1 start" }; exit $rc }
    'restart' { Assert-Elevated $Action; $rc = Stop-Daemon; if ($rc -ne 0) { exit $rc }; exit (Start-Daemon) }
}
