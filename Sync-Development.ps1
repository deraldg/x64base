# @dottalk.file v1
# subsystem: coordination
# layer: launcher
# owns: root entry point for tools/git/Sync-Development.ps1, so the maintainer runs it from the clone root beside datarun.ps1
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: .\Sync-Development.ps1 -DryRun
# invoked_by: the maintainer, after merging a lane PR
# Sync-Development.ps1 -- bring the shared tree up to origin/development.
#
#   .\Sync-Development.ps1 -DryRun            show what would be cleared, change nothing
#   .\Sync-Development.ps1                    clear identical local copies, fast-forward
#   .\Sync-Development.ps1 -RemoveLane <b>    also remove that merged lane worktree/branch
#
# A thin wrapper (owner ask 2026-12-14): every parameter goes unchanged to
# tools/git/Sync-Development.ps1, which holds the logic and its documentation.
# If it stops on "different" paths, run .\Sync-SetAside.ps1 -DryRun.
[CmdletBinding()]
param(
  [string]$Repo = 'D:\code\ccode',
  [string]$Branch = 'development',
  [string[]]$RemoveLane = @(),
  [string]$WorktreeRoot = 'D:\code\ccode.worktrees',
  [switch]$NoConch,
  [switch]$RequireConch,
  [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'tools/git/Sync-Development.ps1') @PSBoundParameters
