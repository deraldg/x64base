# @dottalk.file v1
# subsystem: duckdb
# layer: tool
# owns: the optional download of the DuckDB library for the DUCKDB command (Windows)
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: pwsh -NoProfile -File tools\duckdb\Get-DuckDB.ps1
#
# x64base runs without DuckDB. This fetches the pinned release from
# github.com/duckdb/duckdb, checks its SHA-256 against duckdb_release.csv, and
# puts two files in -OutDir: duckdb.dll and DUCKDB_LICENSE.txt (MIT).
# Nothing is written to -OutDir until the fingerprint matches.
[CmdletBinding()]
param(
    [string]$OutDir,                       # default: dottalkpp\bin of this tree
    [string]$Archive,                      # use a copy already downloaded (still checked)
    [ValidateSet('windows-amd64', 'windows-arm64')]
    [string]$Platform = 'windows-amd64'    # x64base itself is an x64 program
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not $OutDir) { $OutDir = Join-Path (Join-Path $root 'dottalkpp') 'bin' }
$OutDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)

$pin = Import-Csv -LiteralPath (Join-Path $PSScriptRoot 'duckdb_release.csv') |
    Where-Object PLATFORM -eq $Platform
if (@($pin).Count -ne 1) { throw "duckdb_release.csv needs exactly one row for $Platform" }
$notice = Join-Path (Join-Path (Join-Path $root 'third_party') 'duckdb') 'LICENSE'
if (-not (Test-Path -LiteralPath $notice)) { throw "Licence notice not found: $notice" }

$work = Join-Path ([IO.Path]::GetTempPath()) ('x64base-duckdb-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
try {
    if ($Archive) {
        $file = (Resolve-Path -LiteralPath $Archive).ProviderPath
    }
    else {
        $file = Join-Path $work $pin.ASSET
        $url = "https://github.com/duckdb/duckdb/releases/download/v$($pin.VERSION)/$($pin.ASSET)"
        Write-Host "Downloading DuckDB $($pin.VERSION) ($Platform, about 20 MB)"
        Write-Host "  $url"
        $ProgressPreference = 'SilentlyContinue'   # the progress bar slows Invoke-WebRequest badly
        [Net.ServicePointManager]::SecurityProtocol =
            [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
        Invoke-WebRequest -Uri $url -OutFile $file -UseBasicParsing
    }

    $have = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($have -ne $pin.ASSET_SHA256) {
        throw "Fingerprint mismatch, nothing installed.`n  expected $($pin.ASSET_SHA256)`n  got      $have"
    }
    Write-Host "Fingerprint OK: $have"

    $unpack = Join-Path $work 'unpack'
    New-Item -ItemType Directory -Path $unpack | Out-Null
    # Windows 10 1803 and later carry tar.exe. Named by full path there because
    # Git for Windows puts a GNU tar on PATH that reads "C:\..." as a host name.
    $tar = 'tar'
    if ($env:SystemRoot) {
        $sysTar = Join-Path (Join-Path $env:SystemRoot 'System32') 'tar.exe'
        if (Test-Path -LiteralPath $sysTar) { $tar = $sysTar }
    }
    & $tar -xzf $file -C $unpack $pin.LIBRARY
    if ($LASTEXITCODE -ne 0) { throw "tar could not unpack $($pin.LIBRARY) (exit $LASTEXITCODE)" }

    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
    $dest = Join-Path $OutDir $pin.LIBRARY
    try { Copy-Item -LiteralPath (Join-Path $unpack $pin.LIBRARY) -Destination $dest -Force }
    catch { throw "Could not write $dest. Close any running dottalkpp or Workbench and run this again. ($($_.Exception.Message))" }
    Copy-Item -LiteralPath $notice -Destination (Join-Path $OutDir 'DUCKDB_LICENSE.txt') -Force
    Write-Host "Installed DuckDB $($pin.VERSION): $dest"
    Write-Host "Check it in dottalkpp with:  DUCKDB VERSION"
    Write-Host "If that is an unknown command, dottalkpp is older than the command. Build it, then try again:"
    Write-Host "  cmake --build build --config Release --target dottalkpp"
}
finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
