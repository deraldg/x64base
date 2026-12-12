# @dottalk.file v1
# subsystem: build
# layer: launcher
# owns: one-click launch of the orthogonal DotTalk command window (FOXTUI) for the LabTalk Portal
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: ./foxtui.run.ps1
# invoked_by: labtalk/registries/portal.yaml (launcher.foxtui)
#
# Stages the newest built dottalkpp.exe through datarun.ps1 and runs the single
# command FOXTUI. Alt-X or File/Exit leaves the window and the CLI then exits.
# ArcticTalk stays on TVISION (tvision.run.ps1).
# If the build was made without Turbo Vision linked, FOXTUI prints link status only.
param(
    [switch]$NoStage
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
& (Join-Path $repoRoot "datarun.ps1") -NoStage:$NoStage -CommandLines 'FOXTUI'
exit $LASTEXITCODE
