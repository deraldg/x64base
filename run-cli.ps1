# @dottalk.file v1
# subsystem: cli
# layer: launcher
# owns: plain CLI runtime launcher (Invoke-DotTalkCliRuntime in launch-common.ps1)
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: .\run-cli.ps1 [-CommandLines '<line>','<line>']
# invoked_by: launcher
param(
    [string[]]$CommandLines,

    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "launch-common.ps1")

Invoke-DotTalkCliRuntime -EntryScriptPath $MyInvocation.MyCommand.Path -CommandLines $CommandLines -AppArgs $AppArgs
