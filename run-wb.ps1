# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: starts dottalk_wb, the frozen alpha wx GUI (the house GUI is
#       arctictalk_workbench.run.ps1)
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: .\run-wb.ps1
# invoked_by: launcher
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "launch-common.ps1")

Invoke-DotTalkWbRuntime `
    -EntryScriptPath $MyInvocation.MyCommand.Path `
    -WbRelativeExeCandidates @(
        "build\src\gui\wx\Release\dottalk_wb.exe",
        "build\src\gui\wx\Debug\dottalk_wb.exe",
        "build-wx-fixed-local\src\gui\wx\Release\dottalk_wb.exe"
    ) `
    -AppArgs $AppArgs
