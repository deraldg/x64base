# @dottalk.file v1
# subsystem: host
# layer: helper
# owns: starting and checking the two house Ollama servers (WSL and Windows) with cloud chosen at startup
# project: project.x64base.local_ai
# lane: AIF-187
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools\ollama\start_house_ollama.ps1
# invoked_by: maintainer; AFB-Ollama-Startup (planned)
<#
.SYNOPSIS
  Start, stop or check the house Ollama servers. Cloud features are chosen at
  startup and default to OFF.

.DESCRIPTION
  Owner ruling 2026-12-10 (AIF-187, amended O-a/O-b/O-c): x64base is a
  cross-development platform, so the house keeps BOTH Ollama servers, each
  with cloud optional at startup.

    wsl      127.0.0.1:11434  CHAT's default. Behind NET EGRESS (the block is on
                              the WSL VM), so with egress closed a cloud model
                              cannot work there even with -Cloud on.
    windows  127.0.0.1:11435  Not covered by NET EGRESS.

  -Cloud off (default) starts the server with OLLAMA_NO_CLOUD=1. -Cloud on
  starts it without. Nothing is written to ~/.ollama/server.json, because a
  setting there would outlive the start. After a start, the script reads the
  server's log for Ollama's own line "Ollama cloud disabled: <true|false>" and
  THROWS if it does not match what was asked. A server too old to print the
  line is reported as UNKNOWN and also throws for -Cloud off. For WSL it reads
  only the current service run's journal. Status falls back to
  /etc/ollama/house.env when that run's line cannot be found, and says so.

  WSL commands run as root through `wsl -u root`, so no sudo password is
  asked. The WSL cloud choice lives in /etc/ollama/house.env, read by the
  systemd drop-in /etc/systemd/system/ollama.service.d/house.conf, which
  -Install writes once.

  KEEP-ALIVE (2026-12-12). WSL stops a distro instance about 8-15 s after its
  last wsl.exe client exits, systemd services included (.wslconfig
  instanceIdleTimeout). Measured on Grimwood: the server started, then reset
  the first embedding call and refused after it. -Action Start -Target wsl
  therefore starts one hidden `wsl.exe -u root -- sleep infinity` and records
  its pid in %LOCALAPPDATA%\x64base\ollama\wsl-keepalive.pid; -Action Stop
  ends it. -NoKeepAlive skips it. Status shows it.

.EXAMPLE
  pwsh -NoProfile -File tools\ollama\start_house_ollama.ps1 -Action Status
  pwsh -NoProfile -File tools\ollama\start_house_ollama.ps1 -Action Start -Target both
  pwsh -NoProfile -File tools\ollama\start_house_ollama.ps1 -Action Start -Target windows -Cloud on
  pwsh -NoProfile -File tools\ollama\start_house_ollama.ps1 -Action Install
#>
[CmdletBinding()]
param(
  [ValidateSet('Status', 'Start', 'Stop', 'Install')][string]$Action = 'Status',
  [ValidateSet('wsl', 'windows', 'both')][string]$Target = 'both',
  [ValidateSet('off', 'on')][string]$Cloud = 'off',
  [int]$WaitSeconds = 30,
  [switch]$NoKeepAlive
)
$ErrorActionPreference = 'Stop'

$WslPort = 11434
$WinPort = 11435
$WinExe  = Join-Path $env:LOCALAPPDATA 'Programs\Ollama\ollama.exe'
$WinLogDir = Join-Path $env:LOCALAPPDATA 'x64base\ollama'
$WinLog  = Join-Path $WinLogDir 'windows-serve.log'
$WinPidFile = Join-Path $WinLogDir 'windows-serve.pid'
$WslKeepPidFile = Join-Path $WinLogDir 'wsl-keepalive.pid'

function Get-WslKeepAlive {
  if (-not (Test-Path $WslKeepPidFile)) { return $null }
  $id = [int](Get-Content $WslKeepPidFile -TotalCount 1)
  $p = Get-Process -Id $id -ErrorAction SilentlyContinue
  if ($p -and $p.ProcessName -eq 'wsl') { $p } else { $null }
}

