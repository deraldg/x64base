# @dottalk.file v1
# subsystem: build
# layer: build
# owns: LabTalk build entry point: runs the root build.ps1 for the LabTalk targets and pydottalk
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: pwsh -File labtalk/aops/build-labtalk.ps1 [-Config Release]
# invoked_by: manual
param(
    [ValidateSet('Debug','Release')]
    [string]$Config = 'Release',

    [string]$PythonExe = $env:PYDOTTALK_PYTHON
)

$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent (Split-Path -Parent $scriptDir)
$buildScript = Join-Path $repoRoot "build.ps1"

if (-not $PythonExe) {
    # The venv base (python.org 3.12 since 2026-12-13) is resolved by build.ps1
    # when nothing here answers; these are explicit overrides only.
    $pythonCandidates = @(
        $env:PY12,
        (Join-Path $repoRoot "pycrud\.venv\Scripts\python.exe")
    ) | Where-Object { $_ -and (Test-Path -LiteralPath $_) }

    if ($pythonCandidates.Count -gt 0) {
        $PythonExe = $pythonCandidates[0]
    }
}

if ($PythonExe) {
    Write-Host "LabTalk Python: $PythonExe"
} else {
    Write-Warning "No explicit Python executable resolved for pydottalk. CMake will fall back to default Python discovery."
}

& $buildScript -Config $Config -WithPyDotTalk -BuildDir (Join-Path $repoRoot "build-labtalk") -PythonExe $PythonExe
exit $LASTEXITCODE
