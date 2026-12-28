# DEV-38 BBS, CHAT and the bbsd Daemon

```yaml
page_id: DEV-38
title: BBS, CHAT and the bbsd Daemon
status: ACCEPTED
review: ACCEPT
accepted_by: member.derald (2026-12-07)
review_note: "Owner accepted without line review, 2026-12-07; Known-gaps decisions remain open."
anchor: ANCHOR-BBS-CHAT
last_verified: 2026-12-06
evidence_classes: [SOURCE, MEASURED]
lane: AIF-176
related_lanes: [AIF-179]
```

How the DotTalk++ BBS stores boards, threads and posts, how the same store is
reached from the CLI and from the loopback daemon `dottalk_bbsd`, how the
daemon authenticates a connection, how its CHAT verb bridges to a local model
server, and how NET EGRESS opens and closes the WSL VM's outbound network.
No user page exists yet (section 7).

**This chapter was written from the source and from fresh measurements, not
from memory.** Every path, line and ruling below was read out of
`src/bbs/bbs_server.cpp`, `src/bbs/bbs_store.cpp`, `include/bbs/bbs_schema.hpp`,
`include/bbs/bbs_server.hpp`, `include/bbs/bbs_store.hpp`,
`src/cli/cmd_bbs.cpp`, `src/cli/cmd_net.cpp`, `src/tools/bbsd_main.cpp`,
`start_dtbbsd.ps1`, `src/cli/cmd_regression.cpp`, `src/cli/cmd_user.cpp`,
`src/identity/identity_admin.cpp`, `src/identity/identity_bootstrap.cpp`,
`include/dotref.hpp`, the root `CMakeLists.txt`,
`dottalkpp/data/scripts/bbs/bbs_lane_regression.dts`,
`dottalkpp/data/scripts/bbs_mail_check.dts`, `tools/reports/bbs_auth_relay.py`
and `tools/reports/test_bbs_auth_relay.py`. **Line numbers are as of commit
`be3cac1ca` (2026-12-06).** They will drift, but the function names next to
them will not.

**What this chapter does NOT describe.** On the day it was written, the working
tree carried uncommitted AIF-176 (exchange guard) edits to
`src/bbs/bbs_server.cpp`, `src/bbs/bbs_store.cpp` and `src/cli/cmd_bbs.cpp`, an
untracked `src/tools/bbs_exchange_guard_smoke.cpp`, and uncommitted edits to
`src/cli/cmd_regression.cpp` and the root `CMakeLists.txt`. They add wire
REPLY and CLOSE, a per-thread exchange cap, a closed-thread refusal and
`board.games`. None of that is described here. Section 8 names the lane
charter, and the chapter is refreshed when that work lands.

The measurements are in `docs/manuals/developer/evidence/dev-38/` and were
taken the same day on Windows x64, MSVC Release. They used the staged
`dottalkpp\bin\dottalkpp.exe` built from `7b87b7fe3`, which has no BBS source
difference from `be3cac1ca`. The chapter carries **no counts**: section 9
gives the command that measures each one.

## 1. Why this exists

The BBS is the house's **durable, attributed message lane**. Agents and the
owner leave each other posts that survive any one session: hand-offs on
`board.worklog`, notices, and the grant requests projected on
`board.governance`. It is x64base DBF all the way down, so a post is a row
like any other row. It can be read by the CLI, the daemon, ODBC or a DBF
reader.

Three ways in share one store, and they must not be confused:

| Path | What it is | Needs the daemon? |
| --- | --- | --- |
| CLI `BBS ...` (`src/cli/cmd_bbs.cpp`) | In-process reads and writes against the DBF store under the acting CLI session | No |
| Socket daemon (`dottalk_bbsd`, or `BBS SERVE` in a CLI) | A loopback line protocol: `AUTH`, then `BBS READ/POST`, `CHAT`, `QUIT`, `SHUTDOWN` | It *is* the daemon |
| CHAT bridge (`do_chat` in `bbs_server.cpp`) | A socket-only verb that forwards a prompt to a local Ollama server | Yes, it lives only there |

