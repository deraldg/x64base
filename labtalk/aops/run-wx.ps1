# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: run the wxWidgets GUI build (dottalk_wx.exe) through launch-common.ps1
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: pwsh -File labtalk/aops/run-wx.ps1
# invoked_by: manual
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "launch-common.ps1")

Invoke-DotTalkWxRuntime `
    -EntryScriptPath $MyInvocation.MyCommand.Path `
    -WxRelativeExe "build-wx-fixed-local\src\gui\wx\Release\dottalk_wx.exe" `
    -AppArgs $AppArgs
