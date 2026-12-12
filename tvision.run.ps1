# @dottalk.file v1
# subsystem: build
# layer: launcher
# owns: one-click launch of the DotTalk++ Turbo Vision shell (TVISION) for the LabTalk Portal
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: ./tvision.run.ps1
# invoked_by: labtalk/registries/portal.yaml (launcher.tvision)
#
# Stages the newest built dottalkpp.exe through datarun.ps1 and runs the single
# command TVISION, which launches ArcticTalk. Alt-X leaves the TUI and the CLI
# then exits. The orthogonal command window is ./foxtui.run.ps1 (FOXTUI).
# If the build was made without Turbo Vision linked, TVISION prints link status only.
param(
    [switch]$NoStage
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
& (Join-Path $repoRoot "datarun.ps1") -NoStage:$NoStage -CommandLines 'TVISION'
exit $LASTEXITCODE
