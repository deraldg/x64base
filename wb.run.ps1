# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: short name for the house GUI, ArcticTalk Workbench
#       (arctictalk_workbench.run.ps1)
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: .\wb.run.ps1
# invoked_by: manual
#
# Until 2026-12-23 this opened dottalk_wb, the wx GUI frozen 2026-12-15. The owner
# asked for the short name to open the house GUI; the frozen one is .\run-wb.ps1.
# The public repository (PROMOTE.manifest) carries this script but not the house
# GUI, so there, and only there, it falls back to run-wb.ps1 and says so.
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$target = Join-Path $repoRoot "arctictalk_workbench.run.ps1"
if (-not (Test-Path -LiteralPath $target)) {
    Write-Warning "ArcticTalk Workbench is not in this copy of the tree; opening the older frozen Workbench (run-wb.ps1)."
    $target = Join-Path $repoRoot "run-wb.ps1"
}
& $target @AppArgs
