# @dottalk.file v1
# subsystem: checks
# layer: tool
# owns: shared waits, data-folder lock and build retries that the PR check scripts dot-source
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: dot-sourced, never run (. (Join-Path $PSScriptRoot 'CheckWait.ps1'))
# invoked_by: the tools/checks/pr/Check-*-Windows.ps1 scripts
# CheckWait.ps1 -- shared waits for the Windows check scripts (tools/checks/pr).
#
# Dot-source it near the top of a check script:
#     . (Join-Path $PSScriptRoot 'CheckWait.ps1')
# (a copy run from D:\code\ccode\tmp finds it with the fallback path below).
#
# Three things every check needs, written once instead of in each script
# (owner go 2026-12-21 PT, after Check-FIELDCALL waited 10 minutes on idle
# MSBuild workers and then failed 38/39 because a second check's curated suite
# ran in the same data folder at the same minute):
#
#   Invoke-CheckBuild    waits for other builds, then runs cmake --build, with
#                        the LNK1104 and Workbench-staging retries the scripts
#                        already had. It no longer waits on idle MSBuild worker
#                        nodes (/nodemode: with no live parent), and its own
#                        build sets MSBUILDDISABLENODEREUSE=1 so it leaves none.
#                        A link refused because the house SQL server runs its
#                        own exe moves that exe aside (Move-CheckHeldServer).
#   Enter-CheckData      takes the development data folder before the first
#   Exit-CheckData       engine run (spec, suite, probe) and gives it back in
#                        the script's finally. Two checks never run specs in
#                        dottalkpp\data at once: the second one waits its turn.
#                        The guard is a lock file held open (freed by Windows if
#                        the script dies) and, when the BBS daemon knows the key,
#                        the conch data:ccode too, so CONCH STATUS shows who
#                        holds the data folder and the queue is first come,
#                        first served.
#
#   Invoke-CheckBuild    also takes the conch build:ccode (the build folder
#                        D:\code\ccode\build) around cmake when the daemon knows
#                        the key (DQ-0226, owner rulings 2026-12-21 PT): checks
#                        queue for the folder first come, first served, and CONCH
#                        STATUS shows who is building. 15-min lease renewed every
#                        5 min; a check waits up to 60 min, then stops naming the
#                        holder. Builds by hand (IDE, cmake) take no lease, so the
#                        process wait still runs after the lease is granted.
#                        Never held together with data:ccode (one conch per
#                        script): a check builds, releases, then takes the data.
#
# Rules this file keeps (see the check-script notes): no function is named
# after an exe or a cmdlet; nothing touches another process's memory.

$script:CheckWaitData = 'D:\code\ccode\dottalkpp\data'
$script:CheckDataLock = $null
$script:CheckDataConch = $false
$script:CheckBuildConch = $false
$script:CheckBuildHeldEnv = $null
# The conch client (Enter-Conch, Release-Conch). Loading it runs nothing.
$script:CheckWaitConchClient = 'D:\code\ccode\tools\git\Assert-GitReady.ps1'
$script:CheckWaitHasConch = $false
if (Test-Path -LiteralPath $script:CheckWaitConchClient) {
    . $script:CheckWaitConchClient
    $script:CheckWaitHasConch = $true
}

# A check starts the engine with fixed settings, never a person's own (include/cli/run_profile.hpp).
# Exit-CheckData puts the old value back, for a check run inside someone's own window.
$script:CheckRunProfileBefore = $env:DOTTALK_RUN_PROFILE
$env:DOTTALK_RUN_PROFILE = 'test'

function Get-CheckOtherBuilds {
    # Compiler, linker, MSBuild, cmake and ninja processes other than this one.
    # An MSBuild worker node (command line holds /nodemode:) whose parent has
    # exited is idle: MSBuild keeps it about 15 minutes for reuse, and it
    # writes nothing. A live build still shows through its own MSBuild, cmake,
    # cl or link process, so dropping idle workers loses no real build.
    $all = @(Get-CimInstance Win32_Process -Filter "Name='MSBuild.exe' OR Name='cl.exe' OR Name='link.exe' OR Name='lib.exe' OR Name='cmake.exe' OR Name='ninja.exe'" -ErrorAction SilentlyContinue |
        Where-Object { $_.ProcessId -ne $PID })
    $live = @(Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | ForEach-Object { $_.ProcessId })
    @($all | Where-Object {
        -not ($_.Name -eq 'MSBuild.exe' -and "$($_.CommandLine)" -match '/nodemode:' -and ($live -notcontains $_.ParentProcessId))
    })
}