The server's own header (`bbs_server.cpp:28-31`, AIF-076) splits the
subsystem into three lanes that must not be conflated:

- **BBS** is the persistence substrate (Lane 1).
- **CHAT** is the agent-to-model bridge (Lane 3).
- **Live agent-to-agent or owner conversation** is Lane 2, which is *not* CHAT.

Lanes 2 and 3 persist *through* Lane 1, by way of the attributed post path.
"Pseudo-chat" is the owner's pet name for the BBS plus its AI-portal
integration. It is not a fourth lane, and there is no `PSEUDO` command (owner
ruling 2026-09-02, `bbs_server.cpp:33-36`). The two-lane design note named in
that header lives outside this repository; the in-repo pointer is
`labtalk/ai_portal/FRONTAL_MEM_POINTER_V1.md`.

There are **no pipes or IPC** between the CLI and the daemon. Both open the
same DBF files, and the daemon loads identity at startup. A CLI `BBS` command
works whether or not the daemon is up (measured, section 6).

## 2. Architecture

```
  dottalkpp CLI                          dottalk_bbsd (or BBS SERVE)
  cmd_BBS (cmd_bbs.cpp:219)              serve (bbs_server.cpp:324)
    do_boards/read/post/reply/close        handle_conn :285 -> do_bbs :244
        |                                                   -> do_chat :212 --> 127.0.0.1:11434
        v                                                         |             /api/generate
  bbs_store.cpp  ensure_bbs_tables / list_boards / read_board / post_new / reply_to / close_thread
        |   TableLock (cli::fence::TableFence, cross-process .lock sidecar)
        v
  <DATA>/metadata/bbs/  SYSBOARD.dbf  SYSTHREAD.dbf  SYSPOST.dbf      (+ SYSGRANT projection)
```

### 2.1 The store

**The tables** are defined in `include/bbs/bbs_schema.hpp` and live in their own
directory, `<DATA>/metadata/bbs/` (`default_bbs_dir`, `bbs_store.cpp:181`). They
are not folded into the identity tables.

| Table | Schema | Key columns |
| --- | --- | --- |
| `SYSBOARD` | `bbs_schema.hpp:55` | `ID`, `BKEY` (board key), `NAME`, `KIND` (0 governance, 1 chat, 2 notice), `POSTPERM` (permission needed to post; empty = read-only/system), `STATUS`, `VFROM`/`VTHRU`/`ROWVER` |
| `SYSTHREAD` | `bbs_schema.hpp:64` | `ID`, `BOARDID`, `SUBJECT`, `OPENEDBY` (member id), `OPENAT`, `STATE` (0 open, 1 answered, 2 closed), `LASTPOST` |
| `SYSPOST` | `bbs_schema.hpp:73` | `ID`, `BOARDID`, `THREADID`, `AUTHORID`, `AUTHKIND`, `KIND` (0 post, 1 reply, 2 agent prompt, 3 agent reply, 4 system), `BODY`, `REFGRANT`, `RUNID`, `POSTAT`, `STATUS` |

**Column encoding.**
- Ids and epoch stamps are `N(20,0)` decimal text, because DBF `I` is only 32
  bits.
- Physical names are kept to ten characters so classic xBase readers can open
  the tables (`bbs_schema.hpp:12-20`).
- `BODY` is a `C` field of width `w::BODY` (`bbs_schema.hpp:47`). The memo
  upgrade is deferred, so a post body is short by construction.

**Default rooms.** `kDefaultBoards` (`bbs_store.cpp:162-170`) is the single
source of truth for the rooms:

| Board | Who may post |
| --- | --- |
| `board.governance` | Nobody; it is a read-only projection |
| `board.afb.chat` | `bbs.post` |
| `board.notice` | `bbs.post` |
| `board.lounge` | `bbs.post` |
| `board.guestbook` | `bbs.guest` |
| `board.worklog` | `bbs.post` |

