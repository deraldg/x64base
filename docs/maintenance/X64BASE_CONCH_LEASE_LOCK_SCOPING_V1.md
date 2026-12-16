# The Conch as a BBS Lease Lock -- Scoping V1 (AIF-195)

Date: 2026-12-11 (Pacific). Status: **RULINGS C-a..C-o APPROVED by Derald 2026-12-11 3:53 PM PT, all as
recommended** ("go"; earlier guidance on C-a: "we start simple, but leave room
for better built into what we do now"). Slice C1 (daemon verbs) BUILT
2026-12-11 after Derald chose "Start C1 now"; C2 (CONCH command) and C3 (git/push gate) BUILT
2026-12-11 after his "go"; C4 history (CONCH LOG, FALLBACK rows) BUILT 2026-12-12 ("c4 conch hist"). See section 7. Lane AIF-195 (claim
`coordination/aif/AIF-195.claim`, run project-thread-conch, member
`member.ai.claude.cowork`). Author: Claude (project thread "Design the conch as
a BBS lease lock"), requested by Derald.

Credit: "the conch" is from William Golding, *Lord of the Flies* (1954): only
the one holding the conch may speak at the assembly. House term coined by the
owner 2026-12-10 (`labtalk/ai_portal/AI_GLOSSARY_V1.md`, entry `conch`).

## 1. The question, and the short answer

Derald asked (2026-12-11): how do we implement the conch safely? Through the BBS
server? As a request in dottalkpp via `cmd_conch.cpp`? Is it handed from entity
to entity, handed out and returned recursively like function calls, or checked
out like a library book from the BBS server?

**Short answer: checked out like a library book, from one librarian.**

| Library | Conch | Industry name |
| --- | --- | --- |
| The library (one desk) | the BBS daemon `dottalk_bbsd` | single lock authority |
| Check out a book | `CONCH TAKE` | acquire |
| Due date | lease expiry (default 15 min) | lease / TTL |
| Renew before it is due | `CONCH RENEW` | lease keep-alive |
| Return the book | `CONCH RELEASE` | release |
| Holds list | FIFO queue per conch | wait queue |
| Hold shelf: "pick it up within N days" | pickup window (default 60 s) | grant-on-release with claim timeout |
| Overdue book is simply due back; the library does not wait forever | expired lease frees itself | lease expiry |
| Librarian takes a book back | owner-only `CONCH BREAK` | administrative force-unlock |
| Circulation record | x64 audit table | audit log |
| Your library card | BBS member + token (Argon2id AUTH) | authenticated identity |

The two other shapes Derald named are rejected, for reasons in section 5:

- **Handed from entity to entity (peer-to-peer passing):** if the receiver is
  gone, the conch is stranded and nobody knows who has it.
- **Handed out and returned recursively, like function calls (nested
  locking):** a middle holder that dies strands everything below it, and two
  AIs holding one conch each while waiting for the other's is a deadlock. That
  is the classic failure of nested locks.

`cmd_conch.cpp` is still part of the answer, but as a **client** of the
librarian, not as a second librarian.

## 2. What the conch protects, and what it does not

Measured 2026-12-11 from `development` @ 226948a and the Grimwood tree
(read-only).

**The hard lock already exists and stays.** In git the physical conch is
`.git/index.lock` (and the ref locks). Git takes it for the length of one write.
It is a real mutex on one machine. What it does not give us:

1. **Turn-taking for a whole landing.** A landing script is many git writes
   (add, commit, worktree add, branch, push). Between them nobody holds
   `index.lock`, so another session can slip a `git add` in between. That is the
   2026-12-07 "shared index sweep" (c43cd6ce1 swept in Codex's staged MW-0
   deletions).
2. **Who is waiting, and who is first.** Today a script waits up to
   `-WaitSeconds` and then stops. There is no queue and no fairness.
3. **Who holds it, and since when.** `index.lock` is a zero-byte file. It says
   nothing about who made it.
4. **A record.** Nothing logs who held the tree and when.

So the conch lease is a **coarse, advisory, turn-taking lock above git's own
locks**. It does not replace `index.lock`. Section 6.6 says plainly where it
stays advisory.

**Who needs it.** Since 2026-12-10, lanes land from their own linked worktrees
by PR, and cloud threads work in their own clones. That shrinks the shared
surface a lot, but not to zero:

| Writer | Touches a shared git dir? | Needs the conch? |
| --- | --- | --- |
| Derald's landing scripts (`New-LanePR.ps1`, `Sync-Development.ps1`, `Sync-SetAside.ps1`) | yes: the shared `D:\code\ccode` tree, and its `.git` for worktree add/remove | **yes** |
| Remote Control / Cowork Claude sessions on Grimwood | yes | **yes** |
| Codex (local, scheduled 4-hourly) | yes (`D:\code\ccode`, or `ccode_codex` if adopted) | **yes** |
| Scheduled tasks that commit (tier0 refresh hook rider, report jobs) | yes | yes, as their own service member |
| Nightly backup (`tools/backup_tools/`) | reads only (bundles) | no |
| Cloud threads | their own clone in the cloud container | no (and cannot reach the daemon) |
| Hosted web AIs | no git at all | no |
| Beta testers over Tailscale (PR 25) | no git | **must not** be able to take it |

## 3. Prior art in the tree (measured 2026-12-11)

| What | Where | What it gives the conch | Gap |
| --- | --- | --- | --- |
| Local conch preflight | `tools/git/Assert-GitReady.ps1` (cfdfc493d) | lock-file wait, stale verdict + Move-Item line, half-done op check, branch check, `-Lane` worktree check; called by `New-LanePR.ps1`, `Sync-Development.ps1` | no holder identity, no queue, no record; one machine |
| Staged-set guard | `Assert-StagedOnly` (same file), `tools/coordination/worktree_owners.py --check-staged` | refuses foreign staged paths | detects a sweep after the fact; does not prevent the interleave |
| Advisory file lock | `tools/coordination/session_coordinator.py lock/unlock` | O_EXCL lock file under `coordination/locks/` (gitignored), holder + time | **no expiry enforced** (`STALE_MIN = 240` is only a label in `status`), and **`unlock` does not check the holder**: any run can remove anyone's lock |
| Presence / check-ins | `session_coordinator.py checkin/checkout`, `coordination/active_sessions/*.yaml` | heartbeat_utc, member, run, files | presence, not mutual exclusion |
| Protocol doc | `docs/maintenance/AI_SESSION_COORDINATION_PROTOCOL_V1.md`, "Limits / honest reach" | already says: "not a distributed lock service"; advisory locks depend on cooperation; clock skew affects stale windows | this lane is the answer it points at |
| Engine record/file locks | `xbase::locks` (RLOCK/FLOCK, `.lock` sidecars, pid-stamped, stale-owner recovery); AIF-120 lock rulings (`docs/maintenance/AIF120_LOCK_*`), AIF-113 `LOCK_RELEASE_AND_RECOVERY_LANE_V1.md` | durable table writes for the audit tables; known liveness trap (AIF120_LOCK_RECLAIM_V1: Windows `is_pid_alive` treats access-denied as dead) | pid liveness is the wrong test for a lease; time is |
| BBS daemon | `src/bbs/bbs_server.cpp`, `src/tools/bbsd_main.cpp` | line protocol framed by `.`; `AUTH <member> <token>` (Argon2id, never bootstrap, AIF-179); `require(perm)` gate; owner-only `SHUTDOWN`; **serialized single-threaded accept loop** (one connection at a time); idle timeout; binds 127.0.0.1:8765 only | no lock verbs; CHAT holds the loop while Ollama answers |
| Permission catalog | `src/identity/identity_bootstrap.cpp:156-158` (`bbs.read`, `bbs.post`, `chat.invoke`) | the place to add `conch.take` / `conch.break` | |
| Remote BBS client (open PR 25, AIF-191) | `src/bbs/bbs_client.cpp` (new), `BBS REMOTE ...` in `cmd_bbs.cpp` | a ready line-protocol client the CONCH command can reuse | `tailscale serve` forwards tailnet traffic to localhost, so **every remote connection looks like 127.0.0.1**. The address cannot be the gate; permission must be |
| Owner notes | `labtalk/registries/projects.yaml`, `project.bbs.cooperation` | "Daemon-side source (bbs_server CHAT lane) is NO-GO until an AIF is claimed and Phase-0 is signed; core file, protected-adjacent." | this AIF is that claim; Phase 0 = these rulings |

Search-map row to add when this lands: "conch / lease lock / git turn-taking ->
this doc".

## 4. Outside prior art (the gold standard)

| System | Shape | What we take |
| --- | --- | --- |
| Gray & Cheriton, "Leases" (SOSP 1989) | time-bounded grant from a server | the core idea: a grant that ends by itself |
| Google Chubby (Burrows, OSDI 2006) | one lock service, coarse-grained advisory locks, sessions + keep-alives, **sequencers** | coarse + advisory is right for "whose turn"; sequencer = our lease number |
| Apache ZooKeeper lock recipe | ephemeral sequential nodes, each waiter watches only its predecessor | FIFO queue that cleans itself when a waiter dies; avoid the "herd" |
| etcd leases / `etcdctl lock` | lease with TTL + keep-alive; lock key bound to lease | TTL + RENEW exactly |
| Kleppmann, "How to do distributed locking" (2016) | **fencing tokens**: the lock hands out a rising number; the resource refuses an older one | the honest limit of any lease (6.6) and the commit trailer idea (C-m) |
| Git LFS file locking (`git lfs lock/unlock/locks`, `--force`) | server-side lock per path, owner shown, admin force-unlock | closest git-world precedent: the server is the authority; force-unlock is an admin act |
| Perforce exclusive checkout (`+l` filetype) | server-side checkout, admin can revert another user's open | "checkout" vocabulary; admin override |
| Libraries | checkout, due date, renew, holds, hold shelf | the teaching frame (section 1) |

What none of them do: recursive (nested) handout of one lock, or peer-to-peer
passing without a server. Both exist in textbooks (token ring, reentrant
mutexes) and both are avoided for exactly the stranding and deadlock reasons
in section 5.

## 5. Options

### Option A: BBS daemon lease, one authority [RECOMMENDED]

The daemon holds the lease table in memory, writes every change through to x64
tables, and answers `CONCH ...` verbs on the existing socket after `AUTH`.
Clients: `CONCH` in dottalkpp (`cmd_conch.cpp`), `Assert-GitReady` (via a small
socket call), Codex and scheduled jobs (same verbs).

- Pros: one place decides; identity and permissions already exist; audit is
  natural; the serialized accept loop makes every TAKE atomic with no extra
  locking; dogfoods x64 tables; teaches a real distributed-systems pattern.
- Cons: touches `bbs_server.cpp` (protected-adjacent, needs this AIF's Phase 0);
  depends on the daemon being up (handled by C-j fallback); a long CHAT blocks
  the loop, so RENEW can be late (handled by TTL margin, C-c, and C-o).

### Option B: file lease only (extend `session_coordinator.py lock`)

Add expiry and holder-checked unlock to the existing O_EXCL file lock.

- Pros: no daemon change; works when the daemon is down; small.
- Cons: no authenticated identity (a run name is just text); no fair queue
  without more files; still one machine; any process can delete the file. It
  fixes two real bugs (no expiry, unchecked unlock) but is not a librarian.
- Keep in mind as the fallback's foundation and fix those two bugs anyway (C-k).

### Option C: git-native lock (a ref on GitHub as the lock)

Push a `refs/conch/<repo>` ref; a push that loses the race fails.

- Pros: works across machines, including cloud clones.
- Cons: every TAKE is a network round trip; rulesets and the cloud proxy
  complicate custom refs; no expiry without a reaper; cloud clones do not need
  the conch anyway. Rejected.

### Option D: external lock service (etcd, Consul, Redis)

- Pros: battle-tested; exactly the industry tool.
- Cons: a new always-on service on Grimwood for one machine's worth of writers;
  a second identity system next to BBS members. Free and open source, so it
  passes the "tools we teach with" rule, but it is the "platinum" cost for this
  scale. Rejected for now; Option A's verbs map one-to-one onto etcd's, so a
  move later is a client change.

### Option E: peer-to-peer handoff or recursive (nested) handout

As Derald described. Rejected: stranding when a holder dies, deadlock between
two holders, and no single answer to "who has it now".

## 6. Design (Option A)

### 6.1 Names: what a conch guards

One conch per **resource key**. Proposed keys:

- `git:ccode` -- the `D:\code\ccode` repository: its shared working tree,
  its index, and its `.git` admin operations (worktree add/remove, branch
  create, fetch into shared refs). Linked lane worktrees share this `.git`.
- `git:x64base-staging` -- `C:\x64base`.
- `git:x64base-site` -- `D:\dev\x64base-site`.
- `git:dottalkpp-lean` -- `D:\dev\dottalkpp-lean`.

The key is a name registered in a table (C-b), never a raw path, so two
spellings of one folder (`D:\code\ccode`, `/mnt/d/code/ccode`) cannot become
two conches. That path-form trap already bit the role guard (3dd3871ef).

Granularity (C-a): one conch per repository, or one per working tree?
Recommendation: **per repository in v1**. Linked worktrees have their own index,
but they share the object store, the refs and the worktree list, and the risky
landing steps (`git worktree add`, branch create, Sync-Development) are
repository-wide. One conch per repo needs no lock ordering rule. Commits are
short, so contention should be low; if measured contention says otherwise, v2
splits worktree conches out with a fixed order (repo before worktree).

### 6.2 Verbs (socket protocol, after AUTH)

All responses use the existing `.` framing. Times are **seconds remaining from
the daemon's clock**, never absolute client times, so client clock skew does
not matter (the protocol doc's own warning).

```
CONCH TAKE <key> [ttl_sec] [:: reason]
  <- OK GRANTED <key> lease=<n> expires_in=<s>
  <- OK QUEUED <key> position=<k> holder=<member> expires_in=<s>
  <- ERR ...                     (unknown key, no permission)
CONCH RENEW <key> <lease>        <- OK RENEWED <key> lease=<n> expires_in=<s> | ERR NOT HOLDER | ERR EXPIRED
CONCH RELEASE <key> <lease>      <- OK RELEASED <key> next=<member|none> | ERR NOT HOLDER
CONCH STATUS [<key>]             <- one line per key: holder, lease, expires_in, queue length
CONCH QUEUE <key>                <- one line per waiter: position, member, waiting_for
CONCH WAIT <key> <ticket>        <- OK GRANTED ... | OK QUEUED position=<k>   (a waiter's keep-alive)
CONCH LEAVE <key> <ticket>       <- OK LEFT                                     (stop waiting)
CONCH BREAK <key> :: <reason>    <- OK BROKEN <key> was=<member> lease=<n>      (owner only)
```

- **TAKE is never blocking.** The daemon serves one connection at a time, so a
  TAKE that waited would freeze the whole BBS. A queued client gets a ticket
  and polls with `WAIT` (C-f). The client-side `CONCH TAKE ... WAIT 300` in
  dottalkpp loops for the user.
- **Not reentrant, not recursive.** TAKE by the current holder (same member,
  same session label) returns the same lease, not a nested count. One RELEASE
  ends it. A different session of the same member queues like anyone else
  (C-e).
- **RENEW and RELEASE need the lease number**, so a script that lost its lease
  (it expired and someone else took it) cannot renew or release the new
  holder's conch by mistake.

### 6.3 The rules

1. One holder per key at a time.
2. A grant has a TTL: default 15 min, minimum 30 s, maximum 60 min (C-c).
   Clients renew at one third of the TTL.
3. An expired lease ends by itself, is logged `EXPIRE`, and the conch goes to
   the next waiter. No liveness guess about processes (pid checks are wrong
   across users on Windows, AIF120_LOCK_RECLAIM_V1).
4. Waiters form a FIFO queue. A waiter must `WAIT` at least every 60 s or it is
   dropped (`SKIP`), so a dead waiter cannot hold up the line (ZooKeeper's
   lesson).
5. On RELEASE or EXPIRE the conch is offered to the first live waiter, who has
   a **pickup window** (60 s) to `WAIT` and receive the grant. Missed pickup =
   `SKIP`, next waiter.
6. Only the owner (`member.derald`, `is_owner_member`) can BREAK, and must give
   a reason. A break is logged and the old holder's next RENEW gets `ERR
   BROKEN`.
7. Every grant, renew, release, expire, skip and break is logged.
8. The lease number rises forever per key (never reused), so it is a fencing
   token (6.6).

### 6.4 State: x64 tables (dogfooding)

In memory in the daemon for speed; written through on every change; reloaded on
daemon start. Under the BBS data root (C-h). **As built (C1):** the BBS schema keeps
physical table names to 10 characters (`include/bbs/bbs_schema.hpp`), so the
tables are `SYSCONKEY`, `SYSCONCH`, `SYSCONQ` and `SYSCONLOG`; the column is
`PARENTKEY`. The names below are the design names:

- `SYSCONCHKEY` -- registered keys: KEY, PARENT_KEY (empty in v1; see C-a),
  REPO_PATH, DESC, ACTIVE.
- `SYSCONCH` -- one row per key, current state: KEY, LEASE_NO, HOLDER,
  SESSION, REASON, GRANTED_UTC, EXPIRES_UTC, NEXT_LEASE_NO.
- `SYSCONCHQ` -- waiters: KEY, TICKET, MEMBER, SESSION, QUEUED_UTC,
  LAST_WAIT_UTC.
- `SYSCONCHLOG` -- append-only audit: TS_UTC, KEY, EVENT
  (TAKE/QUEUE/GRANT/RENEW/RELEASE/EXPIRE/SKIP/BREAK/LEAVE/FALLBACK), MEMBER,
  SESSION, LEASE_NO, DETAIL.

UTC in the tables (house rule, `UTC_CLOCK_AND_ZONE_SELECTION_V1.md`); Pacific
in anything shown to Derald. On restart, a lease whose `EXPIRES_UTC` is past is
expired and logged; a live one survives (a daemon restart should not yank the
conch from someone mid-commit).

Writes use the engine's own FLOCK per append, the same way the BBS store does.

### 6.5 Clients

- **`CONCH` command in dottalkpp (`src/cli/cmd_conch.cpp`).** A socket client
  only (reusing `bbs_client` from PR 25 once it merges). It never writes the
  conch tables directly, even though the CLI can open the store: a second
  writer would make two librarians (C-g). `CONCH STATUS` with the daemon down
  may read the tables read-only and say "daemon down, last known state".
- **`Assert-GitReady -Conch <key>`.** Takes the conch before the local checks,
  keeps a background renew going, and a new `Release-Conch` runs in the
  script's `finally`. If the script dies hard, expiry frees the conch.
  `New-LanePR.ps1`, `Sync-Development.ps1` and `Sync-SetAside.ps1` pass their
  key. The local lock-file checks stay exactly as they are.
- **Codex and scheduled jobs** use the same verbs under their own members and
  service tokens (`%LOCALAPPDATA%\x64base\bbs\tokens\<member>.token`), never
  the owner's.

### 6.6 Honest limits

- **Advisory.** git does not ask the daemon before it writes. A script that
  skips `Assert-GitReady`, or a human typing `git commit`, ignores the conch.
  Git's own `index.lock` still stops two writes at the same instant; the conch
  stops two *landings* from interleaving, for everyone who cooperates. Same as
  Chubby: coarse and advisory by design.
- **Fencing is partial.** A holder that stalls past its expiry (a laptop
  sleeps, a debugger pauses) can wake up and keep writing after the conch moved
  on. Real fencing needs the resource to check the token; git will not. The
  closest we can get: `Assert-GitReady` re-checks the lease right before
  `commit` and `push` (cheap), and an optional commit trailer
  `Conch-Lease: git:ccode#<n>` records which lease a commit was made under, so
  an audit can catch a commit made after its lease ended (C-m).
- **Daemon down.** Falls back to today's local rule with a loud warning (C-j);
  turn-taking is lost for that window, the hard lock is not.
- **Long CHAT.** The serialized loop answers nothing while CHAT waits on
  Ollama. With a 15 min TTL and renew at 5 min, a CHAT would have to block for
  10 min to cost a lease. If measured otherwise, C-o moves CHAT off the loop.

## 7. Phasing (after rulings)

- **C0** -- this doc, the claim, the intake row (this PR).
- **C1** -- BUILT 2026-12-11 (PR stacked on the design PR): `include/bbs/conch_lease.hpp`,
  `src/bbs/conch_lease.cpp`, `CONCH` dispatch in `src/bbs/bbs_server.cpp`, permissions
  22 `conch.take` / 23 `conch.break` in `src/identity/identity_bootstrap.cpp`, tables in
  `include/bbs/bbs_schema.hpp`, ctest `conch_lease_smoke` (fake clock, no short-TTL
  switch in the product). An existing identity catalog gets the two permissions from
  `USER PERMS BACKFILL` (owner, once). Original plan for this slice:
  daemon: verbs, permissions `conch.take` / `conch.break`, the four
  x64 tables, restart reload. Spec `CONCH_LEASE` (two clients, short TTL
  only in test builds, expiry, queue order, pickup skip, break, not-holder
  refusals, restart survival). Engine-adjacent: scope check with Derald first.
- **C2** -- BUILT 2026-12-11: `src/cli/cmd_conch.cpp` (usage contract in the file, dotref row,
  registered beside TALK). One connection per command (AUTH, one CONCH line, QUIT), so the CLI
  never holds the daemon's one-at-a-time gate. Remembers the lease/ticket it took, so
  `CONCH RENEW git:ccode` needs no number; `TAKE ... WAIT <s>` keeps a queued ticket alive.
  Member: `X64BASE_CONCH_MEMBER`, else `CONCH MEMBER`, else the logged-in member; token:
  `X64BASE_CONCH_TOKEN` or the member's token file. Daemon port `DOTTALK_BBS_PORT` (8765).
  Its own small socket client until the shared `bbs_client` (BBS REMOTE lane) lands. ctest
  `dottalkpp_conch_cli_test` (no daemon). Not done: message catalog rows; "daemon down, last
  known state" read of the tables (6.5 says *may*).
- **C3** -- BUILT 2026-12-11: `tools/git/Assert-GitReady.ps1` gains `-Conch` (with `-ConchKey`,
  `-ConchTtl`, `-ConchWaitSeconds`, `-ConchReason`, `-ConchMember`, `-RequireConch`),
  `Enter-Conch`, `Assert-ConchHeld` (the C-m re-check: a RENEW, which the daemon refuses unless
  this member holds this lease), `Release-Conch`, a ThreadJob renew every TTL/3. Key from the
  repository's common git dir (all ccode worktrees -> `git:ccode`). Default member
  `member.ai.claude.cowork` (never the owner's: `USER TOKEN` on the owner replaces the owner's
  credential). A child pwsh inherits the lease through `X64BASE_CONCH_HELD` and never releases
  it (Sync-SetAside -> Sync-Development). Fallback (C-j): warning + a row in
  `<state>/conch_fallback.log`, shown once on the next grant and moved to
  `conch_fallback_reported.log`; since C4 they go to SYSCONLOG as FALLBACK events. `New-LanePR`,
  `Sync-Development`, `Sync-SetAside` take it by default (`-NoConch`, `-RequireConch`) and
  re-check before commit, merge, stash and push.
- **C4 history** -- BUILT 2026-12-12 (Derald: "c4 conch hist"): daemon verb
  `CONCH LOG [<key>] [LAST <n>] [MEMBER <m>] [EVENT <e>] [ALL]` (bbs.read) reads SYSCONLOG, newest
  n (default 20, max 200), oldest first; RENEW rows are left out unless `ALL` or `EVENT RENEW`.
  `CONCH NOTE <key> FALLBACK :: <detail>` (conch.take) records a landing that ran on the local
  rule; only the FALLBACK kind is accepted, so no lookalike GRANT/BREAK rows. The CLI shows LOG
  in local time; `Assert-GitReady` sends `conch_fallback.log` rows by NOTE after its next grant
  (sent rows move to `conch_fallback_reported.log`, refused rows stay). Smoke K11.
- **Owner at the dot prompt** -- 2026-12-12 (found on Grimwood: after USER LOGIN member.derald,
  CONCH LOG asked for a token file and told the owner to USER TOKEN himself, which would replace
  his password). Now: STATUS/QUEUE/LOG with no daemon credential, or with the daemon down, read
  the conch tables directly, read only, under the CLI session's bbs.read (C-g allows reads;
  `read_view` in `conch_lease.cpp`). TAKE/RENEW/RELEASE/BREAK as the member the CLI is logged in
  as ask once for that member's password (no echo), kept in memory for the session and sent
  only to the local daemon, whose AUTH already verifies a password. The owner is never told to
  run USER TOKEN on himself. 2026-12-12 follow-up (Grimwood: the first cut still prompted on
  CONCH LOG, because the read path asked for the secret before falling back): read verbs never
  prompt; with no token and no password typed yet this session they read the tables. Once a
  write verb has taken the password, reads go to the daemon with it.
- **C4 rest** -- portal audit view, optional commit trailer, fix
  `session_coordinator.py lock` (expiry, holder-checked unlock) or retire it for
  git targets.

## 8. Rulings (APPROVED 2026-12-11 3:53 PM PT, all as recommended)

- **C-a** Granularity: one conch per **repository** (shared `.git`) in v1,
  with the room for finer conches built in now (owner guidance 2026-12-11:
  "we start simple, but leave room for better built into what we do now"):
  keys are hierarchical (`git:ccode`, later `git:ccode/wt/<worktree>`),
  `SYSCONCHKEY` carries a `PARENT_KEY` column from day one (empty in v1), the
  verbs treat a key as an opaque name, and the lock-ordering rule for v2 is
  written down now: take the parent before the child, release in reverse.
  Adding worktree conches later is then new rows, not a format or protocol
  change. [Adopt per repository, extensible keys]
- **C-b** Keys are registered names in `SYSCONCHKEY` (`git:ccode`,
  `git:x64base-staging`, `git:x64base-site`, `git:dottalkpp-lean`), never raw
  paths. [Adopt]
- **C-c** TTL: default 15 min, minimum 30 s, maximum 60 min; clients renew at
  one third of TTL. [Adopt]
- **C-d** Authority: the BBS daemon `dottalk_bbsd` is the only authority
  (Option A). Peer-to-peer handoff and recursive handout are not supported.
  [Adopt]
- **C-e** Not reentrant: a repeat TAKE by the same holder session returns the
  same lease; another session of the same member queues. [Adopt]
- **C-f** Queue: FIFO; waiters keep alive with `WAIT` every 60 s or are skipped;
  60 s pickup window on release. TAKE never blocks the daemon. [Adopt]
- **C-g** `cmd_conch.cpp` is a socket client only; it never writes the conch
  tables directly. [Adopt]
- **C-h** State lives in x64 tables `SYSCONCHKEY`, `SYSCONCH`, `SYSCONCHQ`,
  `SYSCONCHLOG` under the BBS data root, written through on every change and
  reloaded on daemon start. [Adopt]
- **C-i** Permissions: new `conch.take` (granted to AI and service members that
  write git, not to human beta testers) and `conch.break` (owner only, on top
  of the `is_owner_member` check). Address is never the gate, because
  `tailscale serve` makes tailnet clients look local. [Adopt]
- **C-j** Daemon down: `Assert-GitReady` warns loudly, logs a `FALLBACK` row
  when the daemon is back, and continues with today's local rule. A
  `-RequireConch` switch makes it stop instead, for unattended jobs. [Adopt:
  warn and continue by default]
- **C-k** Fix the two bugs in `session_coordinator.py lock/unlock` (no expiry,
  unlock without a holder check) regardless of this lane, as an aside. [Adopt]
- **C-l** BREAK is owner-only, needs a reason, and is logged; the old holder's
  next RENEW or RELEASE is refused with `ERR BROKEN`. [Adopt]
- **C-m** Fencing: `Assert-GitReady` re-checks the lease right before commit
  and push. Commit trailer `Conch-Lease: <key>#<n>` in phase C4, optional.
  [Adopt the re-check now; trailer later]
- **C-n** Scope: conch verbs answer on the existing socket only, with the same
  idle timeout and size caps; no new port, no HTTP. [Adopt]
- **C-o** CHAT stays on the serialized loop for v1; measure the longest CHAT
  block, and move CHAT to a worker thread only if it comes within 2x of the
  renew interval. [Adopt measure-first]

## 9. Open questions that are really the owner's

1. **C-a, granularity.** DECIDED 2026-12-11: per repository now,
   hierarchical keys and `PARENT_KEY` so per-worktree conches can be added
   later without breaking anything.
2. **Does a human typing git count?** The conch only binds cooperating scripts.
   Should Derald's own hand-typed git be expected to take the conch (a
   `conch` PowerShell alias), or stay outside it?
3. **Tailnet reach.** Should conch verbs be callable over the tailnet at all
   (for a future second dev machine), or refused for any member without
   `conch.take`, which is the same thing today?

## 10. Findings from this scoping (co-development record)

- `session_coordinator.py unlock` removes a lock without checking who holds it,
  and nothing enforces `STALE_MIN`: two real bugs in the existing advisory
  lock, found by writing the comparison table (C-k).
- `tailscale serve` forwarding (PR 25) makes every remote BBS client arrive
  from 127.0.0.1, so "loopback only" in `bbs_server.cpp` is no longer a
  trust boundary by itself; permissions are. Worth a line in the xbbs skill.
- The daemon's serialized accept loop, long described as a limit, is exactly
  what makes a lease grant atomic without any extra lock.

- **Portal process doc** -- 2026-12-14 (owner: "document the conch process in the ai
  portal"): the process as it runs is in `AI_PORTAL.md`, section "The Conch". Drift fixed with
  it: the glossary and the Tier 1 seed still described the conch as `.git/index.lock` (its
  pre-AIF-195 meaning), and `Assert-GitReady`'s local lock messages said "conch" for a git
  lock file; they now say "git".

## References

- Golding, W. (1954). *Lord of the Flies*. Faber and Faber. (the conch)
- Gray, C., & Cheriton, D. (1989). Leases: An efficient fault-tolerant
  mechanism for distributed file cache consistency. *SOSP '89*.
- Burrows, M. (2006). The Chubby lock service for loosely-coupled distributed
  systems. *OSDI '06*.
- Apache ZooKeeper, "Recipes and Solutions: Locks" (zookeeper.apache.org).
- etcd documentation, leases and `etcdctl lock` (etcd.io).
- Kleppmann, M. (2016). How to do distributed locking (martin.kleppmann.com).
- Git LFS file locking (`git-lfs-lock(1)`, git-lfs.com).
- Perforce Helix Core, exclusive checkout filetype `+l` (perforce.com).
- In tree: `tools/git/Assert-GitReady.ps1`, `tools/coordination/session_coordinator.py`,
  `tools/coordination/worktree_owners.py`, `src/bbs/bbs_server.cpp`,
  `docs/maintenance/AI_SESSION_COORDINATION_PROTOCOL_V1.md`,
  `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`,
  `docs/maintenance/AIF120_LOCK_RECLAIM_V1.md`.