function Start-WslKeepAlive {
  $k = Get-WslKeepAlive
  if ($k) { Write-Host "wsl: keep-alive already running (pid $($k.Id))"; return }
  New-Item -ItemType Directory -Force -Path $WinLogDir | Out-Null
  $p = Start-Process -FilePath 'wsl.exe' -ArgumentList '-u', 'root', '--', 'sleep', 'infinity' -WindowStyle Hidden -PassThru
  Set-Content -Path $WslKeepPidFile -Value $p.Id
  Write-Host "wsl: keep-alive pid $($p.Id) holds the WSL instance open (WSL stops an idle instance, services included)"
}

function Stop-WslKeepAlive {
  $k = Get-WslKeepAlive
  if ($k) { Stop-Process -Id $k.Id -ErrorAction SilentlyContinue; Write-Host "wsl: keep-alive pid $($k.Id) ended" }
  Remove-Item $WslKeepPidFile -ErrorAction SilentlyContinue
}

function Get-OllamaVersion([int]$Port) {
  try { (Invoke-RestMethod -Uri "http://127.0.0.1:$Port/api/version" -TimeoutSec 3).version } catch { $null }
}

function Get-PortOwner([int]$Port) {
  $c = Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue | Select-Object -First 1
  if (-not $c) { return $null }
  $p = Get-Process -Id $c.OwningProcess -ErrorAction SilentlyContinue
  [pscustomobject]@{ Pid = $c.OwningProcess; Name = $p.ProcessName; Path = $p.Path }
}

function Get-CloudFlagFromText([string[]]$Lines) {
  $hit = $Lines | Select-String -Pattern 'Ollama cloud disabled:\s*(true|false)' | Select-Object -Last 1
  if ($hit) { $hit.Matches[0].Groups[1].Value } else { 'UNKNOWN' }
}

function Invoke-WslRootScript([string]$Script) {
  # Piped on stdin, CRs stripped, so wsl.exe never re-quotes the embedded quotes (see Install-House).
  ($Script -replace "`r", '') | & wsl -u root -- bash -c "tr -d '\r' | bash -s"
}