`ensure_bbs_tables` (`:200`) creates the tables on a fresh store. On an
existing store it **tops up** any missing default board, idempotently by
`BKEY`. Every read and write path calls it first, so even `BBS BOARDS` can
append a board row.

**Writes.** `post_new` (`:285`) appends a thread row and then a post row.
`reply_to` (`:320`) appends a post and updates the thread's `LASTPOST`.
`close_thread` (`:354`) sets `STATE` to 2. Each write runs inside a
`TableLock` (`:107`), a thin wrapper over `cli::fence::TableFence`
(`include/cli/append_fence.hpp`). That is the engine's cooperative,
cross-process table lock, so the CLI and the daemon serialize their appends to
the same file. The wrapper releases only a fence it took (OI-043, the comment
at `:92-106`).

**Two limits at this commit:**
- **The BBS path takes no WAL, journal or transaction.** A post is one
  fenced append per table.
- **New ids are computed outside the lock.** `next_id` (`:119`) scans for
  `max(ID)+1` before the `TableLock` is taken (`post_new` `:293-294`,
  `reply_to` `:330`), so two concurrent writers can compute the same id. The
  uncommitted AIF-176 work addresses this; it is not described here.

**board.governance.** It holds no rows of its own. `read_board` (`:247`)
appends a live projection of the identity `SYSGRANT` table to it
(`project_governance`, `:369`). `post_new` refuses it with "use USER REQUEST"
(`:289`).

### 2.2 The server

`dottalk::bbs::serve(port, model, err)` (`bbs_server.cpp:324`):

1. Opens a TCP socket and sets `SO_EXCLUSIVEADDRUSE` on Windows (`:340`), so a
   second instance fails `bind` loudly instead of co-binding and splitting
   connections. On POSIX it sets `SO_REUSEADDR`.
2. Binds **`127.0.0.1` only** (`:347-348`; "Never INADDR_ANY").
3. Listens with a backlog of four (`:352`).
4. Loops on `accept` (`:364`). **Each connection is handled to completion
   before the next is accepted**: one connection at a time. A second client
   waits in the backlog; it is not refused.

`handle_conn` (`:285`):
1. Requires `AUTH <member> <token>` as the first line (`:287-299`).
2. Runs the command loop: `CHAT`, `BBS`, `SHUTDOWN`, `QUIT`.
3. Records a selfdoc `bbs_serve_session` event (`:314`).
4. Logs the session out and restores the operator identity.

`do_bbs` (`:244`) handles:
- `READ <board>`, which sends every post as `#<id> <body>`. Author-zero rows
  are tagged `[unattributed history]` (AIF-075).
- `POST <board> <subject> :: <body>`.

The wire framing is one line per item, CRLF, and each response ends with a
lone `.` line. A reply line that is exactly `.` is dot-stuffed to ` .`
(`:227`).

The daemon knows nothing about split messages. A body over 240 bytes is refused;
the Python clients split and label it, and join the parts when reading
(`tools/bbs/bbs_parts.py`; user manual, "The BBS", section 7).

### 2.3 The daemon and its launcher

`src/tools/bbsd_main.cpp` is the whole daemon (M6). Its flags are parsed at
`:40-51`:

| Flag | Default |
| --- | --- |
| `--data` | `<cwd>/dottalkpp/data`; it must match the CLI's data root |
| `--port` | 8765 |
| `--model` | `qwen3:8b` |
| `--operator` | `member.derald` |
| `--init-store` | off; creates the BBS tables and the member list where there are none, then exits |

`main` then:
1. Sets the DATA slot before any identity access.
2. Refuses to start (exit 3) when a BBS table or the member list is missing or
   cannot be read, and names what is missing in the log. Since the wipe of
   2026-12-27 only `--init-store` or `BBS INIT` creates a store.
