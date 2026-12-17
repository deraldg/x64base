# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: edit-me clone runner with pinned C:\Users\deral\code\ccode paths
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: retired
# entry: (retired; do not run)
# invoked_by: manual
# x64de: retired by x64de step 1 (DQ-0064, 2026-12-17 PT); kept for the record.
# Edit these two lines, then run this file in PowerShell.
$SourceDir = "C:\Users\deral\code\ccode\data"
$OutDir    = "C:\Users\deral\code\ccode\data_out"

$Py = (Get-Command py -ErrorAction SilentlyContinue) ?? (Get-Command python -ErrorAction SilentlyContinue)
if (-not $Py) { Write-Error "Python not found. Install Python 3.9+."; exit 1 }

& $Py.Source clone_dbf_with_memo.py --source "$SourceDir" --out "$OutDir" --verbose
