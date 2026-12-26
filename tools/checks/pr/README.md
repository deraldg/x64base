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
- When the link of `x64base_sqld.exe` is refused because the house SQL server runs that file,
  `Invoke-CheckBuild` renames the running exe to `x64base_sqld.exe.prev-<time>` and links again,
  as `start_sqld.ps1 rebuild` does (2026-12-26). The server keeps running; the verdict row is
  `Server link`. The next `.\start_sqld.ps1 refresh` puts the new exe live.
- `Enter-CheckData` / `Exit-CheckData` hold the data folder (`dottalkpp\data`) while the
  check runs engine specs and suites: a lock file held open (Windows frees it if the script
  dies) and, when the BBS daemon knows the key, the conch `data:ccode` (shown by CONCH STATUS,
  first come, first served). Why: on 2026-12-21 the runner's Check-DATERANGE and a hand-run
  Check-FIELDCALL ran the curated suite in the same folder at the same minute, and both lost
  SQLSEL_PARALLEL to each other's fixture (38/39).
- `Invoke-CheckBuild` also takes the conch `build:ccode` (the build folder `D:\code\ccode\build`)
  around cmake, when the daemon knows the key (DQ-0226, owner rulings 2026-12-21): checks
  queue for the folder first come, first served, and CONCH STATUS shows who is building.
  15-min lease renewed every 5 min; a check waits up to 60 min, then stops naming the holder.
  `build.ps1` takes the same lease, or stops if it is held (2026-12-24). Builds by hand (IDE, bare cmake) take no lease, so the process wait still runs after the grant.
  The verdict row `Build folder` says FREE, WAITED or "process wait only" (and why).
  One conch per script: build first, release, then `Enter-CheckData`.

Scripts already merged keep their inline wait on purpose: the runner re-runs every check
script a merge CHANGES, so moving them would re-run ten finished checks.
