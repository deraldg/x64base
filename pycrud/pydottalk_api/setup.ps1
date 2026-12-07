# @dottalk.file v1
# subsystem: pycrud
# layer: launcher
# owns: creates pycrud/pydottalk_api/.venv and pip-installs requirements.txt into it
# project: project.pycrud
# lane:
# owner: member.derald
# status: experimental
# entry: .\pycrud\pydottalk_api\setup.ps1 [-Recreate]
# invoked_by: manual
param([switch]$Recreate)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $here
if (Test-Path .venv -and $Recreate) { Remove-Item -Recurse -Force .venv }
if (-not (Test-Path .venv)) { py -3 -m venv .venv }
& .\.venv\Scripts\python -m pip install --upgrade pip
& .\.venv\Scripts\pip install -r requirements.txt
