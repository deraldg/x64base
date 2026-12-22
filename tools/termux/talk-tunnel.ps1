# talk-tunnel.ps1 -- keep an SSH reverse tunnel open from a PC to a phone running Termux,
# so DotTalk++ TALK on the phone can use the PC's Ollama model server.
#
#   phone 127.0.0.1:<RemotePort>  --(ssh -R, opened BY the PC)-->  PC 127.0.0.1:<OllamaPort>
#
# The PC dials out to the phone's sshd. Nothing on the PC listens on the network, and
# both ends of the model traffic stay on loopback, so TALK's local-only rule (AIF-187
# ruling O-a: TALK only ever connects to 127.0.0.1) holds on each machine.
#
# Usage (one run; it loops and reconnects until stopped):
#   pwsh -NoProfile -File tools/termux/talk-tunnel.ps1 -PhoneHosts 192.168.1.50,100.64.0.12
#
# Run it at sign-in with a scheduled task: docs/manuals/user/talk-on-android.md,
# "Keep the tunnel open". Manual: same file. Owner ruling 2026-12-22.

param(
    # Phone addresses, tried in order: home Wi-Fi first, then a Tailscale address, for example.
    [Parameter(Mandatory = $true)] [string[]] $PhoneHosts,
    # Private key whose public half is in the phone's ~/.ssh/authorized_keys.
    [string] $KeyFile    = (Join-Path $env:USERPROFILE '.ssh\id_ed25519_termux'),
    [int]    $PhonePort  = 8022,     # Termux sshd default
    [int]    $RemotePort = 11435,    # port TALK uses on the phone (DOTTALK_TALK_PORT)
    [int]    $OllamaPort = 11434,    # the PC's Ollama, on the PC's loopback
    [string] $Ssh        = '',       # ssh.exe to use; found on PATH or in Git for Windows if empty
    [string] $LogFile    = (Join-Path $env:LOCALAPPDATA 'x64base\talk-tunnel\tunnel.log')
)

$ErrorActionPreference = 'Continue'

if (-not $Ssh) {
    $cmd = Get-Command ssh -ErrorAction SilentlyContinue
    $Ssh = if ($cmd) { $cmd.Source } else { 'C:\Program Files\Git\usr\bin\ssh.exe' }
}
if (-not (Test-Path $Ssh))     { throw "ssh not found: $Ssh (install OpenSSH or Git for Windows, or pass -Ssh)" }
if (-not (Test-Path $KeyFile)) { throw "key not found: $KeyFile (pass -KeyFile)" }

New-Item -ItemType Directory -Force (Split-Path $LogFile) | Out-Null
function Write-Log([string]$m) {
    if ((Test-Path $LogFile) -and ((Get-Item $LogFile).Length -gt 1MB)) { Move-Item $LogFile "$LogFile.old" -Force }
    Add-Content -Path $LogFile -Value ("{0:s} {1}" -f (Get-Date), $m)
}

Write-Log "start pid=$PID hosts=$($PhoneHosts -join ',') phone:$RemotePort -> pc:$OllamaPort"
while ($true) {
    foreach ($h in $PhoneHosts) {
        $t0 = Get-Date
        Write-Log "connect $h"
        & $Ssh -i $KeyFile -p $PhonePort -N `
            -o BatchMode=yes -o ConnectTimeout=10 `
            -o ServerAliveInterval=30 -o ServerAliveCountMax=3 `
            -o ExitOnForwardFailure=yes -o StrictHostKeyChecking=accept-new `
            -R "${RemotePort}:127.0.0.1:${OllamaPort}" $h 2>&1 | ForEach-Object { Write-Log "  ssh: $_" }
        $secs = [int]((Get-Date) - $t0).TotalSeconds
        Write-Log "closed $h exit=$LASTEXITCODE after ${secs}s"
        if ($secs -gt 60) { break }   # it was up; start again from the first address
    }
    Start-Sleep -Seconds 30
}
