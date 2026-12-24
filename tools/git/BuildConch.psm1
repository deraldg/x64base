# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: checking and taking the build conch (build:ccode) for a build started with build.ps1
# project: project.x64base.runtime
# lane: AIF-195
# owner: member.derald
# status: candidate
# entry: Import-Module .\tools\git\BuildConch.psm1
# invoked_by: build.ps1
#
# Owner ruling 2026-12-24 PT, replacing the 2026-12-21 one that builds by hand take no
# lease: whoever asks for the build, build.ps1 looks first. Somebody else holds
# build:ccode -> stop before anything is built and say who and since when. Free -> take
# it, so check scripts and other sessions wait for this build. BBS server not reachable
# (or no token, or a server that does not know the key) -> warn and build anyway.
#
# Check scripts WAIT for the lease instead (Invoke-CheckBuild, tools/checks/pr/CheckWait.ps1).
#
# A module, not a dot-sourced file: Assert-GitReady.ps1 (the conch client) turns
# $PSNativeCommandUseErrorActionPreference on for its caller, and build.ps1 reads exit
# codes itself. Here that stays inside the module.

# The one folder the lease is about; a lane's or thread's own build folder takes none.
# The variable is for tests.
$script:LeasedDir = if ($env:X64BASE_BUILD_CONCH_DIR) { $env:X64BASE_BUILD_CONCH_DIR } else { 'D:\code\ccode\build' }
$script:Key = 'build:ccode'
$script:Taken = $false
$script:OuterHeld = $null
$script:HasClient = $PSVersionTable.PSVersion -ge [version]'7.3'
if ($script:HasClient) { . (Join-Path $PSScriptRoot 'Assert-GitReady.ps1') }

function Write-NotTaken([string]$Why) {
    Write-Warning "Build conch NOT taken: $Why. Building anyway, so another build could start in this folder at the same time."
}

function Get-FullDir([string]$Path) { ([System.IO.Path]::GetFullPath($Path) -replace '\\', '/').TrimEnd('/') }

# "<reason> (<member>, session <s>), since <local time>" for the holder on a STATUS line.
function Get-HolderText([string]$Status, [hashtable]$Cred) {
    $lease = Get-ConchField $Status 'lease'
    $why = if ($Status -match '\sreason=(.+)$') { $Matches[1] } else { 'no reason given' }
    $text = "$why ($(Get-ConchField $Status 'holder'), session $(Get-ConchField $Status 'session'))"
    $log = Invoke-ConchLine -Line "LOG $script:Key LAST 20 EVENT GRANT" -Cred $Cred -TimeoutMs 5000
    foreach ($row in $log.Lines) {
        if ((Get-ConchField $row 'lease') -ne $lease) { continue }
        $ts = Get-ConchField $row 'ts'
        if ($ts) { return "$text, since $([DateTimeOffset]::FromUnixTimeSeconds([long]$ts).LocalDateTime.ToString('h:mm tt on MMM d'))" }
    }
    return $text
}

# Throws when somebody else is building. Otherwise returns, with or without the lease.
function Enter-BuildConch {
    param([Parameter(Mandatory)][string]$BuildDir)
    $script:Taken = $false
    if ((Get-FullDir $BuildDir) -ne (Get-FullDir $script:LeasedDir)) { return }
    if (-not $script:HasClient) { Write-NotTaken 'this is Windows PowerShell; run build.ps1 in PowerShell 7'; return }

    # A parent script that already holds this key builds under its own lease.
    if ("$env:X64BASE_CONCH_HELD".StartsWith("$script:Key|") -or ($global:X64ConchState -and $global:X64ConchState.Key -eq $script:Key)) {
        Write-Host 'Build conch: already held by the script that called this one.'
        return
    }
    if ($global:X64ConchState) { Write-NotTaken "this session already holds $($global:X64ConchState.Key), and takes one conch at a time"; return }

    $cred = Get-ConchCredential
    $r = Invoke-ConchLine -Line "STATUS $script:Key" -Cred $cred -TimeoutMs 5000
    if ($r.Error) { Write-NotTaken $r.Error; return }
    if ($r.Lines.Count -lt 2 -or $r.Lines[0] -like 'ERR*') { Write-NotTaken "the BBS server answered: $($r.Lines -join ' ')"; return }
    if ($r.Lines[1] -like "$script:Key HELD*") {
        throw "STOP: another build is running, so nothing was built. Build conch held by: $(Get-HolderText $r.Lines[1] $cred). Run build.ps1 again when it is done (.\datarun.ps1 -CommandLines 'CONCH STATUS' shows it)."
    }

    # Enter-Conch puts its lease in X64BASE_CONCH_HELD for child scripts and clears it on
    # release; keep a parent's value (another key) intact around this one.
    $script:OuterHeld = $env:X64BASE_CONCH_HELD
    if ($script:OuterHeld) { Remove-Item Env:\X64BASE_CONCH_HELD }
    try {
        # No waiting: if somebody got in between the look and the take, stop.
        $who = if ($env:USERNAME) { $env:USERNAME } else { $env:USER }
        $script:Taken = [bool](Enter-Conch -Repo (Split-Path -Parent $BuildDir) -Key $script:Key -Ttl 900 -WaitSeconds 0 -Reason "build.ps1 started by $who")
    } catch {
        if ($script:OuterHeld) { $env:X64BASE_CONCH_HELD = $script:OuterHeld }
        throw "STOP: another build got the build conch first, so nothing was built. $($_.Exception.Message)"
    }
    if (-not $script:Taken -and $script:OuterHeld) { $env:X64BASE_CONCH_HELD = $script:OuterHeld }
}

# Gives the lease back. Safe when nothing is held; never throws.
function Exit-BuildConch {
    if (-not $script:Taken) { return }
    $script:Taken = $false
    try { Release-Conch -Reason 'build finished' } catch { }
    if ($script:OuterHeld) { $env:X64BASE_CONCH_HELD = $script:OuterHeld }
}

Export-ModuleMember -Function Enter-BuildConch, Exit-BuildConch
