# tools/checks/pr -- check scripts that run after the owner merges

A PR that needs a Windows check on Grimwood commits it here as
`Check-<name>-Windows.ps1`. After the merge, the scheduled task `x64base Merge Checks`
(`tools/checks/run_merged_checks.py`) runs it once and posts the verdict on board.worklog.
House rules for the script and the runner: `docs/maintenance/X64BASE_MCP_SERVER_V1.md`,
section "Route 2".