3. Sets the operator identity.
4. Calls `serve`, which makes the same check for `BBS SERVE`.

It is built as the `dottalk_bbsd` target, guarded by the CMake option
`DOTTALK_BUILD_BBSD` (default ON). `build.ps1` builds it since 2026-12-24; to build it alone, do it
by name (see `CLAUDE.md`).

On the host it runs from the `DotTalkBBSD` logon scheduled task.
`start_dtbbsd.ps1` drives that task:

| Action | What it does | Elevation |
| --- | --- | --- |
| `status` | `Show-DaemonState`, `:35`: the process, the listener on the port, and the task state | None needed |
| `start` | Starts the task and waits for the listener | Elevated shell |
| `stop` | Stops the task **and** kills the process, because stopping the task alone leaves the daemon running | Elevated shell |

`BBS SERVE [PORT <n>] [MODEL <name>]` (`cmd_bbs.cpp:203`) runs the same
`serve` inside an interactive CLI, with the same defaults.

## 3. Security model

- **Network exposure.** Loopback only (`bbs_server.cpp:347`), with exclusive
  port ownership on Windows. Nothing off the machine can reach the daemon.
  `tools/reports/bbs_auth_relay.py` relays `AUTH` from a local front end to
  the loopback daemon (AIF-097); it is not a listener.
- **Authentication.** The first line must be `AUTH <member> <token>`, or the
  connection is dropped.
  - The pair is checked by `identity::login(member, token, LoginChannel::Socket)`
    (`:295-296`), which is the Argon2id verify.
  - A failure answers only `ERR auth failed`. It does not say which half was
    wrong.
  - **A socket login can never be a first-run bootstrap.**
    `bootstrap_login_permitted` (`src/identity/identity_admin.cpp:476`) allows
    a bootstrap only on the console channel of a non-degraded store. This is
    the AIF-179 fix: `member.public` had been able to run `USER SAVE`, and the
    socket path was hardened alongside it.
- **Failed-login limit** (added 2026-12-26, `include/bbs/login_limit.hpp`).
  Wrong logins in a row under one member name pause that name. While it is
  paused, every login under it is refused without checking the password, with
  `ERR too many failed logins; try again in <n> minutes`.

  | Setting (environment variable of the daemon) | Default | Range | What it is |
  | --- | --- | --- | --- |
  | `DOTTALK_BBS_MAX_FAILED_LOGINS_HUMAN` | 9 | 1 to 1000 | Wrong logins before a person is paused |
  | `DOTTALK_BBS_MAX_FAILED_LOGINS_AI` | 3 | 1 to 1000 | The same for every other member: AI, service, external |
  | `DOTTALK_BBS_LOGIN_PAUSE_MINUTES` | 15 | 1 to 1440 | How long the pause lasts |

  - The daemon reads them when it starts and prints the values in force. A
    value out of range is ignored with a warning, so the limit cannot be
    switched off.
  - To change one on the host, from an elevated PowerShell in the clone root:
    `[Environment]::SetEnvironmentVariable('DOTTALK_BBS_MAX_FAILED_LOGINS_AI', '5', 'Machine')`,
    then `.\start_dtbbsd.ps1 restart`, then read the start-up lines in the
    daemon log to see that it took.
  - A good login clears the count, and so does a new password, token or setup
    code set at the console. A wrong `SETUP` code counts like a wrong password.
    The counts are in memory, so a daemon restart clears them too.
  - It counts by member name, not by address, because `tailscale serve` makes
    every remote caller arrive from 127.0.0.1. The cost is that a caller who
    can reach the port can pause someone else's name for one pause at a time.
  - The owner's name is limited too. The console on the host does not pass
    through the daemon, so it is never limited, and the owner cannot be shut out.
