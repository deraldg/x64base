# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: starts the Tk GUI preview (tools/gui_preview/dottalk_gui_preview.py) with
#       $env:PYTHON or bare python
# project: project.x64base.gui
# lane:
# owner: member.derald
# status: experimental
# entry: .\tk.run.ps1
# invoked_by: launcher
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$python = if ($env:PYTHON) { $env:PYTHON } else { "python" }
$preview = Join-Path $scriptDir "tools\gui_preview\dottalk_gui_preview.py"

if (-not (Test-Path -LiteralPath $preview)) {
    throw "Tk preview launcher not found: $preview"
}

Push-Location $scriptDir
try {
    & $python $preview @AppArgs
    $global:LASTEXITCODE = $LASTEXITCODE
}
finally {
    Pop-Location
}

exit $LASTEXITCODE