function Format-CheckBuilds($procs) {
    ($procs | ForEach-Object {
        $par = Get-CimInstance Win32_Process -Filter "ProcessId=$($_.ParentProcessId)" -ErrorAction SilentlyContinue
        $cmd = "$($_.CommandLine)"; if ($cmd.Length -gt 120) { $cmd = $cmd.Substring(0, 120) + '...' }
        "$($_.Name) PID $($_.ProcessId) (parent $(if ($par) { "$($par.Name) PID $($par.ProcessId)" } else { 'exited' })): $cmd"
    }) -join '; '
}

function Wait-CheckBuilds {
    param([int]$Minutes = 10)
    $deadline = (Get-Date).AddMinutes($Minutes)
    while ((Get-CheckOtherBuilds).Count -gt 0 -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 10 }
}

function Enter-CheckBuildConch {
    # The conch build:ccode, only when this daemon knows the key (a daemon built
    # before DQ-0226 says "unknown key": then the process wait alone guards, and
    # no fallback warning is written). Sets $script:CheckBuildConch; returns a
    # plain-words note for the verdict row. Throws when the 60-min wait runs out
    # (Enter-Conch's message names the holder).
    param([string]$Reason)
    $script:CheckBuildConch = $false
    if (-not $script:CheckWaitHasConch) { return 'process wait only (no conch client: Assert-GitReady.ps1 not found)' }
    if ($global:X64ConchState) { return "process wait only (this script already holds $($global:X64ConchState.Key); one conch at a time)" }
    try {
        $cred = Get-ConchCredential
        $r = Invoke-ConchLine -Line 'STATUS build:ccode' -Cred $cred -TimeoutMs 5000
    }
    catch { return "process wait only (conch not reached: $($_.Exception.Message))" }
    if ($r.Error) { return "process wait only (daemon not reached: $($r.Error))" }
    if ($r.Lines.Count -eq 0 -or $r.Lines[0] -like 'ERR*') {
        return 'process wait only (the daemon does not know build:ccode yet: rebuild and restart dottalk_bbsd)'
    }
    # Enter-Conch writes X64BASE_CONCH_HELD for child scripts and clears it on
    # release; keep a parent's value (another key) intact around this lease.
    $script:CheckBuildHeldEnv = $env:X64BASE_CONCH_HELD
    if ($env:X64BASE_CONCH_HELD) { Remove-Item Env:\X64BASE_CONCH_HELD -ErrorAction SilentlyContinue }
    $started = Get-Date
    try {
        $script:CheckBuildConch = [bool](Enter-Conch -Repo 'D:\code\ccode' -Key 'build:ccode' -Ttl 900 -WaitSeconds 3600 -Reason $Reason)
    }
    catch {
        if ($script:CheckBuildHeldEnv) { $env:X64BASE_CONCH_HELD = $script:CheckBuildHeldEnv }
        throw
    }
    if (-not $script:CheckBuildConch) {
        if ($script:CheckBuildHeldEnv) { $env:X64BASE_CONCH_HELD = $script:CheckBuildHeldEnv }
        return 'process wait only (the conch was not granted; see the warning above)'
    }
    $lease = $global:X64ConchState.Lease
    $secs = [int]((Get-Date) - $started).TotalSeconds
    if ($secs -lt 45) { return "FREE (conch build:ccode lease $lease)" }
    $waited = if ($secs -lt 120) { "$secs s" } else { "$([int]($secs / 60)) min" }
    return "WAITED $waited in the queue (conch build:ccode lease $lease)"
}

function Exit-CheckBuildConch {
    # Gives build:ccode back. Safe when nothing is held; never throws.
    if ($script:CheckBuildConch) {
        try { Release-Conch -Reason 'check build finished' } catch { }
        $script:CheckBuildConch = $false
        if ($script:CheckBuildHeldEnv) { $env:X64BASE_CONCH_HELD = $script:CheckBuildHeldEnv }
    }
}