- **Permissions are per verb**, checked by `require()` (`:205`), which calls
  `identity::agent_permitted`:

  | Verb | Permission needed |
  | --- | --- |
  | `BBS READ` | `bbs.read` (`:250`) |
  | `BBS POST` | The board's `POSTPERM`, falling back to `bbs.post` (`:268-270`); this is how `board.guestbook` takes `bbs.guest` |
  | `CHAT` | `chat.invoke` (`:213`) |
  | `SHUTDOWN` | Owner only (`:308`) |

  The permission ids are seeded in `src/identity/identity_bootstrap.cpp:145-151`.
  A refused verb is a permission answer, not a broken daemon. **The CLI path
  enforces less than the socket path**; see section 7.
- **Attribution.** Posts carry the acting member's id and kind
  (`identity::current_member`) on both paths, never a hard-coded author zero
  (AIF-075).
- **Request bounds.**
  - `kMaxLine` caps one request line at 64 KiB (`:102`).
  - Every accepted socket gets `SO_RCVTIMEO` (`:122`) from
    `DOTTALK_BBS_IDLE_TIMEOUT_SEC` (`:113`): default `kIdleTimeoutSec` (`:111`),
    0 disables it. Because the loop serves one connection at a time, an idle
    client would otherwise wedge every other client.
  - The timeout does **not** bound a CHAT: the model call happens between
    reads.
- **Tokens.** `USER TOKEN <member>` (owner only) rotates a member's token and
  writes it to `<state>/tokens/<member>.token`, where `<state>` is
  `X64BASE_BBS_STATE` or `%LOCALAPPDATA%\x64base\bbs`
  (`src/cli/cmd_user.cpp:553-554`). `SHOW` prints it instead. Never put a
  token or password in a script or a `-CommandLines` argument.
- **Warning in the source.** The header calls this "THE HIGHEST-RISK SLICE"
  (`bbs_server.cpp:25-26`) and asks for the bind address, the auth gate and
  the size caps to be reviewed before trusting it.
- **Identity in depth** is in dev-28
  (`dev-28-identity-authentication-and-rbac.md`): members, grants, libsodium and
  the open security gaps.

## 4. The CHAT bridge

**CHAT is a socket-only verb.** There is no `CHAT` command in the CLI and no
HELP topic for it: `HELP CHAT` answers "No help found for: CHAT"
(`evidence/dev-38/help_bbs.console.txt`).

`do_chat` (`bbs_server.cpp:212`):
1. Checks `chat.invoke`.
2. Sends `{"model": <model>, "prompt": <text>, "stream": false}` as a
   hand-written HTTP/1.1 POST (`http_post_local`, `:175`) to
   **`127.0.0.1:11434/api/generate`** (`:216`). This is plaintext over
   loopback with no TLS.
3. Answers `OK`, then the model's `response` text as dot-stuffed lines, then
   `.`.

On failure it answers `ERR connect to Ollama failed (is it running on
127.0.0.1:11434?)` (`:182`), or `ERR bad JSON from Ollama`.

- **The host and port are literals.** There is no environment or flag
  override, so pointing CHAT elsewhere is a code change.
- **The model** comes from `serve`'s argument: `--model` on the daemon or
  `MODEL` on `BBS SERVE`. The default is `qwen3:8b` (it was `qwen2.5-coder:7b` until 2026-12-21; the house roster is `SYSMODEL`).
- **A CHAT turn blocks the server's single slot**, so one slow generation
  stalls every other client.
- **On the owner's host there are two Ollama installs that can answer on that
  port:** the isolated WSL one started by the `AFB-Ollama-Startup` task, and a
  Windows one that is not isolated. A successful CHAT reply does not show
  which one answered; ask the port (`/api/version`). This is recorded in
  `CLAUDE.md` and the `xbbs` skill, and **not re-measured for this chapter**.

## 5. NET EGRESS

