# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: launch of cascade_app (the generated Cascade ERP sample app) over its own data copy
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: .\cascade_app.run.ps1 [-CheckMenu] [-Reset] [-NoIndexBuild] [-Exe <path>] [-Server host:port/db [-Member <member.key>]] [-Web | -AsPublic]
# invoked_by: cascade_app.run.ps1 at the repo root (portal launcher.cascade_app)
#
# The Cascade app is the row named cascade in dottalkpp\data\apps\HOUSE_Apps
# (GUI app harness step 3), and every house app starts the same way, so the
# logic is in dottalkpp\data\apps\Start-HouseApp.ps1. Its header says what is
# copied and built, and what -Server does. The copy is .\data (gitignored);
# Cascade's own files in ..\dbf, ..\indexes and ..\schemas are never written.
[CmdletBinding()]
param(
    [switch]$CheckMenu,
    [switch]$Reset,
    [switch]$NoIndexBuild,
    [string]$Exe = '',
    [string]$Server = '',
    [string]$Member = 'member.ai.cascadeapp',
    [switch]$Web,
    [switch]$AsPublic
)
$ErrorActionPreference = 'Stop'
$with = @{} + $PSBoundParameters
$with.Remove('CheckMenu')
if ($CheckMenu) { $with['Check'] = $true }
& (Join-Path $PSScriptRoot '..\..\..\apps\Start-HouseApp.ps1') -App cascade @with
if ($CheckMenu) { exit $LASTEXITCODE }
