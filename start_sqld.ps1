# @dottalk.file v1
# subsystem: sqld
# layer: launcher
# owns: start, stop, restart, rebuild, refresh, status and scheduled-task registration of the SQL server x64base_sqld
# project: project.x64base.odbc
# lane: AIF-196
# owner: member.derald
# status: candidate
# entry: .\start_sqld.ps1 start|stop|restart|rebuild|refresh|status|register|unregister [-Config <sqld.json>] [-Exe <path>]
# invoked_by: manual; build.ps1 (rebuild)
# start_sqld.ps1 -- run the x64base SQL server (x64base_sqld) in the background, stop it, and
# report on it (docs/contracts/X64BASE_SQLD_SERVER_V1.md section 7, sub-ruling S-e).
#
#   .\start_sqld.ps1 start      start the listener DETACHED (it outlives this shell), wait for its port
#   .\start_sqld.ps1 stop       ask the listener to stop (its quit event), then wait; kill only if it hangs
#   .\start_sqld.ps1 restart    stop then start: puts a freshly built exe live
#   .\start_sqld.ps1 rebuild    link the server (Release) WHILE IT RUNS, then refresh; build.ps1 calls this
#   .\start_sqld.ps1 refresh    restart the server only if it is older than the exe AND nobody is connected
#   .\start_sqld.ps1 status     listener pid, port, workers, exe staleness, last log lines
#   .\start_sqld.ps1 register -Account <user>   scheduled task X64baseSQLD at boot (ELEVATED)
#   .\start_sqld.ps1 unregister                 remove that task (ELEVATED)
#
# WHY DETACHED (2026-12-17). A server started as a child of a Remote Control or terminal
# shell died when that shell ended. start creates the process through WMI
# (Win32_Process.Create), so it has no parent shell and no console.
#
# WHY A QUIT EVENT. A detached listener has no console, so Ctrl-C cannot reach it. The
# listener watches a named event Local\x64base_sqld_quit_<pid>; stop sets it, and the
# listener stops accepting, tells its workers, waits for them (an open write transaction
# rolls back), and exits. Stop-Process is the fallback after -GraceSeconds.
#
# WHY REBUILD MOVES THE EXE ASIDE (2026-12-24, the start_dtbbsd.ps1 method). A running
# server holds x64base_sqld.exe open, so a plain link fails LNK1104. Windows lets a running
# image be renamed: the process keeps it, and the linker writes a new file at the old name.
#
# WHY REFRESH WAITS FOR IDLE. Each connection is a worker process, and a restart ends it and
# rolls back its open write transaction. So a server with workers is left alone, and refresh
# says so. refresh never starts a server that was not running.
#
# WHY A DEDICATED ACCOUNT (S-e). The BBS daemon's task runs as SYSTEM, which is why
# rebuilding it needs an elevated kill. register refuses SYSTEM and the built-in
# administrator accounts; make a local standard user first, give it read (and, for a
# read_write database, modify) rights on the data folders, then register.
#
# The server reads every secret it needs from the identity catalog; this script never
# takes, prints or stores a member token. register asks for the ACCOUNT's Windows
# password once (Get-Credential) and passes it straight to Register-ScheduledTask.

param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet('start', 'stop', 'restart', 'rebuild', 'refresh', 'status', 'register', 'unregister')]
    [string]$Action,

    # The server's configuration. Default: dottalkpp\data\sqld.json beside this script.
    [string]$Config = '',

    # The exe to run. Default: the newest Release x64base_sqld.exe under build*\ of this clone.
    [string]$Exe = '',

    # register only: the dedicated local account the task runs as (S-e).
    [string]$Account = '',

    # stop: how long to wait for a graceful stop before killing.
    [int]$GraceSeconds = 20,

    # rebuild: the CMake build tree. Default: build\ of this clone.
    [string]$BuildDir = '',

    # rebuild: also build sqld_smoke, so ctest does not grade an older one (build.ps1 passes it).
    [switch]$WithSmoke,

    # rebuild: link, but leave the running server alone.
    [switch]$NoRestart
)

$ErrorActionPreference = 'Stop'
$env:GIT_PAGER = 'cat'
$taskName = 'X64baseSQLD'
$root = $PSScriptRoot
if (-not $Config) { $Config = Join-Path $root 'dottalkpp\data\sqld.json' }

