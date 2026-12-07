# @dottalk.file v1
# subsystem: pycrud
# layer: launcher
# owns: starts pydottalk_api under uvicorn on 127.0.0.1:8000 from its own .venv
# project: project.pycrud
# lane:
# owner: member.derald
# status: experimental
# entry: .\pycrud\pydottalk_api\run.ps1
# invoked_by: manual
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $here
& .\.venv\Scripts\python -m uvicorn app.main:app --reload --host 127.0.0.1 --port 8000