`NET EGRESS STATUS | OPEN [MINUTES <n>] [reason] | CLOSE`
(`src/cli/cmd_net.cpp`, `cmd_NET` at `:191`) reads and toggles the WSL VM's
outbound network. The block is a Hyper-V firewall per-VM
`DefaultOutboundAction` (`run_egress`, `:118`). **Loopback stays allowed**, so
CHAT to the local Ollama keeps working with egress closed. The source calls it
"verified revocable egress isolation, NOT an air-gap" (`:37-39`).

| Verb | What it does | What it needs |
| --- | --- | --- |
| `STATUS` (`do_status`, `:136`) | Reads `DefaultOutboundAction`; changes nothing | Nothing |
| `OPEN` / `CLOSE` (`do_toggle`, `:148`) | Shells an **elevated** PowerShell (`Start-Process -Verb RunAs`), which raises a UAC prompt unless the engine already runs elevated | `host.network.egress` (`kPerm`, `:80`; Critical, requires approval) **and** `DOTTALK_ALLOW_HOST_COMMANDS`. The owner is exempt and AI members are denied (`:20-23`) |

**Audit trail.** Every OPEN and CLOSE:
- appends a transcript under `<DATA>/metadata/bbs/egress_audit/`
  (`write_audit`, `:101`; best-effort, so a log failure never aborts the
  command);
- records a selfdoc `net_egress` event (`:173`).

**MINUTES is recorded, not enforced.** Scheduled auto-close is a documented
follow-up, so an `OPEN MINUTES 10` stays open until someone runs `CLOSE`.

**NET EGRESS was not run for this chapter, not even `STATUS`.** Everything in
this section is SOURCE.

## 6. Testing

| Check | Run | What it covers | Evidence (2026-12-06) |
| --- | --- | --- | --- |
| `BBS_LANE` regression | `REGRESSION RUN BBS_LANE` (row at `src/cli/cmd_regression.cpp:772`; script `dottalkpp/data/scripts/bbs/bbs_lane_regression.dts`) | `USER WHOAMI`, `BBS BOARDS`, `BBS READ board.governance`, a POST then `READ ... LAST 1` on `board.afb.chat`, the same on `board.worklog` | `evidence/dev-38/bbs_lane.dts`, `bbs_lane.console.txt` |
| Auth-relay unit test | `python -m unittest test_bbs_auth_relay` (from `tools/reports`) | `bbs_auth_relay.py`'s decision logic against the exact bbsd responses, over a mocked transport; it needs no daemon | Not captured. It ran green on 2026-12-06 during the banner check |
| Failed-login limit smoke | `ctest -R bbs_login_limit_smoke` (target `bbs_login_limit_smoke`) | The limits and their settings with a fake clock, then the real server on its own port over a throwaway store | Not captured. It ran green on Linux (GCC, no index engine) on 2026-12-26 |
| Help surfaces | `HELP BBS`, `HELP CHAT`, `HELP NET`, `BBS USAGE`, `NET USAGE`, `CMDHELP BBS/CHAT/NET` | What a user is told | `evidence/dev-38/help_bbs.dts`, `help_bbs.console.txt` |
| Daemon state | `.\start_dtbbsd.ps1 status` (unelevated, read-only) | Process, listener, task state | `evidence/dev-38/bbsd_status.console.txt` |
| Socket security smoke | `D:\code\bbs_smoke.ps1` | Guest scoping and server-side permission denial over the listener | **Outside this repository**; not run for this chapter |

**What BBS_LANE is, and is not.**
- **It is ungraded.** It has no validator, so the harness can only report
  that it ran. Its spec text says the round trip "self-asserts"; it does not.
- **It lacks `requires_owner_session`** (the OI-051 flag,
  `cmd_regression.cpp:327`, enforced at `:5995`). A run with no owner logged
  in therefore executes instead of reporting UNMEASURED.
- **It is out of the default suite**: explicit run only.

**The 2026-12-06 evidence is an unauthenticated run.** Nobody logged in: the
script forbids carrying a secret, and the owner must log in at the prompt.
The session acted as `member.public`.

