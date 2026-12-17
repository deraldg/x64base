# @dottalk.file v1
# subsystem: website
# layer: launcher
# owns: serves D:\dev\x64base-site\out on :3000 with python http.server after killing
#       whatever holds :3000; superseded by start-ai.ps1
# project: project.x64base.website
# lane:
# owner: member.derald
# status: retired
# entry: (retired; do not run)
# invoked_by: manual
# x64de: retired by x64de step 1 (DQ-0064, 2026-12-17 PT); kept for the record.
d:

Get-NetTCPConnection -LocalPort 3000 -State Listen -ErrorAction SilentlyContinue |
  ForEach-Object { Stop-Process -Id $_.OwningProcess -Force }

python -m http.server 3000 --directory D:\dev\x64base-site\out

Serving HTTP on :: port 3000 (http://[::]:3000/) ...

http://localhost:3000/
