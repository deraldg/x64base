# @dottalk.file v1
# subsystem: tui
# layer: launcher
# owns: starts the ArcticTalk Turbo Vision TUI (DOTSCRIPT arctictalk) through datarun.ps1
# project: project.x64base.gui
# lane:
# owner: member.derald
# status: experimental
# entry: .\arctictalk.datarun.ps1
# invoked_by: launcher
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
if ($AppArgs -and $AppArgs.Count -gt 0) {
    & (Join-Path $scriptDir "datarun.ps1") -CommandLines @("DOTSCRIPT arctictalk") @AppArgs
} else {
    & (Join-Path $scriptDir "datarun.ps1") -CommandLines @("DOTSCRIPT arctictalk")
}
exit $LASTEXITCODE
