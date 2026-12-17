# @dottalk.file v1
# subsystem: build
# layer: build
# owns: generic clean CMake/MSBuild rebuild from an early Copilot session; superseded by
#       build.ps1
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: retired
# entry: (retired; do not run)
# invoked_by: manual
# x64de: retired by x64de step 1 (DQ-0064, 2026-12-17 PT); kept for the record.
<#
.SYNOPSIS
  Cleans and builds a C++ project using CMake and MSBuild.
  Assumes CMakeLists.txt is in the root directory.
#>

[CmdletBinding()]
param(
  [string]$BuildDir = "build",
  [string]$Config   = "Release",
  [string]$Target   = ""  # Optional: specify target name
)

$ErrorActionPreference = "Stop"

# Resolve paths
$repoRoot = (Get-Location).Path
$absBuild = Join-Path $repoRoot $BuildDir

# Clean build directory
if (Test-Path $absBuild) {
  Write-Host "🧹 Cleaning build directory..." -ForegroundColor Yellow
  Remove-Item -Recurse -Force -Path $absBuild
}
New-Item -ItemType Directory -Path $absBuild | Out-Null

# Run CMake configuration
Write-Host "🔧 Configuring project with CMake..." -ForegroundColor Cyan
cmake -S $repoRoot -B $absBuild -DCMAKE_BUILD_TYPE=$Config

# Build with MSBuild
Write-Host "🚀 Building project..." -ForegroundColor Green
if ($Target) {
  cmake --build $absBuild --config $Config --target $Target
} else {
  cmake --build $absBuild --config $Config
}

Write-Host "✅ Build complete." -ForegroundColor Green