function Test-Elevated {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    (New-Object Security.Principal.WindowsPrincipal $id).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

# sqld.json allows // comments (S-f amended). Drop them outside strings, then parse.
function Read-SqldConfig([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) {
        throw "No server config at $path. Copy tools\sqld\sqld.example.json there and edit the paths."
    }
    $text = Get-Content -LiteralPath $path -Raw
    $sb = New-Object System.Text.StringBuilder
    $inString = $false; $escape = $false; $i = 0
    while ($i -lt $text.Length) {
        $c = $text[$i]
        if ($inString) {
            [void]$sb.Append($c)
            if ($escape) { $escape = $false } elseif ($c -eq '\') { $escape = $true } elseif ($c -eq '"') { $inString = $false }
            $i++; continue
        }
        if ($c -eq '"') { $inString = $true; [void]$sb.Append($c); $i++; continue }
        if ($c -eq '/' -and $i + 1 -lt $text.Length -and $text[$i + 1] -eq '/') {
            while ($i -lt $text.Length -and $text[$i] -ne "`n") { $i++ }
            continue
        }
        [void]$sb.Append($c); $i++
    }
    $cfg = $sb.ToString() | ConvertFrom-Json
    $port = 8766
    if ($cfg.listen -and $cfg.listen.port) { $port = [int]$cfg.listen.port }
    [pscustomobject]@{ Path = (Resolve-Path -LiteralPath $path).Path; Port = $port; Log = [string]$cfg.log }
}

function Get-SqldExe {
    if ($Exe) {
        if (-not (Test-Path -LiteralPath $Exe)) { throw "Exe not found: $Exe" }
        return (Resolve-Path -LiteralPath $Exe).Path
    }
    $found = Get-ChildItem -Path $root -Directory -Filter 'build*' -ErrorAction SilentlyContinue |
        ForEach-Object { Get-ChildItem -Path $_.FullName -Recurse -Filter 'x64base_sqld.exe' -ErrorAction SilentlyContinue } |
        Where-Object { $_.FullName -match '\\Release\\' } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $found) {
        throw "No Release x64base_sqld.exe under $root\build*. Build it: cmake --build build --target x64base_sqld --config Release"
    }
    $found.FullName
}

# Listener = an x64base_sqld process whose command line names this config and is not a worker.
function Get-Listener([string]$configPath) {
    Get-CimInstance Win32_Process -Filter "Name = 'x64base_sqld.exe'" |
        Where-Object { $_.CommandLine -and $_.CommandLine -notmatch '--worker' -and
                       $_.CommandLine.IndexOf($configPath, [StringComparison]::OrdinalIgnoreCase) -ge 0 }
}

# A normal window reads no command line of a program started as administrator, so
# Get-Listener can't tell whose such a server is. On 2026-12-29 the owner was told "not
# running" by stop and "port in use by another process" by start, about his own server.
function Get-HiddenPids {
    if (Test-Elevated) { return @() }
    $all = @(Get-CimInstance Win32_Process -Filter "Name = 'x64base_sqld.exe'" | Where-Object { -not $_.CommandLine })
    # Listeners only: a worker's parent is one of them.
    @($all | Where-Object { $_.ParentProcessId -notin $all.ProcessId } | ForEach-Object { [int]$_.ProcessId })
}

function Get-HiddenHelp([int[]]$pids) {
    "An x64base_sqld is running (pid $($pids -join ', ')) that this window can't control: it was started as administrator, or by another account.`n" +
    "  1. In a PowerShell opened with Run as administrator:  cd $root; .\start_sqld.ps1 stop`n" +
    '  2. Here:  .\start_sqld.ps1 start'
}

function Get-Workers([int]$listenerPid) {
    @(Get-CimInstance Win32_Process -Filter "Name = 'x64base_sqld.exe' AND ParentProcessId = $listenerPid")
}

function Test-PortListening([int]$port) {
    # Not Get-NetTCPConnection: its first call took about 8 s on Grimwood (2026-12-24),
    # and a restart paid that as downtime. This one took 0.03 s.
    $listening = [System.Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties().GetActiveTcpListeners()
    [bool]($listening | Where-Object { $_.Port -eq $port })
}

# What a server that exits at once says on its console. The detached one has none, and
# its log may not be open yet, so run it again with its output kept, for 3 s at most.
function Show-StartError([string]$exePath, [string]$configPath) {
    $out = New-TemporaryFile; $err = New-TemporaryFile
    try {
        $p = Start-Process -FilePath $exePath -ArgumentList ('--config "' + $configPath + '"') -PassThru -WindowStyle Hidden -RedirectStandardOutput $out.FullName -RedirectStandardError $err.FullName
        if (-not $p.WaitForExit(3000)) { $p.Kill(); $p.WaitForExit(); Write-Host 'It stayed up when run a second time; try start again.' }
        Get-Content -LiteralPath $err.FullName, $out.FullName | Select-Object -First 10 | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
    } catch { Write-Host "Could not run it again to see why: $($_.Exception.Message)" }
    finally { Remove-Item -LiteralPath $out.FullName, $err.FullName -Force -ErrorAction SilentlyContinue }
}

function Show-LogTail($cfg, [int]$n = 5) {
    if ($cfg.Log -and (Test-Path -LiteralPath $cfg.Log)) {
        Write-Host "Last $n log lines ($($cfg.Log)):"
        Get-Content -LiteralPath $cfg.Log -Tail $n | ForEach-Object { Write-Host "  $_" }
    }
}

function Start-Sqld {
    $cfg = Read-SqldConfig $Config
    $running = @(Get-Listener $cfg.Path)
    if ($running.Count -gt 0) {
        Write-Host "x64base_sqld is already running for $($cfg.Path): pid $($running[0].ProcessId)."
        return
    }
    if (Test-PortListening $cfg.Port) {
        $hidden = @(Get-HiddenPids)
        if ($hidden.Count) { throw "Port $($cfg.Port) is in use. $(Get-HiddenHelp $hidden)" }
        throw "Port $($cfg.Port) is already in use by another process; change listen.port in $($cfg.Path)."
    }
    $exePath = Get-SqldExe
    $cmd = '"' + $exePath + '" --config "' + $cfg.Path + '"'
    $workDir = Split-Path -Parent $cfg.Path
    # WMI starts it, so the window that ran this script is not its parent. Measured on
    # Grimwood 2026-12-24 with probe processes: one started this way was still alive 8 min
    # after its starter was killed. The job object it lands in is NOT the WMI provider host's
    # (that host is not a member; a few hundred ordinary programs are) and had no
    # kill-on-close and no limits. So being in a job says nothing, and is no longer reported.
    # Still unexplained: one server that ended silently on 2026-12-17.
    $breakaway = 0x01000000
    $startup = New-CimInstance -ClassName Win32_ProcessStartup -ClientOnly -Property @{ CreateFlags = [uint32]$breakaway; ShowWindow = [uint16]0 }
    $r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = $cmd; CurrentDirectory = $workDir; ProcessStartupInformation = $startup }
    if ($r.ReturnValue -ne 0) {
        Write-Host "Starting with the breakaway flag was refused (Win32_Process.Create $($r.ReturnValue)); starting without it."
        $r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = $cmd; CurrentDirectory = $workDir }
    }
    if ($r.ReturnValue -ne 0) { throw "Win32_Process.Create returned $($r.ReturnValue) for: $cmd" }
    $newPid = [int]$r.ProcessId
    $deadline = (Get-Date).AddSeconds(15)
    while ((Get-Date) -lt $deadline) {
        if (Test-PortListening $cfg.Port) { break }
        if (-not (Get-Process -Id $newPid -ErrorAction SilentlyContinue)) {
            Show-LogTail $cfg 10
            Write-Host 'The server said:'
            Show-StartError $exePath $cfg.Path
            throw "x64base_sqld (pid $newPid) exited during start; the reason is above."
        }
        Start-Sleep -Milliseconds 250
    }
    if (-not (Test-PortListening $cfg.Port)) { throw "x64base_sqld (pid $newPid) is running but port $($cfg.Port) is not listening after 15 s." }
    Write-Host "x64base_sqld started: pid $newPid, 127.0.0.1:$($cfg.Port), config $($cfg.Path)"
    Write-Host "  exe $exePath"
    if ($cfg.Log) { Write-Host "  log $($cfg.Log)" }
    if (Test-Elevated) { Write-Host '  started as administrator: only an administrator window can stop or restart it. A normal window is enough to run it.' -ForegroundColor Yellow }
    Write-Host "  keeps running when this window closes; ends when you sign out or restart Windows"
    Write-Host "  (to have Windows start it at boot: .\start_sqld.ps1 register -Account <user>)"
}