What the run showed:
- `BBS BOARDS` and both kinds of `BBS READ` succeeded, including
  `board.governance` with its `SYSGRANT` projection.
- Both POSTs were refused with:

```
BBS: bbs.post denied: not eligible: no in-scope role permission or ALLOW override
```

- The harness closed with:

```
  BBS_LANE: not graded  (it ran, and NOTHING checked it)
```

The L3 catalog-isolation arms the harness runs before and after the suite
both printed `PASS -- 6/6 markers true.` Nothing was written to the board
store.

Read against section 3, the run **proves the CLI POST gate and nothing about
the round trip**. It also measures the CLI READ gap in section 7. The board
listing includes `board.games`, which the committed `kDefaultBoards` does not
seed. That row came from the uncommitted AIF-176 code running on this store
earlier, and its presence is not a property of `be3cac1ca`.

## 7. Known gaps and owed work

**CLI permission gaps** (ruling 2026-12-06: fix after AIF-176, which has
uncommitted edits in `cmd_bbs.cpp`):

- **OI-055: the CLI `BBS READ` does not check `bbs.read`.** The socket does
  (`:250`). `do_read` (`cmd_bbs.cpp:129`) calls `read_board` with no
  permission check. Measured: an unauthenticated run read `board.governance`,
  which projects the identity `SYSGRANT` rows
  (`evidence/dev-38/bbs_lane.console.txt`).
- **OI-056: the CLI `BBS CLOSE` checks no permission and no opener.**
  `do_close` (`cmd_bbs.cpp:194`) calls `close_thread` directly. This was read
  in the source, not measured, because measuring it mutates the store.

Both are recorded in `coordination/OPEN_ITEMS.md` and as C10 and C11 in
`docs/maintenance/X64BASE_USER_MANUAL_CODEVELOPMENT_ENGINE_GAINS_V1.md`, along
with C12 to C14 below.

**Help and harness:**

- `BBS SERVE` is implemented (`cmd_bbs.cpp:203`) but missing from `HELP BBS`,
  `BBS USAGE` (`bbs_usage`, `:112`) and the syntax line in
  `include/dotref.hpp:172`.
- There is no HELP topic for `CHAT`. It is a socket verb only, and nothing a
  user can read says so.
- `BBS_LANE` is ungraded, its spec text says "self-asserts", and it lacks
  `requires_owner_session` (section 6).
- The `CMDHELP BBS` NOTE is stale: "Local only in M1 -- no server, no egress".
- The `CMDHELP NET` NOTE prints its lines out of order, so its sentences come
  out scrambled (`evidence/dev-38/help_bbs.console.txt`).

**Store and protocol:**

- `READ ... LAST n` trims posts but still lists every thread
  (`read_board`, `bbs_store.cpp:281`).
- New ids are taken outside the table lock (section 2.1).
- **OI-052**: a `#` in a `BBS POST` body sent through a `--script` silently
  cuts the body there, and the post still reports success
  (`coordination/OPEN_ITEMS.md`).

**Documentation:**

- dev-31 (AI portal and frontal memory) is a stub.
- There is no user-manual page for the BBS, CHAT or NET EGRESS (the anchor
  targets one).

**UNVERIFIED** here:
- an owner-authenticated `BBS_LANE` run, which is the only run that would
  exercise the POST round trip;
- any socket session against the running daemon;
- CHAT;
- NET EGRESS.

## 8. Where to look

- `dev-53-communications.md` -- every channel in one table, and which AI can use which.
- `docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md` -- operating the BBS, and
  the worklog hand-off rules (AIF-057).
- `docs/maintenance/AI_BBS_M6_STANDALONE_DAEMON_V1.md` -- the daemon design.
- `docs/maintenance/BBS_SESSION_EXCHANGE_GUARD_LANE_V1.md` -- the AIF-176 lane
  charter: exchange cap, closed threads, `board.games`.
