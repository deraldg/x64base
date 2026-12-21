# @dottalk.file v1
# subsystem: launcher
# layer: launcher
# owns: short alias for run-bible.ps1 (BibleTalk)
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: pwsh -File labtalk/aops/biblerun.ps1
# invoked_by: manual
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

$target = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "run-bible.ps1"
& $target @AppArgs
exit $LASTEXITCODE