function Stop-Sqld {
    $cfg = Read-SqldConfig $Config
    $listeners = @(Get-Listener $cfg.Path)
    if ($listeners.Count -eq 0) {
        $hidden = @(Get-HiddenPids)
        if ($hidden.Count) { throw (Get-HiddenHelp $hidden) }
        Write-Host "x64base_sqld is not running for $($cfg.Path)."
        return
    }
    foreach ($l in $listeners) {
        $lpid = [int]$l.ProcessId
        $asked = $false
        try {
            $ev = [System.Threading.EventWaitHandle]::OpenExisting("Local\x64base_sqld_quit_$lpid")
            [void]$ev.Set(); $ev.Dispose(); $asked = $true
            Write-Host "Asked x64base_sqld pid $lpid to stop (quit event)."
        } catch {
            Write-Host "Could not open the quit event of pid $lpid ($($_.Exception.Message)); it runs in another session or predates the event."
        }
        $deadline = (Get-Date).AddSeconds($GraceSeconds)
        while ($asked -and (Get-Date) -lt $deadline -and (Get-Process -Id $lpid -ErrorAction SilentlyContinue)) { Start-Sleep -Milliseconds 250 }
        if (Get-Process -Id $lpid -ErrorAction SilentlyContinue) {
            $workers = Get-Workers $lpid
            Write-Host "Killing x64base_sqld pid $lpid and $($workers.Count) worker(s)."
            foreach ($w in $workers) { Stop-Process -Id $w.ProcessId -Force -ErrorAction SilentlyContinue }
            Stop-Process -Id $lpid -Force
        } else {
            Write-Host "x64base_sqld pid $lpid stopped."
        }
    }
    Show-LogTail $cfg 3
}