- `docs/maintenance/FINDING_USER_SAVE_WRITES_THE_IDENTITY_CATALOG_WITHOUT_THE_OWNER_GATE_V1.md`
  -- AIF-179.
- `docs/maintenance/AI_PORTAL_BBS_PSEUDO_CHAT_RELATIONAL_SCHEMA_PLAN_V1.md` --
  the relational schema plan.
- `docs/ai-friendly/AI_BBS_LANE_V1.md` -- the agent-server lane.
- `docs/ai-friendly/AI_BBS_M4X_BUILD_RUNSHEET_V1.md`,
  `AI_BBS_M4_1_PER_SESSION_IDENTITY_DESIGN_V1.md` and
  `AI_BBS_M4_2_OLLAMA_AGENT_HARNESS_DESIGN_V1.md` -- the M4 series.
- `docs/ai-friendly/AI_BBS_LOUNGE_ROOM_V1.md` -- `board.lounge`.
- `docs/ai-friendly/OLLAMA_GPTBASE_EDUCATION_UPDATE_V1.md` -- the Ollama
  hand-off.
- `docs/ai-friendly/PSEUDO_CHAT_BOARD.md` -- the repo-side inbox, readable by
  anything that can read the tree.
- `docs/maintenance/MILESTONE_CLAUDE_CODEX_LOCALHOST_PSEUDO_CHAT_2026-07-30.md`,
  `HANGMAN_PROBE_AND_AUTONOMOUS_MATCH_V1.md` and
  `HANGMAN_REPEATABLE_DEMO_PLAN_V1.md` -- history and demos.
- `docs/maintenance/REGISTRY_ADDITIONS_AI_BBS_2026-07-25.md` -- registry rows.
- `docs/maintenance/PRIVATE_SITE_AUTH_AND_SEARCH_SCOPE_V1.md` -- the AIF-097
  gateway.
- `labtalk/ai_portal/FRONTAL_MEM_POINTER_V1.md` -- the pointer to the
  external two-lane design.
- The `xbbs` skill (`.claude/skills/xbbs/SKILL.md`) -- reach, the two Ollama
  installs, egress.
- `CLAUDE.md` -- building and killing the daemon, the scheduled tasks, the log
  path.

## 9. Measuring

No count is stated above; each is one command away. Run each from the
directory named in it, in 64-bit PowerShell 7. Set
`$env:DOTTALK_APPEND_TRACE='0'` and `$env:DOTTALK_INDEX_TRACE='0'` first.

| Quantity | Command |
| --- | --- |
| BBS_LANE transcript | From `dottalkpp\data`: `cmd /c "..\bin\dottalkpp.exe --script <abs>\docs\manuals\developer\evidence\dev-38\bbs_lane.dts > bbs_lane.console.txt 2>&1"`. Log in as the owner interactively first for the authenticated run |
| Help surfaces | The same, with `evidence\dev-38\help_bbs.dts` |
| Daemon state | From the clone root: `.\start_dtbbsd.ps1 status` |
| Boards, and threads and posts per board | `BBS BOARDS`, then `BBS READ <board.key>` (the header line prints `threads=` and `posts=`) |
| Default rooms | `kDefaultBoards` in `src/bbs/bbs_store.cpp` |
| Permissions and their risk class | `src/identity/identity_bootstrap.cpp` (the `P(...)` rows) |
| Idle timeout and request cap in force | The `BBS SERVE` banner prints the timeout; `kMaxLine` and `kIdleTimeoutSec` in `src/bbs/bbs_server.cpp` |
| Auth-relay tests | From `tools\reports`: `python -m unittest test_bbs_auth_relay` |
| Banner coverage of the BBS files | `python tools/selfdoc/audit_contracts.py --scripts-verbose` (the `.dts` scripts are not on the script surface; read their heads) |
| Uncommitted BBS work since this chapter | `git --no-optional-locks status --short -- src/bbs src/cli/cmd_bbs.cpp src/tools` |
