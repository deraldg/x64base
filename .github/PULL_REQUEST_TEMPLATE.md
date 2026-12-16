<!--
Lane pull request into development (docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md).
tools/git/New-LanePR.ps1 fills this in for you; by hand, keep the headings.
Branch name: <agent>/<lane>, for example claude/aif-187-ollama-rulings.
-->

Lane `<agent>/<lane>`, AIF-NNN. **Do not merge without owner review.**

## What and why

## Gate results
<!-- python tools/git/pr_gate_table.py --base origin/development, plus any
     --row for the MSVC build, REGRESSION CURATED SUITE or a WSL build.
     A row appears only when the lane actually ran it. -->

| Gate | Result | Key output | Exit |
| --- | --- | --- | --- |

## Files

## Notes for the reviewer
<!-- Anything uncommitted that the change depends on, facts not re-verified,
     follow-ups, engine-core changes that had the owner's scope check. -->

Merge with a merge commit (the only method enabled). After merging, run
.\Sync-Development.ps1 (clone root) on Grimwood.
