# @dottalk.file v1
# subsystem: coordination
# layer: launcher
# owns: root entry point for tools/git/Sync-SetAside.ps1, so the maintainer runs it from the clone root beside datarun.ps1
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: .\Sync-SetAside.ps1 -DryRun
# invoked_by: the maintainer, when Sync-Development stops on "different" paths
# Sync-SetAside.ps1 -- sync past other lanes' uncommitted edits.
#
#   .\Sync-SetAside.ps1 -DryRun     test-merge the blocked files, change nothing
#   .\Sync-SetAside.ps1             back up, stash only those files, sync, re-apply on top
#
# A thin wrapper (owner ask 2026-12-14): every parameter goes unchanged to
# tools/git/Sync-SetAside.ps1, which holds the logic and its documentation.
[CmdletBinding()]
param(
  [switch]$DryRun,
  [string[]]$Paths = @(),
  [string[]]$RemoveLane = @(),
  [string]$Repo = 'D:\code\ccode',
  [switch]$NoConch,
  [switch]$RequireConch
)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'tools/git/Sync-SetAside.ps1') @PSBoundParameters
