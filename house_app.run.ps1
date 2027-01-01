# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: root entry point for every house app that is a row in HOUSE_Apps, beside datarun.ps1
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: .\house_app.run.ps1 [<App_ID>] [-Check] [-Reset] [-NoIndexBuild] [-Exe <path>] [-Server host:port/db [-Member <member.key>]] [-Web | -AsPublic]
# invoked_by: labtalk/registries/portal.yaml (launcher.cascade2_app, launcher.student_app, launcher.foxpro_form, launcher.sap_app, launcher.boats_app, launcher.creamery_app, launcher.chinook_app)
#
#   .\house_app.run.ps1             lists the apps
#   .\house_app.run.ps1 cascade2    starts Cascade V2: every module, with stubs for the ones not built yet
#   .\house_app.run.ps1 students    starts the student app
#   .\house_app.run.ps1 foxpro      starts the FoxPro form over the same records
#   .\house_app.run.ps1 sap         starts the pseudo-SAP ERP app
#   .\house_app.run.ps1 boats       starts the boat company's app, with input forms that do the work
#   .\house_app.run.ps1 creamery    starts Long Tom Creamery's app, from the farm's milk to the store's payment
#   .\house_app.run.ps1 chinook     starts the Chinook music store: artists, albums, customers and invoices
#
# A thin wrapper: every parameter goes unchanged to
# dottalkpp\data\apps\Start-HouseApp.ps1, which holds the logic.
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$App = '',
    [switch]$Check,
    [switch]$Reset,
    [switch]$NoIndexBuild,
    [string]$Exe = '',
    [string]$Server = '',
    [string]$Member = 'member.ai.cascadeapp',
    [switch]$Web,
    [switch]$AsPublic
)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'dottalkpp\data\apps\Start-HouseApp.ps1') @PSBoundParameters
if ($Check) { exit $LASTEXITCODE }
