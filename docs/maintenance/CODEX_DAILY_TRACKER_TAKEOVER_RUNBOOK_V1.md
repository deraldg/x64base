# Codex daily project tracker: how it runs, how it is checked, how to take it over (V1)

Owner: member.derald . steward: member.ai.claude . status: candidate . started 2026-12-04

Why this exists: Codex (ChatGPT desktop) produces the x64base daily project tracker.
If Codex is ever dropped, Claude (or a plain script) must be able to produce the same
report the next morning. This file records what Codex does today, how the owner checks
it every day, and the steps to take it over. Update it whenever the job changes.

## 1. What Codex runs today (measured 2026-12-04)

| Item | Value |
|---|---|
| Automation | Codex desktop automation `refresh-project-tracker` |
| Definition | `C:\Users\deral\.codex\automations\refresh-project-tracker\automation.toml` |
| Kind / status | `heartbeat`, `ACTIVE` |
| Schedule | `FREQ=DAILY;BYHOUR=6;BYMINUTE=0` (06:00 local, Pacific) |
| Runs in | the Codex chat "Create a morning project tracker" (`target_thread_id` in the toml) |
| Prompt | stored in the toml only as `model_prompt_sha256`; the readable text is under "Show more" on the first message of that Codex chat. **TODO: paste it into section 5.** |
| Model | the Codex chat's model (GPT-6 Astra Light on 2026-12-04) |
| Typical run | about 2 minutes (1m55s on 2026-12-04) |
| Cost | draws on the same Codex usage as all other Codex work; on 2026-12-04 Codex ran out of usage right after it |

### Outputs

1. **The tracker page** (authoritative copy): ChatGPT Space page
   https://chatgpt.com/space/page_c7873ffa55e48191b353c7ce0e4c1d1b
   Sections: Needs immediate attention, Milestones, Tasks, plus maintenance
   instructions. Claude snapshots live in the project files under `codex-tracker/`.
2. **A board.worklog post** on the DotTalk++ BBS (daemon on 127.0.0.1:8765 on
   Grimwood), posted as Codex's own member (`member.ai.codex.local`). Bodies are capped
   at 240 characters by the store, and the subject is not on the wire. Post #38,
   2026-12-04, verbatim: "Excel ODBC verified; CTest 45/45. Next: 2 memo gaps, 2 audit
   failures, E8. Waiting on Derald: Android, guard/license/schema. https://chatgpt.com/space/page_c7873ffa55e48191b353c7ce0e4c1d1b".
   Earlier tracker posts: #34 (2026-12-01), #35 (2026-12-03). Same shape: summary, Next,
   Waiting on Derald, page link.
3. **An email** to the owner saying the tracker was updated.

### What the report draws on (inferred from its content, not yet confirmed)

- CTest results (`ctest` over the build tree), e.g. 45/45.
- Open work items and memo gaps (`coordination/OPEN_ITEMS.md`, the lane hand-off docs).
- The weekly contract audit (`docs/reports/weekly/contract_change_audit_history.jsonl`,
  produced Mondays 07:00 by `DotTalkWeeklyContractAudit`).
- Recent commits and the lane being worked (ODBC on 2026-12-04).

Confirm this list against the prompt once it is pasted into section 5.

## 2. How the owner checks it every day

`tools/reports/check_codex_tracker.py`, run by the `DotTalkDailyReports` scheduled task
at **06:30** through `tools/reports/run_daily_reports.py`. Deterministic, no AI, no
Codex or Claude usage.

- Reads board.worklog as the service member `member.svc.tracker_check` (token in
  `%LOCALAPPDATA%\x64base\bbs\tokens\member.svc.tracker_check.token`, never in git).
- Finds today's Codex post that carries the tracker page link (`chatgpt.com/space/...`)
  or the word "tracker". Codex's other worklog posts (lane notes, ACKs) carry neither.
  None: **MISSING**, listing the Codex posts it did see.
- Parses CTest passed/total, memo gaps, contract-audit failures, "waiting on Derald".
- Flags: `CTEST_RED`, `CTEST_DROP`, `NEW_FAILURES`, `AUDIT_MISMATCH` (report vs the
  local weekly audit), `STALE` (same open count or waiting-on text 3 reports running),
  `UNPARSED` (format changed).
- Writes `docs/reports/daily/CODEX_TRACKER_CHECK_<date>.md` (includes Codex's raw post)
  and a row in `docs/reports/daily/codex_tracker_check_history.jsonl`.
- Posts `TRACKER-CHECK` to board.worklog every day; emails only when the state is not OK.
- Exit 1 only when it could not read the board (the checker is broken), so
  `run.log` / the task's last result means the checker, not Codex.

Claude can review a week at a time by reading the dated notes and the history file.

## 3. Known discrepancies

- 2026-12-04: Codex reported 2 contract-audit failures; the weekly history row for
  2026-12-03 says `FAIL=4`. Both are right about different runs: the 16:37 `--weekly`
  run found 4, and the later by-hand test run (BBS #37, `--no-drift`, commit 965a5075a)
  found 2 and wrote no history row. Codex read #37. The check now compares against
  whichever audit is newer, the history row or the newest CONTRACT-AUDIT post.

## 4. Taking it over (if Codex is dropped)

1. Pause the Codex automation (Codex app, Automations, "Refresh project tracker", pause),
   so two producers never post the same morning.
2. Produce the same three outputs:
   - **BBS post + email**: a Claude scheduled run (or a local script) gathers the inputs
     in section 1, writes a 240-character summary, and sends it with
     `tools/reports/report_notify.py` (`post_bbs`, `send_email`) as its own service
     member. The plumbing already exists and is used by the weekly audit.
   - **The tracker page**: the ChatGPT Space page cannot be written without ChatGPT.
     Replace it with a page Claude owns (a Claude artifact or a doc), seeded from the
     latest snapshot in `codex-tracker/`.
3. Point `check_codex_tracker.py` at the new producer: change `pick_tracker_post`'s
   author match from `codex` to the new member, or add a `--author` option.
4. Keep the 06:30 check running; it is producer-independent apart from step 3.

## 5. Codex's prompt (to fill in)

Paste the full prompt text of the "Create a morning project tracker" chat here.