function Get-WslCloudFlag([switch]$LogOnly) {
  # Read the CURRENT service run's journal, not the last N lines: a busy server
  # scrolls Ollama's one "cloud disabled" line out of any fixed window, and an
  # older run's line would describe a server that is no longer running
  # (2026-12-21: Status showed UNKNOWN on a cloud-off server).
  $flag = Get-CloudFlagFromText (Invoke-WslRootScript @'
id=$(systemctl show -p InvocationID --value ollama 2>/dev/null)
if [ -n "$id" ]; then journalctl --no-pager "_SYSTEMD_INVOCATION_ID=$id" 2>/dev/null | grep -m1 'Ollama cloud disabled'; fi
'@)
  if ($flag -ne 'UNKNOWN' -or $LogOnly) { return $flag }
  # Status only: fall back to the startup choice the drop-in hands the service,
  # labelled as such, because it is what the server was told, not what it said.
  $envState = Invoke-WslRootScript @'
if [ ! -f /etc/ollama/house.env ]; then echo missing
elif grep -qE '^OLLAMA_NO_CLOUD=(1|true)' /etc/ollama/house.env; then echo off
else echo on; fi
'@
  switch ("$envState".Trim()) {
    'off' { 'true (from house.env; log line not found)' }
    'on'  { 'false (from house.env; log line not found)' }
    default { 'UNKNOWN' }
  }
}

function Get-WinCloudFlag {
  if (-not (Test-Path $WinLog)) { return 'UNKNOWN' }
  Get-CloudFlagFromText (Get-Content $WinLog -Tail 400)
}

function Assert-CloudMatches([string]$Name, [string]$Flag) {
  $want = if ($Cloud -eq 'off') { 'true' } else { 'false' }
  Write-Host ("{0}: log says 'Ollama cloud disabled: {1}' (asked for cloud {2})" -f $Name, $Flag, $Cloud)
  if ($Flag -ne $want) {
    throw "STOP: $Name did not start with cloud $Cloud (log: '$Flag'). Stop it and check its version and environment."
  }
}

function Wait-Port([int]$Port) {
  for ($i = 0; $i -lt $WaitSeconds; $i++) {
    if (Get-OllamaVersion $Port) { return }
    Start-Sleep -Seconds 1
  }
  throw "STOP: nothing answered on 127.0.0.1:$Port after $WaitSeconds s."
}

function Show-Status {
  # Probe the ports first. The WSL journal is read only when the WSL server answers,
  # so a status check never boots a stopped WSL VM. Windows cannot see the port WSL
  # forwards, so an answering WSL server with no Windows listener is shown as forwarded.
  # Some machines show the forward as a Windows listener named wslrelay; that is still
  # the WSL server, so its journal is read (measured 2026-12-12 on Grimwood).
  foreach ($row in @(@{ N = 'wsl'; P = $WslPort }, @{ N = 'windows'; P = $WinPort })) {
    $v = Get-OllamaVersion $row.P
    $o = Get-PortOwner $row.P
    if ($row.N -eq 'wsl') {
      $relay = $o -and $o.Name -eq 'wslrelay'
      $flag = if ($v -and (-not $o -or $relay)) { Get-WslCloudFlag } elseif ($v) { 'n/a (not the WSL server)' } else { 'n/a (down; VM not started)' }
      $who = if ($o) { "$($o.Name) pid $($o.Pid)" } elseif ($v) { 'wsl (forwarded)' } else { 'nobody' }
    } else {
      $flag = if ($v) { Get-WinCloudFlag } else { 'n/a (down)' }
      $who = if ($o) { "$($o.Name) pid $($o.Pid)" } else { 'nobody' }
    }
    Write-Host ("{0,-8} 127.0.0.1:{1}  version={2}  listener={3}  cloud_disabled={4}" -f $row.N, $row.P, ($v ?? 'DOWN'), $who, $flag)
  }
  $k = Get-WslKeepAlive
  Write-Host ("wsl keep-alive: {0}" -f $(if ($k) { "running, pid $($k.Id)" } else { 'none (WSL may stop the server about 8-15 s after the last wsl.exe exits)' }))
  $vw = Get-OllamaVersion $WslPort; $vn = Get-OllamaVersion $WinPort
  if ($vw -and $vn -and $vw -ne $vn) { Write-Warning "Version mismatch: wsl $vw, windows $vn. The house keeps both on the same version." }
  $o = Get-PortOwner $WslPort
  if ($o -and $o.Path -and $o.Path -like '*\Programs\Ollama\*') {
    Write-Warning "The WINDOWS Ollama holds $WslPort, the WSL port (the two-install decoy). Quit the Ollama tray app and run -Action Start -Target wsl."
  }
  $tray = Get-Process 'ollama app' -ErrorAction SilentlyContinue
  if ($tray) { Write-Warning "The Ollama tray app is running (pid $($tray.Id)). It starts its own server with cloud ON unless OLLAMA_NO_CLOUD is set; prefer this script." }
}

function Install-House {
  # WSL: drop-in that reads the cloud choice from /etc/ollama/house.env.
  $dropIn = @'
rm -rf "/etc/ollama"$'\r' 2>/dev/null; rm -f "/etc/ollama/house.env"$'\r' "/etc/systemd/system/ollama.service.d/house.conf"$'\r' 2>/dev/null
mkdir -p /etc/systemd/system/ollama.service.d /etc/ollama
cat > /etc/systemd/system/ollama.service.d/house.conf <<'EOF'
# x64base AIF-187: cloud on/off is chosen at startup by tools/ollama/start_house_ollama.ps1
[Service]
Environment="OLLAMA_HOST=127.0.0.1:11434"
EnvironmentFile=-/etc/ollama/house.env
EOF
[ -f /etc/ollama/house.env ] || echo 'OLLAMA_NO_CLOUD=1' > /etc/ollama/house.env
systemctl daemon-reload
echo "drop-in written"; cat /etc/systemd/system/ollama.service.d/house.conf; echo "house.env:"; cat /etc/ollama/house.env
echo "carriage returns in house.conf: $(grep -c $'\r' /etc/systemd/system/ollama.service.d/house.conf)"
'@
  # Piped on stdin so wsl.exe never re-quotes the embedded quotes. PowerShell sends CRLF to a
  # native pipe, so carriage returns are stripped on BOTH sides (bug found 2026-12-10: the first
  # -Install wrote paths ending in a CR).
  ($dropIn -replace "`r", '') | & wsl -u root -- bash -c "tr -d '\r' | bash -s"
  # Windows: the tray app's Startup shortcut is moved aside (not deleted) so it cannot take 11434 at logon.
  $startup = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs\Startup\Ollama.lnk'
  if (Test-Path $startup) {
    $aside = Join-Path $WinLogDir 'Ollama.lnk.disabled-by-AIF-187'
    New-Item -ItemType Directory -Force -Path $WinLogDir | Out-Null
    Move-Item -LiteralPath $startup -Destination $aside -Force
    Write-Host "Moved the Ollama Startup shortcut to $aside (move it back to undo)."
  } else { Write-Host 'No Ollama Startup shortcut found; nothing to move.' }
}

function Start-Wsl {
  $o = Get-PortOwner $WslPort
  if ($o -and $o.Path -and $o.Path -like '*\Programs\Ollama\*') {
    throw "STOP: the Windows Ollama (pid $($o.Pid)) holds $WslPort. Quit the Ollama tray app first."
  }
  $line = if ($Cloud -eq 'off') { 'OLLAMA_NO_CLOUD=1' } else { '# cloud on (OLLAMA_NO_CLOUD unset)' }
  if (-not $NoKeepAlive) { Start-WslKeepAlive }
  & wsl -u root -- bash -lc "mkdir -p /etc/ollama && printf '%s\n' '$line' > /etc/ollama/house.env && systemctl restart ollama"
  Wait-Port $WslPort
  Start-Sleep -Seconds 2
  Assert-CloudMatches 'wsl' (Get-WslCloudFlag -LogOnly)
}

function Start-Windows {
  if (-not (Test-Path $WinExe)) { throw "STOP: Windows Ollama not found at $WinExe" }
  if (Get-OllamaVersion $WinPort) { throw "STOP: something already answers on $WinPort. Run -Action Stop -Target windows first." }
  New-Item -ItemType Directory -Force -Path $WinLogDir | Out-Null
  $saveHost = $env:OLLAMA_HOST; $saveCloud = $env:OLLAMA_NO_CLOUD
  try {
    # the child inherits these; Start-Process gives it its own log handles, so it outlives this script
    $env:OLLAMA_HOST = "127.0.0.1:$WinPort"
    if ($Cloud -eq 'off') { $env:OLLAMA_NO_CLOUD = '1' } else { Remove-Item Env:OLLAMA_NO_CLOUD -ErrorAction SilentlyContinue }
    $proc = Start-Process -FilePath $WinExe -ArgumentList 'serve' -WindowStyle Hidden -PassThru `
      -RedirectStandardError $WinLog -RedirectStandardOutput "$WinLog.out"
  } finally {
    $env:OLLAMA_HOST = $saveHost; $env:OLLAMA_NO_CLOUD = $saveCloud
  }
  Set-Content -Path $WinPidFile -Value $proc.Id
  Wait-Port $WinPort
  Start-Sleep -Seconds 2
  Assert-CloudMatches 'windows' (Get-WinCloudFlag)
  Write-Host "Windows Ollama pid $($proc.Id) on 127.0.0.1:$WinPort; log $WinLog"
}

function Stop-Wsl { & wsl -u root -- bash -lc 'systemctl stop ollama'; Write-Host 'wsl: stopped'; Stop-WslKeepAlive }
function Stop-Windows {
  if (Test-Path $WinPidFile) {
    $id = [int](Get-Content $WinPidFile)
    Stop-Process -Id $id -ErrorAction SilentlyContinue
    Remove-Item $WinPidFile -ErrorAction SilentlyContinue
    Write-Host "windows: stopped pid $id"
  } else { Write-Host 'windows: no pid file; nothing started by this script.' }
}

switch ($Action) {
  'Status'  { Show-Status }
  'Install' { Install-House; Show-Status }
  'Stop'    { if ($Target -in 'wsl', 'both') { Stop-Wsl }; if ($Target -in 'windows', 'both') { Stop-Windows } }
  'Start'   {
    if ($Target -in 'wsl', 'both') { Start-Wsl }
    if ($Target -in 'windows', 'both') { Start-Windows }
    Show-Status
  }
}
