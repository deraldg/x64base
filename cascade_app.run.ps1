# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: root entry point for the Cascade ERP sample app (cascade_app), beside datarun.ps1
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: .\cascade_app.run.ps1 [-CheckMenu] [-Reset] [-NoIndexBuild] [-Exe <path>] [-Server host:port/db [-Member <member.key>]] [-Web | -AsPublic]
# invoked_by: labtalk/registries/portal.yaml (launcher.cascade_app)
#
# A thin wrapper: every parameter goes unchanged to
# dottalkpp\data\systems\cascade_erp\app\Start-CascadeApp.ps1, which starts the
# row named cascade with dottalkpp\data\apps\Start-HouseApp.ps1. The app runs over its own data copy in that folder's data\ (gitignored),
# never over Cascade's own files.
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
& (Join-Path $PSScriptRoot 'dottalkpp\data\systems\cascade_erp\app\Start-CascadeApp.ps1') @PSBoundParameters
if ($CheckMenu) { exit $LASTEXITCODE }
