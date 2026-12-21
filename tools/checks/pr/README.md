# tools/checks/pr -- check scripts that run after the owner merges

A PR that needs a Windows check on Grimwood commits it here as
`Check-<name>-Windows.ps1`. After the merge, the scheduled task `x64base Merge Checks`
(`tools/checks/run_merged_checks.py`) runs it once and posts the verdict on board.worklog.
House rules for the script and the runner: `docs/maintenance/X64BASE_MCP_SERVER_V1.md`,
section "Route 2".

## Shared waits: `CheckWait.ps1` (2026-12-21)

Every new check script dot-sources `CheckWait.ps1` after its sync step and uses it instead of
its own copy of the build wait:

```powershell
. $(if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'CheckWait.ps1'))) { Join-Path $PSScriptRoot 'CheckWait.ps1' } else { 'D:\code\ccode\tools\checks\pr\CheckWait.ps1' })
Invoke-CheckBuild -BuildArgs $buildArgs -RunLog $runLog -Verdicts $verdicts
Enter-CheckData -Verdicts $verdicts     # before the first engine run
...
finally {
    if (Get-Command Exit-CheckData -ErrorAction SilentlyContinue) { Exit-CheckData }
```

- `Invoke-CheckBuild` waits for other builds, but no longer for idle MSBuild worker nodes
  (`/nodemode:` with no live parent; MSBuild keeps them about 15 minutes). Its own build sets
  `MSBUILDDISABLENODEREUSE=1`, so it leaves none behind.
- `Enter-CheckData` / `Exit-CheckData` hold the data folder (`dottalkpp\data`) while the
  check runs engine specs and suites: a lock file held open (Windows frees it if the script
  dies) and, when the BBS daemon knows the key, the conch `data:ccode` (shown by CONCH STATUS,
  first come, first served). Why: on 2026-12-21 the runner's Check-DATERANGE and a hand-run
  Check-FIELDCALL ran the curated suite in the same folder at the same minute, and both lost
  SQLSEL_PARALLEL to each other's fixture (38/39).
- The build folder lease (`build:ccode`) is DQ-0225; when it lands, `Invoke-CheckBuild` is
  where it goes.

Scripts already merged keep their inline wait on purpose: the runner re-runs every check
script a merge CHANGES, so moving them would re-run ten finished checks.
