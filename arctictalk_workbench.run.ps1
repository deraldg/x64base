# @dottalk.file v1
# subsystem: build
# layer: launcher
# owns: one-click launch of the UIDEF ArcticTalk Workbench for the LabTalk Portal
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: ./arctictalk_workbench.run.ps1 [workbench args]
# invoked_by: labtalk/registries/portal.yaml (launcher.arctictalk_workbench)
#
# Runs the newest built build\uidef-native\Release\arctictalk_workbench*.exe. The
# Workbench finds its installation DATA from the exe location, so no data root is
# passed. Build it with gui\uidef\build_workbench.py (see gui\uidef\WORKBENCH.md).
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$binDir = Join-Path $repoRoot "build\uidef-native\Release"

$exe = Get-ChildItem -LiteralPath $binDir -Filter "arctictalk_workbench*.exe" -File -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1
if (-not $exe) {
    throw "ArcticTalk Workbench is not built under $binDir. Build it with gui\uidef\build_workbench.py (see gui\uidef\WORKBENCH.md)."
}

Write-Host ("ArcticTalk Workbench: {0} (built {1})" -f $exe.Name, $exe.LastWriteTime)
$wbArgs = @($AppArgs | Where-Object { $_ })
if ($wbArgs.Count -gt 0) {
    Start-Process -FilePath $exe.FullName -WorkingDirectory $exe.DirectoryName -ArgumentList $wbArgs
} else {
    Start-Process -FilePath $exe.FullName -WorkingDirectory $exe.DirectoryName
}
