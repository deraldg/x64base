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
# Runs the house GUI (owner ruling 2026-12-15). FIRST choice is the copy the
# normal build stages beside the CLI, dottalkpp\bin\arctictalk_workbench.exe
# (build.ps1 -WithWorkbench / pro-md build it with dottalkpp and stamp it with the commit). It
# finds its installation DATA from the exe location, so no data root is passed.
# Fallback: the newest preview from gui\uidef\build_workbench.py under
# build\uidef-native\Release, said out loud. Inside the CLI, WORKBENCH does the
# same launch and also refuses a copy whose stamp does not match the CLI.
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$staged = Join-Path $repoRoot "dottalkpp\bin\arctictalk_workbench.exe"
$exe = $null
if (Test-Path -LiteralPath $staged) {
    $exe = Get-Item -LiteralPath $staged
    $stamp = Join-Path $repoRoot "dottalkpp\bin\arctictalk_workbench.stamp"
    if (-not (Test-Path -LiteralPath $stamp)) {
        Write-Warning "No arctictalk_workbench.stamp beside the staged Workbench; rebuild with .\build.ps1 -WithWorkbench."
    }
} else {
    $binDir = Join-Path $repoRoot "build\uidef-native\Release"
    $exe = Get-ChildItem -LiteralPath $binDir -Filter "arctictalk_workbench*.exe" -File -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending |
        Select-Object -First 1
    if (-not $exe) {
        throw "The house GUI is not built. Run .\build.ps1 -WithWorkbench (it builds and stages arctictalk_workbench into dottalkpp\bin)."
    }
    Write-Warning ("No staged Workbench in dottalkpp\bin; using the preview build " + $exe.FullName)
}

Write-Host ("ArcticTalk Workbench: {0} (built {1})" -f $exe.Name, $exe.LastWriteTime)
$wbArgs = @($AppArgs | Where-Object { $_ })
if ($wbArgs.Count -gt 0) {
    Start-Process -FilePath $exe.FullName -WorkingDirectory $exe.DirectoryName -ArgumentList $wbArgs
} else {
    Start-Process -FilePath $exe.FullName -WorkingDirectory $exe.DirectoryName
}
