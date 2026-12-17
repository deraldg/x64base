# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: alias for run-wb-next.ps1
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: .\wb.next.run.ps1
# invoked_by: manual
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

$target = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "run-wb-next.ps1"
& $target @AppArgs
exit $LASTEXITCODE