function Test-FileLocked([string]$path) {
    try { $fs = [IO.File]::Open($path, 'Open', 'ReadWrite', 'None'); $fs.Close(); return $false } catch { return $true }
}

# The exe path a listener was STARTED from: the first word of its command line. Not
# ExecutablePath, which may name the moved-aside copy after a rebuild.
function Get-StartedFrom($listener) {
    $m = [regex]::Match([string]$listener.CommandLine, '^\s*(?:"([^"]+)"|(\S+))')
    if ($m.Groups[1].Success) { $m.Groups[1].Value } else { $m.Groups[2].Value }
}

# Moved-aside copies nobody runs any more. Windows refuses to delete a running image, so
# a copy still in use stays and goes at a later refresh.
function Remove-OldCopies([string]$exePath) {
    Get-ChildItem -Path (Split-Path -Parent $exePath) -Filter 'x64base_sqld.exe.prev-*' -ErrorAction SilentlyContinue |
        ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force -ErrorAction SilentlyContinue }
}

# Build once, showing the output; returns the exit code and whether the link hit a held exe.
# -MayBeHeld: the first try, where a held exe is expected and handled, so say that
# instead of printing the linker's "fatal error".
function Invoke-SqldLink([string]$dir, [string[]]$targets, [switch]$MayBeHeld) {
    $ErrorActionPreference = 'Continue'   # a compiler line on stderr is not a script error
    $locked = $false
    cmake --build $dir --config Release --target $targets 2>&1 | ForEach-Object {
        $line = "$_"
        $held = $line -match 'LNK1104' -and $line -match 'x64base_sqld\.exe'
        if ($held) { $locked = $true }
        if ($held -and $MayBeHeld) { Write-Host '  (the server is running and holds its exe: expected, handled next)' } else { Write-Host $line }
    }
    [pscustomobject]@{ Code = $LASTEXITCODE; Locked = $locked }
}

function Invoke-Rebuild {
    $dir = if ($BuildDir) { $BuildDir } else { Join-Path $root 'build' }
    if (-not (Test-Path -LiteralPath (Join-Path $dir 'CMakeCache.txt'))) { throw "No CMakeCache.txt in ${dir}: run .\build.ps1 once first." }
    $dir = (Resolve-Path -LiteralPath $dir).Path
    $target = Join-Path $dir 'Release\x64base_sqld.exe'
    $targets = @('x64base_sqld'); if ($WithSmoke) { $targets += 'sqld_smoke' }

    # In place first: an up-to-date exe is never opened by the linker, so nothing moves.
    # Only a link refused by a held exe earns the move; a compile error does not.
    Write-Host ">>> cmake --build $dir --config Release --target $($targets -join ' ')"
    $r = Invoke-SqldLink $dir $targets -MayBeHeld:((Test-Path -LiteralPath $target) -and (Test-FileLocked $target))
    $aside = $null
    if ($r.Code -ne 0 -and $r.Locked -and (Test-Path -LiteralPath $target) -and (Test-FileLocked $target)) {
        $aside = '{0}.prev-{1:yyyyMMdd-HHmmss}' -f $target, (Get-Date)
        Move-Item -LiteralPath $target -Destination $aside
        Write-Host "start_sqld: the running server holds its exe; moved it to $aside and linking again."
        $r = Invoke-SqldLink $dir $targets
    }
    if ($r.Code -ne 0) {
        if ($aside -and -not (Test-Path -LiteralPath $target)) {
            Move-Item -LiteralPath $aside -Destination $target
            Write-Host "start_sqld: put the previous exe back at $target."
        }
        throw "SQL server build FAILED (exit $($r.Code)). A server that is running was not touched."
    }
    Write-Host ("Built OK: {0} ({1:yyyy-MM-dd HH:mm:ss})" -f $target, (Get-Item -LiteralPath $target).LastWriteTime)
    if ($NoRestart) { Write-Host 'start_sqld: -NoRestart given; a running server keeps its old copy.'; return }
    if (-not $script:Exe) { $script:Exe = $target }   # refresh onto the exe just built
    Update-Sqld
}

