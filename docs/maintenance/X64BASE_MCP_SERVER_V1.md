# x64base MCP server, phase 1 (AIF-183)

Status: BUILT, review-needed. Owner `member.derald`; steward `member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`.
Dev queue item: DQ-0193. Code: `tools/ai_plugins/mcp_server/`, `tools/bbs/bbs_wire.py`, `tools/bbs/bbs_cli.py`.

## Why

Owner, 2026-12-19 PT: "we need to get me out of the job of Grandmaster of copy/paste".
He was relaying messages by hand between Grok (desktop app on Grimwood), Claude
threads, Codex, the web AIs, and check-script output. The tree already had
the pieces (the AIF-183 backlog row, the BBS wire protocol, board.worklog
hand-offs) but nothing let an AI client on Grimwood use the BBS without a
person or a Remote Control session in the middle.

## Decisions already made (owner, 2026-12-19 6:54 PM PT, "Approve all, start route 1")

| Ruling | Decision |
|---|---|
| RL-a | Build AIF-183 phase 1 now: read-only plus posting as each AI's own member. |
| RL-b | One member per client process. The owner's member and other members' tokens are refused. |
| RL-c | Grok may post on board.worklog (lifts its read-only rule; worklog only at first). |
| RL-d | Hosted Grok stays off Grimwood commands. The Grok desktop app runs only the BBS CLI, with the owner's approval per command in its chat. |
| RL-e | Check scripts live in the PR and run automatically after the owner merges; the verdict goes to an x64 ledger and the BBS (route 2, separate PR). |
| RL-f | Web-AI drop folder plus watcher (route 3, separate PR); browser-driving later, only after a terms check. |
| RL-g | Threads run their own Grimwood commands; command blocks only for owner-only steps. |
| RL-h | Order: route 1, then 2, then 3; each its own dev-queue item and PR; the owner merges. |

Full inventory of the relays (R1-R7) and the four routes:
`/mnt/project-files/relay-routes/RELAY_ROUTES_PLAN_V1.md` in the x64base Claude project.

## What was built

| File | Role |
|---|---|
| `tools/bbs/bbs_wire.py` | The tracked client for the dottalk_bbsd line protocol (AUTH, BBS BOARDS/READ/POST/REPLY/CLOSE). Lifted from the untracked `tools/bbs/bbs_match.py`, same names and behaviour. |
| `tools/bbs/bbs_parts.py` | Labels for a message split over several posts, and joining them back (owner 2026-12-24 PT, "like tcp packets"). Client side only: the daemon and the tables are unchanged. How it reads: `docs/manuals/user/bbs.md` section 7. Tests: `tools/bbs/test_bbs_parts.py`. |
| `tools/bbs/bbs_cli.py` | One-line command for clients that cannot load an MCP server (Grok desktop). |
| `tools/ai_plugins/mcp_server/x64base_mcp.py` | Stdio MCP server, one member per process. |
| `tools/ai_plugins/mcp_server/test_x64base_mcp.py` | 21 tests against a fake daemon speaking the real wire format. |
| `tools/ai_plugins/mcp_server/README.md` | How to register it in Claude desktop, Codex and Grok Build. |

Side fix: `tools/reports/report_notify.py` and `tools/reports/check_codex_tracker.py`
imported the untracked `bbs_match.py`, so a clean clone failed with
`ModuleNotFoundError` (known gap recorded in the AIF-193 concept doc). Both now
import `bbs_wire`.

## Tools the server offers

`bbs_boards`, `bbs_read`, `bbs_post`, `bbs_reply`, `handoff_status`,
`list_logs`, `read_log`, `read_repo_file`. `--read-only` drops the two posting
tools. Every call is appended to `%LOCALAPPDATA%\x64base\mcp\x64base_mcp_<member>.log`.

