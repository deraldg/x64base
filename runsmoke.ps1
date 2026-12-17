# @dottalk.file v1
# subsystem: test
# layer: harness
# owns: pipes five smoke_*.txt scripts into build\Release\dottalkpp.exe; the scripts live in
#       tests\ and the exe path is stale
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: review-needed
# entry: .\runsmoke.ps1
# invoked_by: manual
# x64de: review-needed by x64de step 1 (DQ-0064): owner decides keep, fix or retire.
# Runs the smoketests against your Release build.
# Usage (from repo root):  .\runsmoke.ps1
$exe = ".\build\Release\dottalkpp.exe"
$tests = @(
  "smoke_open_list.txt",
  "smoke_index.txt",
  "smoke_edit_pack.txt",
  "smoke_csv_min.txt",
  "smoke_foxhelp.txt"
)

foreach ($t in $tests) {
  Write-Host "`n=== RUNNING $t ===`n" -ForegroundColor Cyan
  Get-Content $t | & $exe
}
