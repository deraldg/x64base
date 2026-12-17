# @dottalk.file v1
# subsystem: build
# layer: build
# owns: old clean rebuild with a pinned C:\Users\deral\code\ccode path that deletes build\;
#       superseded by build.ps1
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: retired
# entry: (retired; do not run)
# invoked_by: manual
# x64de: retired by x64de step 1 (DQ-0064, 2026-12-17 PT); kept for the record.
# From repo root
cd C:\Users\deral\code\ccode

# 1) Clean the build
if (Test-Path build) { Remove-Item -Recurse -Force build }

# 2) Configure with indexing enabled
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -D DOTTALK_WITH_INDEX=ON

# 3) Rebuild the executable
cmake --build build --config Release --target dottalkpp -- /t:Rebuild
