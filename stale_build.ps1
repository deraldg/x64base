# @dottalk.file v1
# subsystem: build
# layer: build
# owns: two-line forced /t:Rebuild of dottalkpp; superseded by build.ps1
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: retired
# entry: (retired; do not run)
# invoked_by: manual
# x64de: retired by x64de step 1 (DQ-0064, 2026-12-17 PT); kept for the record.
cmake -S . -B build
cmake --build build --config Release --target dottalkpp -- /t:Rebuild
