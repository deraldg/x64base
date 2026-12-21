# @dottalk.file v1
# subsystem: launcher
# layer: launcher
# owns: short alias for run-erp.ps1 (Cascade ERP)
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: pwsh -File labtalk/aops/erprun.ps1
# invoked_by: manual
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

$target = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "run-erp.ps1"
& $target @AppArgs
exit $LASTEXITCODE
