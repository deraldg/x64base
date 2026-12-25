---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261224-007
  recorded_at_utc: '2026-12-25T02:05:00Z'
  agent:
    provider: Anthropic
    product: Claude Code
    model: claude-opus-5-6
    access_mode: local_write
  session:
    id: not_exposed
    chat_reference: product-task:not_exposed
  project:
    id: project.labtalk.campus
    root: D:/code/ccode/labtalk
  git:
    branch: claude/t3-extreme
    baseline_commit: 60ea4fb2
  authorization:
    requested_by: maintainer
    scope: Look for an extreme case that confirms T3's first proof or gives a new one.
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_T3_LEASE_EXTREMES_2026-12-24.md
    kind: session_closeout
---

# Session Closeout -- the conch lease at its limits (no lane)

Date: 2026-12-24 (Pacific).
Owning lifecycle: LabTalk campus.
Truth state: documents and one proof record. T3's grade is unchanged.
Proof state: runtime-observed on Linux, STAGED. Nothing run on Windows.

No lane number was claimed: this is document upkeep.

## Changed (development, by pull request)

| Area | What |
| --- | --- |
| Proof | `proof.queue.lease_extremes_staged` and its run file, with the scripts inside |
| T3 ledger | The staged extremes, the limit they confirm, and a side effect found on the way |

## Verified

- Three cases with the shipped conch server, at a 60 s and at the default 900 s lease, with the same
  results. A fourth with the expiry rule removed.
- The conch's log on Grimwood holds no natural case: its only expiry had nobody waiting.
- Gate results are in the pull request body.

## AI-facing docs updated (AIF-006 gate)

Session Log row.

## Published

Not promoted to staging and not published.

## Handoff left (AIF-082 gate, ratified 2026-07-31)

No handoff owed.

## Still open -- for the next session

- `New-LanePR.ps1` checks the conch just before `git commit`, and the pre-commit hook then runs before
  the commit is written. A pause there is the gap shown in case C. The optional commit trailer in
  ruling C-m would let an audit find such a commit.
- Residue: none in the repository. The builds and stores were in a cloud container.
