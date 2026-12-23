# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: starts dottalk_wb_next (NEXT build of the frozen wx GUI); retired by the owner
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: retired
# entry: (retired; do not run)
# invoked_by: manual
# x64de: retired by the owner 2026-12-18 PT ("retire"; the NEXT build was for AIs taking turns
#        on two versions); kept for the record. The dottalk_wb_next target was retired too.
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)
throw 'retired 2026-12-18 PT: use .\wb.run.ps1 for the house GUI, ArcticTalk Workbench'

$ErrorActionPreference = "Stop"

. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "launch-common.ps1")

Invoke-DotTalkWbRuntime `
    -EntryScriptPath $MyInvocation.MyCommand.Path `
    -WbRelativeExeCandidates @(
        "build\src\gui\wx\Release\dottalk_wb_next.exe",
        "build\src\gui\wx\Debug\dottalk_wb_next.exe",
        "build-wx-fixed-local\src\gui\wx\Release\dottalk_wb_next.exe"
    ) `
    -AppArgs $AppArgs