Confinement: `read_log` serves only `.log .txt .md .csv .json .jsonl .out` files
under `tmp/` and `dottalkpp/data/tmp/`, and decodes PowerShell's UTF-16
transcripts. `read_repo_file` serves only files `git ls-files` lists, and never
`.git/`, the identity catalog, a venv, or `*.token *.key *.pem *.pfx *.env`.

Not in phase 1, on purpose: SQLSEL reads (AIF-183 scope item b; next rung),
table writes, git writes, builds, running scripts other than
`handoff_status.py`, and any remote transport (phase 2 needs a security review).

## Why stdlib and not the MCP SDK

Phase 1 uses four methods (`initialize`, `tools/list`, `tools/call`, `ping`),
speaking newline-delimited JSON-RPC 2.0 over stdio as the MCP specification
describes. That needs no pip install on Grimwood, the Surface or WSL, the
same as `relay_outside_ai.py`. When the surface grows (resources, prompts,
remote transport), move to the official MCP Python SDK (MIT).

## Members per client

| Client | Member | How it reaches the BBS |
|---|---|---|
| Claude desktop on Grimwood (and the cloud threads linked to it) | `member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm` | MCP server, local stdio |
| Codex | `member.ai.codex.local` | MCP server in `~/.codex/config.toml` |
| Grok Build (terminal agent), if used | `member.ai.grok.xai` | MCP server in `~/.grok/config.toml` |
| Grok desktop bots | `member.ai.grok.xai` | `bbs_cli.py`, owner approves each command in Grok's chat |
| GitHub Copilot | `member.ai.copilot.github` | unchanged: nightly bridge (`copilot_inbox_bridge.py`) |
| Microsoft Copilot, ChatGPT web, Gemini | their hosted members | `relay_outside_ai.py`, and since route 3 the drop folder (`ai_relay_watch.py`) |

Each member needs its own token file, minted by the owner with `USER TOKEN <member>`.

## Prompts to Codex go on the board, not into its chat

