# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: rebuilds files from a flatten_sources.ps1 dump (// --- File: <path> --- markers);
#       WRITES the files it finds
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: experimental
# entry: .\unflatten_sources.ps1 -FlatFile flattened_sources.txt
# invoked_by: manual
<#
.SYNOPSIS
  Reconstructs original source files from a flattened source dump.
  Assumes each file is prefixed with: // --- File: <full path> ---
#>

[CmdletBinding()]
param(
  [string]$FlatFile = "flattened_sources.txt"
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path $FlatFile)) {
  Write-Error "Flat file '$FlatFile' not found."
  return
}

# Read all lines
$lines = Get-Content -Path $FlatFile

# Initialize state
$currentPath = $null
$currentBuffer = @()

foreach ($line in $lines) {
  if ($line -match '^// --- File: (.+) ---$') {
    # If we were collecting a previous file, write it out
    if ($currentPath -and $currentBuffer.Count -gt 0) {
      $dir = Split-Path -Path $currentPath -Parent
      if (-not (Test-Path $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
      }
      Set-Content -Path $currentPath -Value $currentBuffer
    }

    # Start collecting a new file
    $currentPath = $Matches[1]
    $currentBuffer = @()
  }
  elseif ($currentPath) {
    $currentBuffer += $line
  }
}

# Write the final file
if ($currentPath -and $currentBuffer.Count -gt 0) {
  $dir = Split-Path -Path $currentPath -Parent
  if (-not (Test-Path $dir)) {
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
  }
  Set-Content -Path $currentPath -Value $currentBuffer
}

Write-Host "✅ Reconstructed original files from: $FlatFile"