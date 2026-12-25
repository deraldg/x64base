---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261225-001
  recorded_at_utc: '2026-12-25T16:40:00Z'
  agent:
    provider: Anthropic
    product: Claude Code
    model: claude-opus-5-6
    access_mode: local_write
  session:
    id: not_exposed
    chat_reference: product-task:not_exposed
  project:
    id: project.x64base.runtime
    root: D:/code/ccode
  git:
    branch: claude/new-lanepr-committed-check
    baseline_commit: 6e1ece95
  authorization:
    requested_by: maintainer
    scope: Make New-LanePR stop before the push when the commit holds a file that was not named.
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_NEW_LANEPR_COMMITTED_CHECK_2026-12-25.md
    kind: session_closeout
---

# Session Closeout -- New-LanePR checks the finished commit (AIF-082)

Date: 2026-12-25 (Pacific).
Owning lifecycle: AIF-082 (branch-and-PR workflow).
Truth state: the landing script and its guide are changed.
Proof state: runtime-observed on Linux with PowerShell 7.5.4, STAGED. Nothing run on Windows.

## Why

A staged test on 2026-12-25 woke an old conch holder while the pre-commit hook ran. It staged a file in
the lane worktree after the last `Assert-StagedOnly` had looked, and New-LanePR committed and pushed it.
The owner asked the BBS for second opinions (board.worklog thread 934). Codex and Grok both supported a
check of the finished commit inside New-LanePR, and the owner then chose it.

## Changed (development, by pull request)

| Area | What |
| --- | --- |
| `tools/git/Assert-GitReady.ps1` | New function `Assert-CommittedOnly` |
| `tools/git/New-LanePR.ps1` | Calls it after the commit and again before the push |
| `tools/git/test_committed_only.py` | 8 offline tests; skipped without pwsh |
| `AI_LANE_BRANCH_PR_WORKFLOW_V1.md` | The new stop, and `-Files` with `-PushOnly` |

## Verified

Throwaway clone, origin and conch store, with a stand-in for `gh`. The conch server, commit hook, gate
table and script were the real ones. Each case ran once.

| Case | Result |
| --- | --- |
| Leftover staged in the shared tree | Lands; only the named file is committed |
| Leftover staged in the same lane worktree | Stops before the commit, as it did already |
| File staged while the hook runs | Stops after the commit, nothing pushed (it was pushed before this change) |
| The same, after following the printed advice | Lands; only the named file is committed |
| Stray commit while the gate table runs | Stops before the push |
| The same lane with `-PushOnly` and `-Files` | Stops before the push |
| The same lane with `-PushOnly` alone | Pushes, with a warning that lists every file |

## AI-facing docs updated (AIF-006 gate)

The workflow document, and a Session Log row.

## Published

Not promoted to staging and not published.

## Handoff left (AIF-082 gate, ratified 2026-07-31)

No handoff owed.

## Still open -- for the next session

- The check reads names, not contents. Another session's unfinished edits inside a named file still go
  in. The two reviewers disagreed on what to do about it, and nothing was decided.
- `-PushOnly` without a list has nothing to compare with, so it only warns.
- A moment remains between the last check and `git push`.
- Residue: none in the repository. The throwaway clones were in a cloud container.
