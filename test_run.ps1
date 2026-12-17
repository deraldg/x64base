# @dottalk.file v1
# subsystem: test
# layer: harness
# owns: runs tests\delete_blank_recall.txt; resolves the root to the PARENT of the clone, so
#       it cannot work from here
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: retired
# entry: (retired; do not run)
# invoked_by: manual
# x64de: retired by x64de step 1 (DQ-0064, 2026-12-17 PT); kept for the record.
$root  = Split-Path -Parent $PSScriptRoot
$exe   = Join-Path $root 'build\Release\dottalkpp.exe'
$test1 = Join-Path $root 'tests\delete_blank_recall.txt'

$cmds = @"
USE students
TEST "$test1" VERBOSE
QUIT
"@

$cmds | & $exe
