# @dottalk.file v1
# subsystem: build
# layer: tool
# owns: (re)builds the house venv .venv312 on python.org CPython 3.12
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: .\make_venv.ps1
# invoked_by: manual, build.ps1, build_pydottalk.ps1, launch-common.ps1, tools/passes/register_pass_runner.ps1
# make_venv.ps1 -- (re)build the house venv .venv312 on a STANDARD Python 3.12.
#
# House rule (owner, 2026-12-13): "when possible we should standardize". One
# Python minor version on both sides: python.org CPython 3.12 on Windows, the
# system python3 (3.12 on Ubuntu 24.04) in WSL. .venv312 is the house venv for
# every host tool, and pydottalk is built against the same base.
#
# WHY NOT THE VCPKG PYTHON ANY MORE. Until 2026-12-13 this script built the
# venv on vcpkg's python3 (installed\x64-windows\tools\python3). That build
# ships python312.dll but NOT python3.dll, the stable-ABI forwarder that every
# "abi3" wheel links against. Measured on Grimwood 2026-12-13: cryptography
# 51.0.1 (cp311-abi3-win_amd64, needed by the LTI tool, AIF-194) installed
# cleanly and then failed at import with "DLL load failed while importing
# _rust". A different vcpkg Python version would not help: the gap is in how
# vcpkg builds Python, not in the version. vcpkg keeps its own python3 for
# building its ports; nothing here touches that.
#
# Order: -PythonExe, then python.org 3.12 (py launcher, per-user install,
# all-users install), then the vcpkg python3 with a LOUD warning (the Surface
# card clone, where C: has no room for another install). The Microsoft Store
# Python is refused: its sandboxed paths break venvs.
#
# Run once per machine or card clone, again when the card's drive letter
# changes, and again after switching the base Python. Then rebuild pydottalk
# (build_pydottalk.ps1), which follows this venv's base by default.
param(
    [string]$PythonExe = '',
    [string]$Version = '3.12'
)
$ErrorActionPreference = "Stop"
$repo = $PSScriptRoot
$card = Split-Path -Parent $repo
$venv = Join-Path $repo ".venv312"

function Test-StandardPython([string]$exe) {
    if (-not $exe -or -not (Test-Path -LiteralPath $exe -PathType Leaf)) { return $false }
    if ($exe -like '*\WindowsApps\*') { return $false }
    $dir = Split-Path -Parent $exe
    return (Test-Path -LiteralPath (Join-Path $dir 'python3.dll'))
}

function Get-PythonVersion([string]$exe) {
    $v = & $exe -c "import sys; print('%d.%d' % sys.version_info[:2])" 2>$null
    if ($LASTEXITCODE -ne 0) { return '' }
    return "$v".Trim()
}

$tag = $Version -replace '\.', ''
$standard = @()
if ($PythonExe) { $standard += $PythonExe }
$launcher = Get-Command py -ErrorAction SilentlyContinue
if ($launcher) {
    $fromLauncher = & $launcher.Source "-$Version" -c "import sys; print(sys.executable)" 2>$null
    if ($LASTEXITCODE -eq 0 -and $fromLauncher) { $standard += "$fromLauncher".Trim() }
}
$standard += @(
    (Join-Path $env:LOCALAPPDATA "Programs\Python\Python$tag\python.exe"),
    (Join-Path $env:ProgramFiles "Python$tag\python.exe"),
    "C:\Python$tag\python.exe"
)

$py = $null
foreach ($c in $standard) {
    if (Test-StandardPython $c) {
        if ((Get-PythonVersion $c) -eq $Version) { $py = $c; break }
        Write-Host "skipped $c (not Python $Version)"
    }
}

if (-not $py) {
    $vcpkg = @(
        (Join-Path $card "vcpkg\installed\x64-windows\tools\python3\python.exe"),
        $(if ($env:VCPKG_ROOT) { Join-Path $env:VCPKG_ROOT "installed\x64-windows\tools\python3\python.exe" }),
        (Join-Path $env:USERPROFILE "vcpkg\installed\x64-windows\tools\python3\python.exe")
    ) | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } | Select-Object -First 1
    if (-not $vcpkg) {
        throw ("No standard Python $Version found and no vcpkg python3 fallback. Install it with: " +
               "winget install --id Python.Python.$Version --scope user --source winget")
    }
    $py = $vcpkg
    Write-Warning ("FALLBACK: building .venv312 on the vcpkg python ($py). It has no python3.dll, " +
                   "so abi3 wheels (cryptography, the LTI tool) will not import. Install python.org " +
                   "Python $Version (winget install --id Python.Python.$Version --scope user) and rerun.")
}

if (Test-Path -LiteralPath $venv) {
    Write-Host "Removing the old .venv312 (it is rebuilt from scratch on the chosen base)."
    Remove-Item -LiteralPath $venv -Recurse -Force
}
& $py -m venv $venv
if ($LASTEXITCODE -ne 0) { throw "venv creation failed" }
# The repo venv carries one dependency for every host tool: PyYAML. Lane tools
# with their own pinned requirements (for example src/labtalk/lti) install on
# top of it with: .venv312\Scripts\python.exe -m pip install -r <file>.
& (Join-Path $venv "Scripts\python.exe") -m pip install --quiet --upgrade pip pyyaml
if ($LASTEXITCODE -ne 0) { throw "pip install failed" }
Write-Host "OK. $venv is built against $py" -ForegroundColor Green
Write-Host "Next: rebuild pydottalk so it matches this base: .\build_pydottalk.ps1"
