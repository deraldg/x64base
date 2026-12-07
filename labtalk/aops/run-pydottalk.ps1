# @dottalk.file v1
# subsystem: bindings
# layer: launcher
# owns: the labtalk/aops copy of the pydottalk smoke launcher (Invoke-PydotTalkStarterSmokes in
#       labtalk/aops/launch-common.ps1 -> the untracked bindings/run_pydottalk_smokes.ps1)
# project: project.pydottalk
# lane: AIF-119
# owner: member.derald
# status: candidate
# entry: .\labtalk\aops\run-pydottalk.ps1
# invoked_by: manual
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "launch-common.ps1")

Invoke-PydotTalkStarterSmokes -EntryScriptPath $MyInvocation.MyCommand.Path -AppArgs $AppArgs