function Move-CheckHeldServer {
    # The house SQL server holds its exe open while it runs, so a link of
    # x64base_sqld fails LNK1104 however long we wait. Same method and same file
    # name as start_sqld.ps1 rebuild: rename the running image (Windows allows
    # that) and link again. The server is not stopped or restarted; the next
    # .\start_sqld.ps1 refresh or .\build.ps1 puts the new exe live and removes
    # the renamed copy. Returns Exe and Copy, or nothing when this is not the case.
    param([string[]]$BuildOutput)
    $line = $BuildOutput | Where-Object { $_ -match "LNK1104.*'([^']*x64base_sqld\.exe)'" } | Select-Object -First 1
    if (-not $line) { return }
    $exe = [regex]::Match($line, "'([^']*x64base_sqld\.exe)'").Groups[1].Value
    if (-not [IO.Path]::IsPathRooted($exe) -or -not (Test-Path -LiteralPath $exe)) { return }
    try { [IO.File]::Open($exe, 'Open', 'ReadWrite', 'None').Close(); return } catch { }   # opened: nobody holds it now
    $copy = '{0}.prev-{1:yyyyMMdd-HHmmss}' -f $exe, (Get-Date)
    try { Move-Item -LiteralPath $exe -Destination $copy -ErrorAction Stop } catch { return }
    [pscustomobject]@{ Exe = $exe; Copy = $copy }
}

function Invoke-CheckBuild {
    # Waits for other builds, builds, retries twice on LNK1104 or a held
    # Workbench copy. Writes verdict rows; throws when the build fails.
    param(
        [Parameter(Mandatory)][string[]]$BuildArgs,
        [Parameter(Mandatory)][string]$RunLog,
        [Parameter(Mandatory)][System.Collections.IDictionary]$Verdicts
    )
    # This build leaves no idle worker nodes behind for the next check to see.
    $env:MSBUILDDISABLENODEREUSE = '1'
    # The build folder lease first (the queue), then the process wait for
    # builds that take no lease (IDE, cmake by hand).
    $Verdicts['Build folder'] = Enter-CheckBuildConch -Reason "$(Get-CheckCallerName) PID $PID builds in D:\code\ccode\build"
    try {
    $others = Get-CheckOtherBuilds
    if ($others.Count -gt 0) {
        "Builds already running before this one: $(Format-CheckBuilds $others)" | Out-File -Append -FilePath $RunLog
        Write-Host "Another build is running ($($others.Count) process(es)); waiting up to 10 minutes for it to finish..."
        Wait-CheckBuilds -Minutes 10
        $Verdicts['Other build before ours'] = "WAITED ($(Format-CheckBuilds $others))"
    }
    # A failed cmake must not throw here: its exit code drives the retries.
    # Local to this function, so the caller's own setting is left alone.
    $PSNativeCommandUseErrorActionPreference = $false
    $aside = $null
    $mark = if (Test-Path $RunLog) { (Get-Content $RunLog).Count } else { 0 }
    cmake @BuildArgs *>&1 | Out-File -Append -FilePath $RunLog
    $rc = $LASTEXITCODE
    for ($try = 1; $rc -ne 0 -and $try -le 2; $try++) {
        $tailLog = Get-Content $RunLog | Select-Object -Skip $mark
        if ($tailLog -match 'StageWorkbench: could not copy') {
            $Verdicts['Workbench staging'] = 'WARN (a running Workbench held dottalkpp\bin\arctictalk_workbench.exe; not staged, built again without it)'
        }
        elseif (-not $aside -and ($aside = Move-CheckHeldServer $tailLog)) {
            $Verdicts['Server link'] = "MOVED ASIDE (the running SQL server held its exe; it keeps running as $(Split-Path -Leaf $aside.Copy))"
        }
        elseif ($tailLog -match 'LNK1104') {
            $held = ($tailLog | Where-Object { $_ -match 'LNK1104' } | Select-Object -First 1).Trim()
            $now = Get-CheckOtherBuilds
            $Verdicts["Build retry $try"] = "WARN ($($held.Substring(0, [Math]::Min(160, $held.Length))); other builds then: $(if ($now.Count) { Format-CheckBuilds $now } else { 'none seen' }))"
            Wait-CheckBuilds -Minutes 10
            Start-Sleep -Seconds 5
        }
        else { break }
        $mark = (Get-Content $RunLog).Count
        cmake @BuildArgs *>&1 | Out-File -Append -FilePath $RunLog
        $rc = $LASTEXITCODE
    }
    if ($rc -ne 0) {
        if ($aside -and -not (Test-Path -LiteralPath $aside.Exe)) { Move-Item -LiteralPath $aside.Copy -Destination $aside.Exe }
        throw "cmake build failed (exit $rc); see the runs log"
    }
    $Verdicts['Build (Release)'] = 'PASS'
    }
    finally { Exit-CheckBuildConch }
}