function Update-Sqld {
    if (-not (Test-Path -LiteralPath $Config)) { Write-Host "SQL server: not set up here (no $Config); nothing to restart."; return }
    $cfg = Read-SqldConfig $Config
    $exePath = Get-SqldExe
    $listeners = @(Get-Listener $cfg.Path)
    if ($listeners.Count -eq 0) {
        $hidden = @(Get-HiddenPids)
        if ($hidden.Count) {
            Write-Host "SQL server: probably STILL THE OLD BUILD. $(Get-HiddenHelp $hidden)" -ForegroundColor Yellow
            return
        }
        Remove-OldCopies $exePath
        Write-Host 'SQL server: not running; the next start uses the new build.'
        return
    }
    $built = (Get-Item -LiteralPath $exePath).LastWriteTime
    foreach ($l in $listeners) {
        $lpid = [int]$l.ProcessId
        $from = Get-StartedFrom $l
        if ($from -ne $exePath) {
            Write-Host "SQL server: pid $lpid runs $from, not $exePath; left alone." -ForegroundColor Yellow
            return
        }
        if ($l.CreationDate -ge $built) {
            Remove-OldCopies $exePath
            Write-Host "SQL server: pid $lpid already runs this build."
            return
        }
        $task = Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
        if ($task -and "$($task.State)" -eq 'Running') {
            Write-Host "SQL server: STILL THE OLD BUILD. It runs from the task $taskName; from an elevated PowerShell:" -ForegroundColor Yellow
            Write-Host "  Stop-ScheduledTask -TaskName $taskName; Start-ScheduledTask -TaskName $taskName" -ForegroundColor Yellow
            return
        }
        $n = (Get-Workers $lpid).Count
        if ($n -gt 0) {
            Write-Host "SQL server: STILL THE OLD BUILD. $n client(s) are connected to pid $lpid, so it was not restarted." -ForegroundColor Yellow
            Write-Host '  Close them (for example the Cascade app), then run: .\start_sqld.ps1 refresh' -ForegroundColor Yellow
            return
        }
    }
    Write-Host 'SQL server: nobody is connected; restarting it on the new build.'
    $script:Exe = $exePath   # found already: start must not search again while the server is down
    Stop-Sqld
    try { Start-Sqld } catch { throw "THE SQL SERVER IS DOWN: it stopped for the new build and did not start again. $($_.Exception.Message)" }
    Remove-OldCopies $exePath
}

