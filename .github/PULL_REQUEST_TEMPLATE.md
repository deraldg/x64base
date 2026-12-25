<!--
Lane pull request into development (docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md).
tools/git/New-LanePR.ps1 fills this in for you; by hand, keep the headings.
Branch name: <agent>/<lane>, for example claude/aif-187-ollama-rulings.
-->

**Safe to merge:** yes, once the checks are green
- Project: x64base
- Adds a regression spec: no
- Depends-on: nothing
<!-- Keep this note first, and true: python tools/git/merge_note.py --project <name>
     prints it. Not ready: "not yet: <why>". Waiting for other PRs: "yes, after #N,
     once the checks are green" and "- Depends-on: #N". A new spec: name it.
     Code by an AI other than Claude: "not yet: waiting for Claude's review"; the
     reviewer then adds a "- Peer review:" line (workflow doc, "Peer review").
     A new or changed dev-queue row: ask for it here in a dev-queue block (workflow
     doc, "Batches"). Update the note whenever the answer changes. -->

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