function Get-CheckCallerName {
    $frame = Get-PSCallStack | Where-Object { $_.ScriptName -and $_.ScriptName -notlike '*CheckWait.ps1' } | Select-Object -First 1
    if ($frame) { Split-Path -Leaf $frame.ScriptName } else { 'a check script' }
}

function Enter-CheckDataConch {
    # The conch data:ccode, only when this daemon knows the key (a daemon built
    # before the key was added says "unknown key": then the lock file alone
    # guards, and no fallback warning is written). Returns $true when taken.
    param([string]$Reason)
    if (-not $script:CheckWaitHasConch) { return $false }
    try {
        $cred = Get-ConchCredential
        $r = Invoke-ConchLine -Line 'STATUS data:ccode' -Cred $cred -TimeoutMs 5000
    }
    catch { return $false }
    if ($r.Error -or $r.Lines.Count -eq 0 -or $r.Lines[0] -like 'ERR*') { return $false }
    return [bool](Enter-Conch -Repo 'D:\code\ccode' -Key 'data:ccode' -Ttl 900 -WaitSeconds 3600 -Reason $Reason)
}

function Enter-CheckData {
    # Take the data folder before the first engine run. Waits up to $Minutes
    # for another check to finish with it; writes the verdict row.
    param(
        [Parameter(Mandatory)][System.Collections.IDictionary]$Verdicts,
        [int]$Minutes = 60
    )
    $tmp = Join-Path $script:CheckWaitData 'tmp'
    $lockPath = Join-Path $tmp 'check_data.lock'
    $holderPath = Join-Path $tmp 'check_data.holder.txt'
    $me = "$(Get-CheckCallerName) PID $PID"
    $started = Get-Date

    $script:CheckDataConch = $false
    try { $script:CheckDataConch = Enter-CheckDataConch -Reason "$me runs engine specs in dottalkpp\data" }
    catch { Write-Warning "data folder: the conch data:ccode was not taken ($($_.Exception.Message)); the lock file still guards." }

    $deadline = $started.AddMinutes($Minutes)
    $told = $false
    while ($true) {
        try {
            $script:CheckDataLock = [System.IO.File]::Open($lockPath, [System.IO.FileMode]::OpenOrCreate,
                [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::None)
            break
        }
        catch [System.IO.IOException] {
            $holder = if (Test-Path -LiteralPath $holderPath) { (Get-Content -LiteralPath $holderPath -Raw).Trim() } else { 'another check' }
            if ((Get-Date) -ge $deadline) {
                throw "STOP: waited $Minutes min for the data folder, still held by $holder. Run this check again when it is done."
            }
            if (-not $told) {
                Write-Host "Data folder in use by $holder; waiting up to $Minutes min for it..."
                $told = $true
            }
            Start-Sleep -Seconds 15
        }
    }
    Set-Content -LiteralPath $holderPath -Value "$me since $(Get-Date -Format 'HH:mm:ss')" -Encoding utf8NoBOM
    $secs = [int]((Get-Date) - $started).TotalSeconds
    $waited = if ($secs -lt 120) { "$secs s" } else { "$([int]($secs / 60)) min" }
    $how = if ($script:CheckDataConch) { 'conch data:ccode + lock file' } else { 'lock file' }
    $Verdicts['Data folder'] = if ($told) { "WAITED $waited ($how)" } else { "FREE ($how)" }
}

function Exit-CheckData {
    $env:DOTTALK_RUN_PROFILE = $script:CheckRunProfileBefore
    # Call from the script's finally. Safe when nothing is held; never throws.
    if ($script:CheckDataLock) {
        try {
            $holderPath = Join-Path $script:CheckWaitData 'tmp\check_data.holder.txt'
            if (Test-Path -LiteralPath $holderPath) { Remove-Item -LiteralPath $holderPath -Force -ErrorAction SilentlyContinue }
            $script:CheckDataLock.Dispose()
        }
        catch { }
        $script:CheckDataLock = $null
    }
    if ($script:CheckDataConch) {
        try { Release-Conch -Reason 'check finished with the data folder' } catch { }
        $script:CheckDataConch = $false
    }
}