function Show-Status {
    $cfg = Read-SqldConfig $Config
    Write-Host "Config : $($cfg.Path)"
    Write-Host "Port   : 127.0.0.1:$($cfg.Port) listening=$(Test-PortListening $cfg.Port)"
    $exePath = $null
    try { $exePath = Get-SqldExe; Write-Host "Exe    : $exePath ($((Get-Item $exePath).LastWriteTime))" } catch { Write-Host "Exe    : $($_.Exception.Message)" }
    $task = Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
    if ($task) { Write-Host "Task   : $taskName ($($task.State), runs as $($task.Principal.UserId))" } else { Write-Host "Task   : $taskName not registered" }
    $listeners = @(Get-Listener $cfg.Path)
    if ($listeners.Count -eq 0) {
        $hidden = @(Get-HiddenPids)
        Write-Host "Server : $(if ($hidden.Count) { Get-HiddenHelp $hidden } else { 'not running' })"
        Show-LogTail $cfg 3
        return
    }
    foreach ($l in $listeners) {
        $p = Get-Process -Id $l.ProcessId -ErrorAction SilentlyContinue
        $workers = Get-Workers ([int]$l.ProcessId)
        $up = if ($p) { (Get-Date) - $p.StartTime } else { $null }
        Write-Host ("Server : pid {0}, started {1}, up {2:d\.hh\:mm\:ss}, workers {3}" -f $l.ProcessId, $p.StartTime, $up, $workers.Count)
        Write-Host "  cmd  $($l.CommandLine)"
        $parent = Get-CimInstance Win32_Process -Filter "ProcessId = $($l.ParentProcessId)" -ErrorAction SilentlyContinue
        Write-Host ("  parent {0} ({1})" -f $l.ParentProcessId, $(if ($parent) { $parent.Name } else { 'gone' }))
        $from = Get-StartedFrom $l
        if ($p -and $from -and (Test-Path -LiteralPath $from)) {
            if ((Get-Item -LiteralPath $from).LastWriteTime -gt $p.StartTime) {
                Write-Host "  STALE: the exe on disk is newer than the running server. .\start_sqld.ps1 refresh" -ForegroundColor Yellow
            }
        }
        if ($exePath -and $from -and ($from -ne $exePath)) {
            Write-Host "  NOTE: running $from, newest build is $exePath" -ForegroundColor Yellow
        }
    }
    Show-LogTail $cfg 5
}

function Register-Sqld {
    if (-not (Test-Elevated)) { throw 'register needs an elevated PowerShell (Run as administrator).' }
    if (-not $Account) { throw 'register needs -Account <local user>: a dedicated standard account (sub-ruling S-e), not SYSTEM.' }
    $bare = ($Account -split '\\')[-1]
    if ($bare -match '^(SYSTEM|LocalSystem|Administrator|NetworkService|LocalService)$') {
        throw "Refused: $Account. S-e: the server runs as a dedicated low-privilege local account, not a system or administrator account."
    }
    if (-not (Get-LocalUser -Name $bare -ErrorAction SilentlyContinue)) {
        throw "No local user '$bare'. Create it first, for example: New-LocalUser -Name $bare -Description 'x64base SQL server' (then grant it rights on the data folders)."
    }
    $inAdmins = Get-LocalGroupMember -Group 'Administrators' -ErrorAction SilentlyContinue | Where-Object { ($_.Name -split '\\')[-1] -eq $bare }
    if ($inAdmins) { throw "Refused: $bare is in Administrators. S-e asks for a low-privilege account." }
    $cfg = Read-SqldConfig $Config
    $exePath = Get-SqldExe
    $cred = Get-Credential -UserName "$env:COMPUTERNAME\$bare" -Message "Windows password of $bare (used only to register the task)"
    $action = New-ScheduledTaskAction -Execute $exePath -Argument ('--config "' + $cfg.Path + '"') -WorkingDirectory (Split-Path -Parent $cfg.Path)
    $trigger = New-ScheduledTaskTrigger -AtStartup
    $settings = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1) -StartWhenAvailable
    Register-ScheduledTask -TaskName $taskName -Action $action -Trigger $trigger -Settings $settings `
        -User $cred.UserName -Password $cred.GetNetworkCredential().Password -RunLevel Limited -Force | Out-Null
    Write-Host "Registered scheduled task $taskName (at startup, as $($cred.UserName), limited)."
    Write-Host "  $exePath --config $($cfg.Path)"
    Write-Host "Start it now with: Start-ScheduledTask -TaskName $taskName"
    Write-Host "Note: a server started by the task runs in another session, so stop from this script falls back to killing it; use Stop-ScheduledTask -TaskName $taskName first."
}

function Unregister-Sqld {
    if (-not (Test-Elevated)) { throw 'unregister needs an elevated PowerShell (Run as administrator).' }
    if (-not (Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue)) { Write-Host "Task $taskName is not registered."; return }
    Unregister-ScheduledTask -TaskName $taskName -Confirm:$false
    Write-Host "Removed scheduled task $taskName. A server it started is still running until stopped."
}

switch ($Action) {
    'start'      { Start-Sqld }
    'stop'       { Stop-Sqld }
    'restart'    { $Exe = Get-SqldExe; Stop-Sqld; Start-Sqld }   # find the exe before the server is down
    'rebuild'    { Invoke-Rebuild }
    'refresh'    { Update-Sqld }
    'status'     { Show-Status }
    'register'   { Register-Sqld }
    'unregister' { Unregister-Sqld }
}
