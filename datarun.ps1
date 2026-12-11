# @dottalk.file v1
# subsystem: build
# layer: launcher
# owns: running the CLI over dottalkpp/data after staging the newest built dottalkpp.exe
# project: project.x64base.runtime
# lane: AIF-118
# owner: member.derald
# status: candidate
# entry: ./datarun.ps1 [-NoStage] [-CommandLines '<line>','<line>']
# invoked_by: manual
param(
    [string[]]$CommandLines,

    # Run the copy already in dottalkpp\bin without looking for a newer build (saves the build-tree
    # scan; use it for repeated scripted runs right after a build has been staged once).
    [switch]$NoStage,

    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "launch-common.ps1")

Invoke-DotTalkCliRuntime -EntryScriptPath $MyInvocation.MyCommand.Path -CommandLines $CommandLines -AppArgs $AppArgs -NoStage:$NoStage