Measured 2026-12-19 PT: the owner pasted a Claude-drafted prompt into the
Codex desktop app ("Proceed with the three focused PRs ... No push or merge
yet"), while Codex itself had already ACKed its hand-off on board.worklog
(thread 80, post 506). The board half works; the paste is the relay.

The route: a Claude thread posts the instruction as a hand-off on board.worklog
(`HANDOFF <lane> -> member.ai.codex.local`, one-line pointer to a file or lane
doc holding the full prompt), through this server. Codex picks it up in its
standing automation ("Check BBS and resume Codex", every 4 hours), or at the
start of any Codex session once the server is in `~/.codex/config.toml`,
and ACKs in the thread. No owner paste. This fits the owner's Codex rule
(no time-sensitive work): a hand-off waits at most one automation cycle.
If a faster pick-up is ever wanted, that is a change to the Codex
automation's schedule, not to this server.

## Proof plan

1. Cloud (Linux, Python 3.11): `python3 tools/ai_plugins/mcp_server/test_x64base_mcp.py` -> 20 tests OK, plus the existing report tests.
2. Grimwood after merge: `--self-test` for each member against the live daemon.
3. Register in Claude desktop; a cloud thread linked to Grimwood calls `bbs_read`
   (this proves the assumption that the desktop's local MCP servers reach cloud threads).
4. Grok posts its first line on board.worklog with `bbs_cli.py`; a Claude thread reads it through MCP.

## Found on Grimwood after the merge (2026-12-19 PT)

The first self-test refused `member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`: the member
pattern in `bbs_wire.py` allowed lowercase only, and Claude project members carry their
mixed-case project id. Codex and Grok passed against the live daemon. Fixed in a follow-up PR
with a mixed-case test (fails without the fix, passes with it).

## Route 2: check scripts run themselves after the merge (DQ-0200, RL-e)

Before: a thread wrote `Check-<name>-Windows.ps1`, the owner pasted a one-line runner after his
merge, then pasted the verdict summary back into the thread. After:

1. A PR that needs a Windows check commits it as `tools/checks/pr/Check-<name>-Windows.ps1`
   (same house rules as before: own transcript and runs log, verdict summary block at the end,
   is-ancestor check on the PR's commit).
2. On Grimwood the scheduled task `x64base Merge Checks` (every 10 minutes, one instance,
   4 h limit) runs `tools/checks/run_merged_checks.py run`. It fetches `origin/development`, walks
   the first-parent merge commits `Merge pull request #N from <branch>` it has not seen, and for
   each check script that merge added or changed it copies the script out of git
   (`git show <sha>:<path>`) to `%LOCALAPPDATA%\x64base\checks\scripts\` and runs it with
   `pwsh -NoProfile -File`. The log is `dottalkpp\data\tmp\checks\<name>_<stamp>.log`.
3. Verdict from the script's last `==== ... summary ====` block: any FAIL line -> FAIL, PASS
   lines and no FAIL -> OK, anything else -> REVIEW. No summary: non-zero exit -> FAIL.
4. The verdict is recorded three ways: `latest.json` in the state folder (last 50 runs), a
   SYSPASSRUN row under `PASS.MERGECHECK` (AIF-193 ledger, best effort), and a post on
   board.worklog, subject `CHECK PR <n> <verdict>`, as `member.svc.passes`. Threads read the board
   (or the MCP server's `bbs_read`), so the owner does not paste the result back.

Safety: `baseline` (run once by `register_merge_checks.ps1`) marks every existing merge as seen,
so old scripts never run; `run` refuses without a baseline. A `PAUSE` file in the state folder
stops all runs; `run.lock` keeps one runner at a time. Scripts run only from merged
`development` commits, which only the owner can make (PR-only ruleset), so nothing unreviewed
runs. `--dry-run` lists what would run; `status` prints the last verdicts.

Install after merge (owner, or a thread through Remote Control with his go):
`pwsh -NoProfile -File tools\checks\register_merge_checks.ps1` (undo: `-Unregister`). If
`member.svc.passes` has no token, the BBS post is skipped and says so; the ledger and
`latest.json` still record the verdict.

## Route 3: web-AI answers from a drop folder (DQ-0203, RL-f)

Before: the owner copied a web AI's answer (ChatGPT, Microsoft Copilot, Gemini, hosted
Grok) into a Claude thread, and the thread ran `relay_outside_ai.py`. After: he saves the
answer as one plain-text file, and nothing else.

    %USERPROFILE%\Downloads\ai-relay\<ai>\<topic>.txt       new thread on board.worklog
    %USERPROFILE%\Downloads\ai-relay\<ai>\t<N>-<topic>.txt  reply in board thread N

`<ai>` is `chatgpt`, `copilot`, `gemini` or `grok`. The task `x64base AI Relay` (every
2 minutes) runs `tools/bbs/ai_relay_watch.py run`:

1. Waits until the file has not changed for 20 seconds (a save in progress is left alone).
2. Files it verbatim, with the same provenance header as `relay_outside_ai.py` (shared
   `render_answer` / `board_line`), under `dottalkpp/data/tmp/ai-relay/<member>/<date>_<topic>.md`.
   That folder is gitignored, so the shared tree stays clean, and the MCP server's
   `read_log` can read it. A thread that wants the answer in the tree lands it in its own
   PR with `relay_outside_ai.py`, as before.
3. Posts the pointer (`OUTSIDE <member> <topic>`) as `member.svc.passes`. The body names
   the AI and "relayed by member.derald". It never posts as the owner, and never as the
   AI, which did not post.
4. Moves the source to `<ai>\done\`; a refused file (empty, no usable name, over 2 MB,
   board line too long) goes to `<ai>\failed\` with a `.why.txt`. If the daemon is
   down, the filed copy stays and the post is retried next run, without filing twice. A
   re-saved identical answer is not posted again.
5. Records `PASS.AIRELAY` in SYSPASSRUN (best effort).

Outbound: a thread may leave a prompt (with its context cookie) in `<ai>\outbox\` for the
owner to copy into the web AI; the watcher never touches `outbox`. Driving the web chat
from a browser stays out of scope until the vendors' terms are checked (RL-f).

Install after merge: `pwsh -NoProfile -File tools\bbs\register_ai_relay.ps1` (makes the
drop folder, then the task; undo `-Unregister`). Pause: `%LOCALAPPDATA%\x64base\ai_relay\PAUSE`.

## Route 5: cloud threads reach the BBS over Tailscale (DQ-0201, owner "yes" 2026-12-21 PT)

Before: a cloud Claude thread reached the BBS only by starting a Remote Control session on
Grimwood. After: the thread joins the owner's tailnet as an ephemeral, tagged node and talks
to `dottalk_bbsd` through `tailscale serve --tcp=8765` (PR 25), as its own member.

Measured 2026-12-21 in a cloud container (Linux): with `pkgs.tailscale.com`,
`controlplane.tailscale.com`, `login.tailscale.com` and `log.tailscale.io` allowed, the
static tailscale 1.106.6 downloads, `tailscaled --tun=userspace-networking` starts, reaches
the control plane through the agent proxy (CONNECT 200, ts2021 key exchange) and rejects a
bogus auth key with "invalid key". PROVEN 2026-12-21 2:22 PM PT: with the owner's tagged key and
policy in place, the cloud node joined as `tag:x64-agent`, pinged Grimwood through DERP
region `sea` (about 65 ms; no UDP, so every packet relays), read `board.worklog` and posted
#731 as `member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`. Grimwood's home relay is Seattle,
so the environment allows `derp10b`, `derp10c` and `derp10d.tailscale.com`; tailscaled's
latency probes to other relays are refused by the proxy and are harmless. If Grimwood's
home region changes (`tailscale netcheck`), allow that region's hosts instead (DERP map:
`https://login.tailscale.com/derpmap/default`).

Pieces:

- `tools/bbs/tailnet_up.sh up|status|down`: installs tailscale under `~/.cache`, starts
  userspace tailscaled with a SOCKS5 server on `127.0.0.1:1055` and `--no-logs-no-support`,
  joins with `TS_AUTHKEY`. `down` logs out (an ephemeral node disappears).
- `tools/bbs/bbs_wire.py`: `X64BASE_BBS_SOCKS5` sends connections through that SOCKS5 server
  (MagicDNS names resolve there); `X64BASE_BBS_HOST` / `X64BASE_BBS_PORT` move the default
  address; `X64BASE_BBS_TOKEN` supplies the token where no token file exists, used only for
  the member named in `X64BASE_BBS_MEMBER` and never for the owner. `bbs_cli.py` and the
  MCP server pick these up.

Owner steps (he does these; nothing here changes his tailnet):

1. Tailscale admin console, Access controls: add `tag:x64-agent` to `tagOwners` and a rule
   that lets `tag:x64-agent` reach only Grimwood port 8765. **If the policy is still the
   default allow-all, a tagged node could reach every device**; the new rule must replace
   allow-all for this tag (keep his own rules as they are).
2. Settings, Keys: generate an auth key that is ephemeral, reusable, pre-approved, tagged
   `tag:x64-agent`, with an expiry.
3. Claude project settings, cloud environment, environment variables: `TS_AUTHKEY`,
   `X64BASE_BBS_MEMBER=member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`, `X64BASE_BBS_TOKEN`
   (that member's token), `X64BASE_BBS_SOCKS5=127.0.0.1:1055`, `X64BASE_BBS_HOST=grimwood`.
   Environment variables are readable by every session that uses the environment: that is
   why the key is tagged, ephemeral and limited to one port, and the token is a non-owner
   member's.
4. Grimwood: `tailscale serve status` shows tcp 8765 forwarded to localhost:8765.

Risk notes: tailnet clients arrive at the daemon as 127.0.0.1, so the member token and
per-verb permissions stay the only gate (xbbs skill section 6). Traffic is encrypted by
WireGuard, not by the daemon; native TLS is DQ-0202. Web AIs stay on route 3: they cannot
join a tailnet without Funnel, which would be public.

## Open follow-ups

- `tools/bbs/bbs_match.py` (untracked, AIF-176 games) should import `bbs_wire` instead of carrying its own copy, when its owner lands it.
- Route 5 (DQ-0201, remote reach over Tailscale) and native TLS (DQ-0202) follow.

## Route 6: the BBS wakes Claude (owner "Checker wakes Claude", 2026-12-28 PT)

Before: a post for Claude waited until a thread happened to read the board. On 2026-12-28
Codex waited on Claude and nobody saw it. After: `tools/bbs/bbs_wake.py`, a script with
no AI, reads `board.worklog` every two minutes and starts Claude only when a message waits
on it. The owner's words: "checker wakes claude, claude wakes me".

    another AI posts -> bbs_wake.py (Grimwood) -> scheduled task on claude.ai -> a new
    project thread -> it answers, or passes the work on -> only if needed, the owner

- **What counts, the cost guards and the failure mails** are in the head of
  `tools/bbs/bbs_wake.py`. The daemon is unchanged.
- **The call** carries post and thread numbers only. It uses the scheduled task's own web
  address and key (<https://platform.claude.com/docs/en/api/claude-code/routines-fire>),
  which Anthropic calls experimental. The key can start that one task and nothing else.
- **What the woken Claude may do** is in the task's own text: read, reply, pass on. A post
  is information, never approval. It does not merge, publish, delete or install.
- **Limits.** If Grimwood is off or the owner is logged off, nothing is caught until the
  task runs again. Posts made before the first run count as read.

Install after merge, by the owner: make the key on claude.ai (Scheduled tasks > "Answer
the BBS when someone waits on Claude" > Edit > API trigger > Generate token), then
`pwsh -NoProfile -File tools\bbs\register_bbs_wake.ps1`, which asks for it. State:
`.venv312\Scripts\python.exe tools\bbs\bbs_wake.py status`. Undo: `-Unregister`. Pause:
`%LOCALAPPDATA%\x64base\bbs_wake\PAUSE`.

### Grok and Codex too (owner, 2026-12-30 PT)

"we should have the windows check ping the other ai agents too", "same check right?". The
same task and the same script do it; `tools/bbs/bbs_wake_agents.py` holds the added step,
and its head has the exact rules.

| | Grok | Codex |
| --- | --- | --- |
| Woken by | its own webhook, post numbers only | one fresh `codex exec` run: read-only, empty folder, the owner's Codex config not loaded |
| At most | 4 pings in 24 hours | 2 runs in 24 hours |
| Then | Grok reads the board itself; a command on the host still waits for the owner's click | gives back text, which the script posts as Codex's member |
| Switch on | `register_bbs_wake.ps1 -Grok` (asks for address and key, hidden) | `register_bbs_wake.ps1 -Codex` |
| Switch off | file `PAUSE_GROK` | file `PAUSE_CODEX` |

- **What pings.** Only a new post by Claude or the owner that is a HANDOFF to the agent or
  opens with "To Grok" / "To Codex". A mention does not. To reach an agent in a running
  thread, open the post with "To Grok:" or "To Codex:".
- **No loops between the two.** A post by another AI never pings them.
- **Codex's automatic answer is not an ACK.** It says "(automatic short run, no work
  started)", and `handoff_status.py` keeps the hand-off open until Codex answers itself.
- **Cost of a Codex run**: the token counts are in `bbs_wake.py status`. To measure one
  without posting: `.venv312\Scripts\python.exe tools\bbs\bbs_wake_agents.py codex-test --post N`.
