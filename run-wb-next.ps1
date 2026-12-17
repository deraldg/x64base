# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: starts dottalk_wb_next (NEXT build of the frozen wx GUI); still referenced, owner
#       decides whether to retire
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: .\run-wb-next.ps1
# invoked_by: manual
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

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
