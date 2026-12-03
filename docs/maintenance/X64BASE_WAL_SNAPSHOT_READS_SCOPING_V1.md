# x64base WAL snapshot reads -- measurement, design and scoping V1

Status: **design and scoping only, review-needed. No code changed.**
Rulings R-a to R-i: **decided 2026-12-03**, section 13.
Owner: `member.derald`. Author: `member.ai.claude` (Claude, project thread
"Scope WAL-based snapshot reads"). Date: 2026-12-02.
Baseline: `development` at `cd932536c`.
Lane: **none claimed.** `AIFgen.ps1` is device-side and the owner runs it.

Evidence tiers used below, per the Tier 1 seed: `source-evidenced` (read in
source, cited `file:line`), `planned` (this design), and nothing here is
`runtime-proven`. Nothing was built or run.

---

## 0. What this document is, and is not

The owner agreed on 2026-12-02 to scope MVCC-style snapshot reads as their own
design lane, using SQLite's WAL mode as the model: keep committed changes in a
write-ahead log, delay copying them into the DBF (the checkpoint) until the
oldest reader no longer needs the old version, and have readers consult a WAL
index before reading the DBF.

This document:

1. measures the write-ahead log the tree has today (section 1);
2. names what that measurement means for the design (section 2);
3. designs the WAL, its index, the checkpoint and reader-mark protocol, index
   and memo consistency, crash recovery, growth and starvation, legacy readers,
   and coexistence with the shared lock files just ruled for ODBC JOIN
   (sections 3 to 10);
4. stages the work with costs and a gold-or-platinum call (sections 11 and 12);
5. lists the rulings it needs (section 13) and what it does not claim (14).

It does **not** block AIF-177. The shared-lock-file ruling for ODBC/SQLsel JOIN
reads (2026-12-02, recorded in project memory; not yet in the repo docs) stands
and Codex implements it next. Snapshots replace it later, table by table.

---

## 1. Measurement: the WAL that exists today

### 1.1 What it is

The tree's "WAL" is the **table-buffer journal**, file `<table>.dbf.tbj`,
introduced by AIF-023 (`docs/maintenance/TABLE_BUFFER_WAL_DESIGN_2026-07-19.md`)
and hardened since by AIF-061 (design only), AIF-160 (group prepare), AIF-161
(durable sync) and AIF-169 (NULL token).

| Property | Today | Where |
| --- | --- | --- |
| Exists when | only under `TABLE BUFFER PERSISTENT` (mode `RamJournal`). Default `RamOnly` has no log at all. | `src/cli/table_state.cpp:248`, `src/cli/table_buffer.cpp:373` |
| Scope | **one log per transaction, private to one work area** | `table_state.cpp:570-600` |
| Path | `<table>.dbf.tbj`, beside the table; no owner in the name | `table_state.cpp:574`, `:874` |
| Created | at buffer-on, `fopen(path, "wb")` -- truncates | `table_state.cpp:578` |
| Granularity | **logical, field level**. One text line per buffered write: `I/U <key> <prio> <H/S> <field>:<hex> ...`, `D <key> <prio>` | `table_state.cpp:619-646` |
| Record identity | the line carries the **buffer key**, not an address. An insert's recno is minted at apply time inside the append fence (OI-043 rule A). | `table_state.cpp:1088-1139` |
| Markers | `C <count>` (solo commit) or `P <group> <n>` (group member, decided by the group log). Each is an fsync point. | `table_state.cpp:661-686`, `:717-766` |
| Format gate | header `TBJ1/2/3`; unknown version or record refuses and **keeps** the log | `table_state.cpp:359-436`, `:900-1013` |
| Memo | **not journaled.** No `M` record ships; an `M` in a log is refused as unknown. AIF-061 M1 is design-intended, not started. | `table_state.cpp:502-506`, `docs/maintenance/AI_MEMO_WAL_ATOMICITY_LANE_V1.md:3` |
| Index | **not journaled.** Maintained in-COMMIT only under `SET INDEXTXN ON`; otherwise CDX/LMDB runs its own runtime lifecycle and CNX/INX are rebuilt. | `src/cli/cmd_commit.cpp:788-812`, `:536-605` |
| Deleted | at `journal_note_commit`, after the DBF is applied and synced | `table_state.cpp:794-800` |

### 1.2 Lifecycle and apply path, in order

The commit path in `src/cli/cmd_commit.cpp`:

1. Phase 1: table fence for inserts, BEFORE triggers, all-or-nothing veto
   (`:658-765`).
2. Write-ahead marker: `journal_begin_commit` appends `C` and fsyncs
   (`table_state.cpp:661-686`). **This is the commit point.**
3. Apply: `apply_one_recno` per record, under a per-record lock, ends at
   `writeCurrent()` / `deleteCurrent()` (`cmd_commit.cpp:364-530`), which reach
   `io().flush()` at `src/xbase/dbf_file.cpp:483` -- the OS cache, no further.
4. Memo flush: `MemoManager::flush` (`cmd_commit.cpp:862-879`). No
   `durable_sync` exists anywhere under `src/memo` (git grep, 2026-12-02).
5. Index: legacy rebuild if needed; under INDEXTXN, `commitBulkWrite` then
   `saveIndex` (`cmd_commit.cpp:882-933`).
6. **DBF durable sync** (`cmd_commit.cpp:936-975`): `xbase::durable_sync` on the
   DBF only, gated on persistence. On failure the log is kept.
7. `journal_note_commit`: close and delete the log (`cmd_commit.cpp:977`).

Recovery (`recover_table_buffer_journal`, `table_state.cpp:859-1244`) runs from
`USE` (`src/cli/cmd_use.cpp:1098`). It reads the whole log, version-gates it,
refuses unknown records, consults the group log for a `P`, replays `I/U/D` in
append order, `durable_sync`s the DBF, keeps the log on any skip or sync
failure, and only then removes it.

### 1.3 The known finding is fixed

`FINDING_THE_WAL_DELETES_ITSELF_BEFORE_THE_APPLY_REACHES_THE_PLATTER`
(2026-09-10, baseline `6e7804088`) said neither the commit path nor the
recovery path synced the DBF before deleting the log. **Both sites now sync
first and keep the log on failure** -- AIF-161, `cmd_commit.cpp:936-975` and
`table_state.cpp:1191-1222`. Source-evidenced at `cd932536c`; not crash-tested
(no power-cut harness exists, as the finding also said).

One bound the fix states about itself, still open: a kept log is truncated by
the next transaction's buffer-on, because buffer-on opens with `"wb"`
(`cmd_commit.cpp:955-958`).

### 1.4 Two hazards found while measuring (source-evidenced, not run)

**H1. The log has no owner, and recovery does not ask whether its writer is
alive.** The path is `<table>.dbf.tbj` for every area and every process
(`table_state.cpp:574`). Buffer-on takes no lock (`cmd_commit.cpp:15`: "no OS
locking should occur during REPLACE/DELETE"). `USE` runs recovery on any log it
finds (`cmd_use.cpp:1098`) and discards a log with no marker
(`table_state.cpp:954-957`). So, reading the code:

- process B's `USE` of a table that process A is buffering with PERSISTENT can
  delete A's live, uncommitted log; and if A is between its `C` fsync and its
  own delete, B can replay A's committed records while A is applying them;
- two areas (or processes) with PERSISTENT buffering on one table truncate each
  other's log at buffer-on.

What actually happens differs by platform (POSIX unlinks an open file; the
Windows CRT usually refuses to delete one) and was not measured. The lock
substrate already has owner tokens and pid liveness (`src/xbase/xbase_locks.cpp:39-77`,
`:114-183`); the journal does not use them. This is AIF-023's to own, and a
precondition for anything shared (stage S0).

**H2. The memo store is not made durable on the commit path.** Step 6 syncs the
DBF only; step 4's memo flush reaches the OS. `include/xbase/durable.hpp` itself
says syncs must mirror write order, payload first. With no `M` record, a memo
object that a committed row names can be lost by a power cut after the log is
deleted. This is AIF-061's gap restated against today's code.

---

## 2. What the measurement means for this design

The existing journal is **not a SQLite-style WAL, and cannot be extended into
one by adding fields.** Four differences, each structural:

| SQLite WAL | x64base `.tbj` today |
| --- | --- |
| Shared by every connection to the database | Private to one area's transaction |
| Holds **committed** frames; is the data until checkpoint | Holds a **plan**; applied to the DBF immediately at commit, then deleted |
| Page images at fixed addresses | Field deltas keyed by a buffer key; inserts get an address only at apply |
| Covers every write | Covers only `TABLE BUFFER PERSISTENT` commits; direct `REPLACE`, `APPEND`, memo, index and header writes bypass it |

So the work is a **new log with a different job**, not a format bump. What the
tree already has that the new log reuses:

- the write-ahead ordering discipline and its proof history (AIF-023, AIF-161);
- the version-gate-before-the-bump rule and refuse-and-keep recovery;
- `xbase::durable_sync` (`include/xbase/durable.hpp`);
- the lock substrate: atomic sidecar create (`O_EXCL` / `CREATE_NEW`), owner
  tokens, pid liveness, stale reclaim (`xbase_locks.cpp:222-270`);
- the group decision log (AIF-160) for multi-table atomicity;
- a memo store that is **already append-only and versioned**
  (`FACT_WHY_MEMO_IS_THE_ONE_SPECIAL_CASE.md`: update appends a new object,
  erase is a tombstone). This is the single best piece of luck in the design:
  memo needs almost nothing to be snapshot-safe;
- LMDB under CDX, which has its own MVCC read transactions;
- **one record-read choke point**: `DbArea::gotoRec64` -> `readCurrent`
  (`dbf_file.cpp:329-344`, raw variant `:362`). An overlay can sit there.

And one property of today's journal that simplifies the transition: the
uncommitted lines in a `.tbj` are **always discarded** by recovery
(`table_state.cpp:954-957`). Persisting them buys nothing durable; the only
durable product of PERSISTENT mode is the committed transaction. In WAL mode
that is inherent, so PERSISTENT becomes implied and the private `.tbj` retires
for WAL-mode tables.

---

## 3. The design in one page (planned)

- **Opt-in per table, x64-native tables only** (section 9 says why). A header
  flag marks a table as WAL-mode; builds that do not understand the flag must
  refuse to open it (section 9.3).
- **One shared WAL per table**: `<table>.dbf.wal`, append-only, binary,
  record-image frames with a checksum chain (section 4).
- **Commit = append frames + commit frame + one fsync of the WAL.** The DBF is
  not touched at commit. Today's commit does two fsyncs (log, DBF); this does
  one.
- **Commit sequence number (CSN)**: every commit frame carries a CSN from one
  monotonic counter per data directory. A reader's snapshot is a CSN.
- **Readers register a mark** (their snapshot CSN) as a sidecar file, the same
  substrate as the shared lock files Codex is building (section 6).
- **Checkpoint** copies frames into the DBF only up to the oldest live mark,
  syncs the DBF, then advances a backfill point in the WAL header. When nothing
  is holding it back -- the common case -- checkpoint runs right after commit
  and the WAL stays near empty, which is today's behaviour reordered.
- **Readers** resolve a record through a per-process WAL index first (newest
  frame with CSN <= snapshot), then the DBF.
- **Index stays "latest"**; snapshot readers use it as a hint and correct for
  "records changed since my snapshot" (section 7.1).
- **Memo objects are immutable**; snapshot readers resolve the id their row
  version names; GC must respect the oldest mark (section 7.2).

---

## 4. The WAL file and the WAL index

### 4.1 Frame granularity: whole records, final addresses

**Record-image frames, not field deltas and not pages.** A DBF record is fixed
length, so a frame is `{frame header, full record bytes}`. Why:

- a reader needs the whole row version, and folding field deltas per read is
  the work SQLite avoids by logging images;
- pages are the wrong unit for a DBF (records straddle any page size, and VFP
  has no page concept);
- an image is idempotent to copy, which is what checkpoint and recovery need.

**Recnos are final.** Because the WAL is the commit itself rather than a plan
for one, an insert's recno is minted at commit, under the WAL append lock, as
`base record count + inserts already in the WAL`. The frame carries the real
address, so OI-043's "the key is not an address" problem does not arise for
WAL-mode tables. A delete is an image with the deleted flag set.

### 4.2 File layout

```
WAL header   magic "X64WAL", format version, table identity (path hash +
             DBF header fingerprint), record length, salt1, salt2,
             backfill CSN, backfill frame, header checksum
frame        recno (u64), CSN (u64), kind (image | commit), salt1, salt2,
             running checksum, payload (record image, or commit payload)
commit frame CSN, record count after commit, frame count in this commit,
             optional group key (stage S4), running checksum
```

- The **running checksum** covers every byte since the header, so a torn tail
  fails the chain and is ignored -- exactly SQLite's rule. No frame after the
  last valid commit frame is ever visible.
- The **salts** change on every WAL reset, so a stale reader can tell a reused
  offset from the frame it indexed.
- The DBF header fingerprint lets open detect a WAL that belongs to a different
  incarnation of the table (restored backup, `ZAP`, `PACK`) and refuse it.
- **Record count lives in the commit frame**, so a snapshot reader's
  `RECCOUNT()` is the count at its CSN, not the cached `_rec_count64` from open
  (`dbf_file.cpp:330`).

### 4.3 The WAL index: per process, rebuilt from the file

SQLite keeps a hash index in a shared-memory file (`-shm`) so connections do
not each re-read the WAL. **Recommended here: a private, per-process index,
built incrementally from the WAL file.** Each process keeps
`recno -> [(CSN, frame offset)...]` plus the highest valid offset it has read;
starting a snapshot reads only frames appended since. Pros and cons:

| | Per-process index (recommended) | Shared-memory index (SQLite) |
| --- | --- | --- |
| New primitive | none; files only | mmap / `CreateFileMapping`, cross-platform, WSL |
| Network shares (SMB) | works as well as the lock files do | SQLite documents WAL as unsupported on network filesystems |
| Cost per snapshot start | read new frames since last time; bounded by checkpoint | O(1) |
| Failure mode | a stale view of the tail = an older, still consistent snapshot (checksum chain) | a corrupt shared index corrupts every reader |

The WAL is kept small by eager checkpoint, so incremental reading is cheap. If
measurement later shows otherwise, a shared index can be added behind the same
interface without changing the file format.

### 4.4 Visibility rule

A record version is visible to a snapshot at CSN `S` when it is the newest
frame for that recno with `CSN <= S` in a **complete** commit (and, from S4, in
a decided group). If no such frame exists in the WAL, the DBF holds the version
-- guaranteed by the checkpoint invariant in 5.1.

---

## 5. Checkpoint and reader marks

### 5.1 The invariant

**Backfill CSN <= the oldest live reader mark.** The DBF never contains a
version newer than any active reader's snapshot. Then every reader's view is
`DBF + WAL frames in (backfill, S]`, and both halves are stable while it reads.

### 5.2 Reader marks (cross-process)

A reader mark is a sidecar file `<table>.dbf.rmark.<owner>`, created with the
same atomic create as a lock file and carrying the same key=value body
(`owner=`, `member=`, `pid=`, `host=`, timestamp) plus `csn=`.

Begin snapshot:

1. create the mark with `csn=pending` (atomic create; one per owner per table);
2. read the directory's published CSN -> `S`;
3. rewrite the mark with `csn=S`;
4. bring the private WAL index up to date.

**A `pending` mark blocks checkpoint progress entirely.** That closes the race
in which a checkpointer reads the marks between steps 2 and 3: while any mark
is pending, nothing is backfilled, so `S >= published >= backfill` holds.

End snapshot: delete the mark. A statement snapshot (one ODBC `SELECT` or JOIN)
holds its mark for the statement; a transaction snapshot (stage S4) for the
transaction.

For JOIN, the reader writes a mark on each table with **one** `S` read once, so
both tables are read at the same CSN.

### 5.3 Checkpoint

Run by any writer after commit (eager), by `CLOSE`, and by an explicit
`CHECKPOINT` command:

1. take the table's WAL write lock (the existing table lock is the natural
   candidate; it is already the commit-time fence);
2. list marks; reclaim dead ones (5.4); `limit = min(live marks)`, or the last
   commit if there are none; stop if any mark is `pending`;
3. copy frames with `backfill < CSN <= limit` into the DBF, newest image per
   recno, update the header record count;
4. **sync the DBF** (`durable_sync`), then write the new backfill point into the
   WAL header and sync the WAL -- contents first, then retire, the AIF-161 rule;
5. if backfill reached the end of the WAL and every live mark is >= that CSN,
   **reset** the WAL: rewrite the header with new salts, truncate.

A reader whose snapshot predates a reset reads frames it has indexed; on a salt
mismatch it falls back to the DBF, which is correct because those frames were
backfilled before the reset (`backfill >= S`). This is SQLite's mechanism.

### 5.4 Dead readers and leases

- **Same host:** a mark whose `pid` is dead is reclaimed, using the shipped
  liveness logic (`xbase_locks.cpp`, AIF-116's `pid_valid` rule: unreadable is
  unknown, not dead).
- **Other host:** pid liveness cannot be checked. Marks carry a lease; the
  reader refreshes the file's timestamp while it runs, and a mark older than
  the lease is reclaimed. The lease length is a ruling (R-d).

---

## 6. Coexistence with the shared lock files

The 2026-12-02 ruling: ODBC/SQLsel JOIN takes shared reader lock files
(`<table>.dbf.lock.r<owner>`), checked by writers at the writer choke point,
SQLite-SHARED style; a read-only connection may create lock sidecars.

**Snapshots replace them per table, not all at once:**

| Table | JOIN read protocol |
| --- | --- |
| WAL-mode table | reader **mark** (5.2). Writers do not check marks: readers never block writers and writers never block readers. |
| any other table (VFP-format, legacy, ramfs, SYS) | shared reader lock file, as ruled, permanently |
| JOIN mixing the two | each table uses its own protocol; consistency across them is the lock-file guarantee, which is the weaker of the two |

**Ask of Codex now, so nothing is thrown away:** keep the reader lock file body
key=value (as `lock_file_body` already is, `xbase_locks.cpp:197-220`) and put
the reader registration behind one helper. The mark is then the same file
shape with one more line, and the writer-side check is a branch on the table's
mode.

---

## 7. Index and memo consistency

### 7.1 Indexes: keep the index "latest", correct per snapshot

Two choices were weighed:

- **(a) index describes the DBF (updated at checkpoint).** Snapshot readers are
  simple, but the **writer's own process** would `SEEK` a CDX that is missing
  its committed rows whenever a reader holds the WAL. That breaks the CLI.
- **(b) index describes the latest commit (updated at commit, as today).**
  Writers are unchanged. **Recommended.**

Under (b), an ordered snapshot read at CSN `S`:

1. open an LMDB read transaction (a consistent index view);
2. compute `Changed(S)`: recnos with any frame whose `CSN > S` -- all such
   frames are still in the WAL, because backfill <= `S`; computed **after**
   step 1 so it is a superset of what the index has moved;
3. walk the index, skipping recnos in `Changed(S)`; every other recno's
   snapshot version equals its latest, so its key is right;
4. resolve `Changed(S)` rows to their snapshot versions (WAL or DBF), evaluate
   the key expression, sort in memory, and merge.

`Changed(S)` is bounded by the WAL size, which section 8 bounds. CNX and
INX/IDX are in-process structures; snapshot readers do not use them and either
scan-and-sort or refuse an ordered read (ruling R-h). A crash between WAL commit
and index update leaves a stale index, which is today's recoverable case
(`set_stale`, `BUILDLMDB`).

### 7.2 Memo: already versioned, three conditions

The DTX store never overwrites: an update appends a new object and erase is a
tombstone. A snapshot row names an object id, and that object stays readable.
What the design must add:

1. **Order and durability at commit.** Memo objects appended and **synced
   before** the WAL commit frame is synced (fixes H2 for WAL tables; payload
   first, as `durable.hpp` requires). An object no committed frame names is an
   orphan, which is harmless and is today's crash-safe direction.
2. **Reader refresh.** A process's memo store rebuilds its live index by scan
   on open (`memostore.cpp:558-605` per the FACT doc). A reader must extend it
   from its last known append offset when it starts a snapshot, or it cannot
   resolve ids minted by another process.
3. **GC and PACK respect the oldest mark.** `MEMO GC`, `PACK` and any future
   reclamation must not remove an object reachable from a version at or after
   the oldest live mark. Simplest rule: they require a full checkpoint and no
   marks (exclusive), as `PACK` already needs exclusivity.

Cross-process memo **writers** are a separate, already-recorded hazard (two
stores fork the id space; the guard is per process). Snapshot reads do not make
it worse, but S0 should not leave it open, because a shared WAL invites more
concurrent writers.

---

## 8. Crash recovery, growth and starvation

### 8.1 Crash recovery

On open of a WAL-mode table:

1. validate the WAL header (magic, version, table fingerprint); a mismatch
   refuses and keeps, per house rule;
2. walk frames along the checksum chain; the last valid commit frame is the
   end; everything after it is ignored (a torn commit is an uncommitted one);
3. reclaim dead marks;
4. nothing has to be replayed to be correct -- the WAL **is** the committed
   data. The next checkpoint backfills.

This replaces USE-time `.tbj` replay for WAL tables and removes H1 for them:
the shared WAL holds only committed frames, so there is no live private log to
mistake for a dead one.

### 8.2 Growth

The WAL grows only while a mark holds checkpoint back. Proposed policy, to be
ruled (R-c):

- **soft cap** (size or frame count): warn on commit, naming the oldest mark's
  owner, member and age;
- **hard cap**: the oldest snapshot is expired. Its next read fails with
  SQLSTATE `40001` ("snapshot too old"; Oracle's ORA-01555 is the industry
  analogue) and its mark is removed. Writers are never blocked. This matches
  ruling D2's meaning of `40001`: retryable.

### 8.3 Starvation

- **Checkpoint starvation** by a stream of overlapping readers: each new reader
  takes `S` = latest, so the oldest mark advances as old readers finish.
  Checkpoint can always backfill up to the oldest mark, so it progresses
  unless one reader is long-lived -- which 8.2 handles.
- **Reader starvation**: none. Readers never wait.
- **Writer starvation**: the WAL append lock is held only for frame append and
  commit, not for the transaction. Writers still serialize per table at commit,
  as they do today under the commit-time fence.

---

## 9. Legacy and VFP direct readers

### 9.1 What they see

Anything that reads DBF bytes without going through `gotoRec64`/`readCurrent`
sees **only checkpointed data**: VFP, Python `dbfread` in `tools/`, external
ODBC drivers for DBF, backup copies. With eager checkpoint that is today's
behaviour most of the time; while a snapshot reader holds the WAL, they lag.

### 9.2 Foreign writers are the real problem

A foreign writer (VFP) changing the DBF while the WAL holds frames for the
same records will have its change hidden from snapshot readers and then
**overwritten** at checkpoint. x64base's locks are sidecar files only (no
`LockFileEx` / `fcntl` byte-range locks in `xbase_locks.cpp`), so VFP does not
see them and x64base does not see VFP's. Concurrent VFP writing is therefore
unsafe **today**; WAL mode would make the consequence larger, not new.

### 9.3 Recommendation

- **WAL mode only for x64-native tables.** VFP-format tables (version byte
  `0x30`, which VFP 9 opens -- `AIF120_VFP_READS_X64BASE_OUTPUT_V1.md`) keep the
  shared lock files permanently. Whether VFP refuses the x64-native version
  byte was not measured.
- **A must-understand header flag.** An older x64base build that opens a
  WAL-mode table and reads or writes the DBF directly corrupts it silently. The
  house answer is the TBJ one: ship the refusal before the feature. If the x64
  header extension has no enforced must-understand bitmask today (not
  measured), S0 adds one and it ships a release ahead of S2.
- **`CHECKPOINT TRUNCATE` and `SET WAL OFF`** for hand-off to legacy tools:
  full checkpoint, require no marks, clear the flag.
- **Inventory the bypass sites inside the tree.** Every command that reads or
  writes DBF bytes outside `gotoRec64`/`readCurrent`/`writeCurrent` (PACK, ZAP,
  TURBOPACK, COPY, REINDEX, BUILDLMDB, workspace save/load, Python tools) must
  either go through the overlay or force a full checkpoint first. The count is
  a measurement for S0; it was not taken here.

---

## 10. Writers under snapshots

Stage S3 gives **read-only** snapshots. Writers keep today's semantics: they
read and write the latest version, and conflicts are arbitrated by record
locks. A writer that reads inside a snapshot and then writes can lose an update
committed after its snapshot (classic snapshot-isolation write skew is a
further step). Making writers snapshot-isolated means first-committer-wins at
commit: refuse with `40001` if any written recno has a frame newer than the
writer's snapshot. That is a behaviour change for every buffered commit and is
ruling R-e, not a default.

D3 (a SELECT inside an open SQL transaction sees that transaction's own staged
rows) composes cleanly: the staged buffer overlays the snapshot, exactly as it
overlays the DBF today.

---

## 11. Staged plan with costs

Costs are rough, in focused agent sessions with owner review, and assume the
current tree. Confidence is low until S0's measurements exist.

| Stage | What | Delivers alone | Cost |
| --- | --- | --- | --- |
| **S0 Preconditions** | Fix H1 (owner token in `.tbj` header, liveness check before recovery touches a log, refuse buffer-on over a live log). Fix H2 (memo `durable_sync` before DBF sync, AIF-061 M1 or a sync-only step). Must-understand header flag (if absent). Inventory DBF bypass sites. Cross-process memo writer guard decision. | Safer table buffer for everyone, independent of snapshots | M: 3-5 |
| **S1 Shared lock files** | Already ruled; Codex (AIF-177). One asked change: reader registration behind one helper, key=value body (section 6). | ODBC JOIN works | in AIF-177 |
| **S2 WAL writer** | `.wal` format and writer, CSN counter, commit = WAL fsync, eager checkpoint, in-process overlay at `gotoRec64`/`readCurrent`, crash recovery by WAL scan, `SET WAL ON/OFF`, `CHECKPOINT`. No foreign readers yet. Regression arms: torn tail, reset, fingerprint mismatch, crash between commit and checkpoint. | WAL tables commit with one fsync instead of two; `.tbj` retired for them | L: 6-10 |
| **S3 Reader marks** | Mark files, pending rule, leases, dead-mark reclaim, checkpoint limited by marks, SQLsel/ODBC statement snapshots, JOIN at one CSN, growth caps and snapshot-too-old. Multi-process harness (AIF-150's G6 at `src/tests/test_lock_protocol.cpp:371` is the existing pattern). | **Readers never block writers** on WAL tables; shared lock files retire there | L: 6-10 |
| **S4 Cross-table** | Group commit (AIF-160) publishes one CSN for all members, so a snapshot sees all or none of a multi-table commit; transaction-scoped snapshots (`BEGIN ... COMMIT` reads). | Consistent multi-table transactions for readers | M: 3-5 |
| **S5 Writer isolation** | First-committer-wins, `40001` on conflict (ruling R-e). | Snapshot isolation for writers | M: 3-6 |
| **S6 Snapshot everywhere** | Ordered snapshot reads through CDX with the `Changed(S)` merge (7.1); every CLI navigation path (`SEEK`, `SKIP`, `SET ORDER`, relations, browsers) snapshot-aware; memo reader refresh across the whole CLI. | Snapshots outside SQLsel/ODBC | XL: 10-20+ |

Ordering notes:

- S0 has value on its own and should happen whether or not snapshots proceed.
- The CSN goes into the frame format in **S2**, even though S3 is the first
  reader of it, so the format does not need a second bump.
- S3 can deliver unordered and full-scan snapshot reads first; ordered reads
  through CDX can follow inside S3 or move to S6.

---

## 12. Gold or platinum

Applying the owner's rule (gold standard unless it costs platinum; if
platinum, pros and cons before deciding):

- **S0 is gold, unconditionally.** It is industry-standard durability hygiene
  and fixes defects that exist today.
- **S2 + S3 are gold.** SQLite WAL with reader marks is the professional
  practice for an embedded, file-based engine, and its cost here is bounded by
  two facts: one record-read choke point, and eager checkpoint keeping the WAL
  empty in the common case. Scoped to x64-native tables and SQLsel/ODBC
  readers.
- **S4 is gold if multi-table transactions are used by ODBC clients**, which
  ruling D3 implies. Its marginal cost is small because the CSN arrives in S2
  and the group log exists.
- **S5 is a ruling, not a cost question.** Cheap to build, but it changes
  commit outcomes for every writer.
- **S6 is platinum.** Making every CLI read path snapshot-aware touches a large
  surface (navigation, relations, browsers, scripts) for a benefit the
  interactive single-user CLI rarely needs.

**Pros of stopping at S4:** readers never block writers for ODBC and SQLsel,
which is the driver; one fsync per commit instead of two; consistent JOINs;
shared lock files remain only where VFP interchange needs them.
**Cons:** two read protocols in the tree for good (marks and lock files); CLI
navigation stays read-latest; WAL mode excludes VFP-format tables; a bypass
inventory has to be kept current, or a new command can read stale DBF bytes.

**Recommendation: proceed S0 now; S2-S4 as the gold lane after AIF-177 lands
S1; hold S5 for a ruling; park S6.**

---

## 13. Rulings -- DECIDED 2026-12-03 (owner, decision cards)

All nine were put to the owner on 2026-12-03 (UTC 00:45-00:53; 2026-12-02
evening PT) as decision cards in the project thread, each with options,
consequences and a recommendation. The owner's answers:

| Id | Question | Ruling | Recommended was |
| --- | --- | --- | --- |
| R-a | Which tables can be WAL-mode? | **x64-native tables only, opt-in per table.** VFP-format tables keep shared lock files permanently. | same |
| R-b | Reader-mark and WAL-index substrate | **Marker files + per-process WAL index.** No shared memory in v1. | same |
| R-c | WAL hard cap behaviour | **Expire the oldest snapshot with SQLSTATE `40001`.** Writers are never blocked. | same |
| R-d | Lease for marks from another host | **5 minutes, refreshed while the reader runs.** Same-host marks use pid liveness. | same |
| R-e | Writer snapshot isolation (S5) | **Deferred.** Read-only snapshots first. | same |
| R-f | CSN scope | **The counter lives beside the data, one per data directory, so WAL mode works on network shares.** See 13.1. | per data directory |
| R-g | Must-understand header flag | **Yes; the gate ships a release before WAL mode.** | same |
| R-h | Ordered snapshot read on CNX/INX | **Scan and sort, with a warning.** | same |
| R-i | Where H1/H2 fixes live | **One new stage-0 lane** for H1, H2, the header flag and the bypass inventory. Number to be allocated by the owner (`AIFgen.ps1`). | same |

### 13.1 R-f, recorded with its history

The card answer was "one per machine". The thread then raised the case it does
not cover: a table on a network share written from two machines would get two
independent counters, so no reader could order their commits. The owner
answered in words: **"i want to support networks."** That selects the counter
beside the data on the share -- per data directory in practice -- and
supersedes the card pick. Consequences:

- WAL mode is **in scope on network shares**, not excluded from them.
- The SMB behaviour the design relies on -- atomic exclusive create for marker
  files, append visibility of WAL frames across clients, `durable_sync` on a
  remote file -- is **unmeasured** (section 14) and becomes an explicit S3
  proof obligation, on a real share, before S3 can close.
- R-d's lease is what makes remote-host readers reclaimable; with network
  support it is load-bearing, not an edge case.

### 13.2 Users and roles (owner note, 2026-12-03)

The owner pointed out that x64base already has users and roles (the BBS
identity catalog, `SYSUSER.CRED`) for the WAL design to use where it helps.
Three uses, all `planned`:

1. **Attribution.** Reader marks already carry `member=` (the lock-file body,
   `xbase_locks.cpp:197-220`). With a signed-in identity there, the soft-cap
   warning and `CHECKPOINT` diagnostics name the member holding the WAL back,
   and since when -- not only a pid.
2. **Mode changes are role-gated.** `SET WAL ON/OFF` on a table and
   `CHECKPOINT TRUNCATE` (the hand-off to legacy tools) require a role.
3. **Expiring someone else's snapshot by hand is role-gated.** The automatic
   expiry at the hard cap (R-c) still applies to everyone and needs no role.

Roles do **not** answer R-f: commit ordering across machines is a question of
where the counter lives, not of who commits. Which roles exist and how they
are named is the identity lane's, not this document's; S2/S3 consume them.

---

## 14. NOT CLAIMED

- **Nothing is runtime-proven.** No build, no run, no harness.
- **H1 is not reproduced.** It is read from source; the actual effect differs by
  platform and was not measured.
- **H2's loss window is not demonstrated**; no power-cut harness exists.
- **Not measured:** whether the x64 header has an enforced must-understand
  field; whether VFP refuses the x64-native version byte; the number of DBF
  bypass sites; whether SMB client caching preserves the append and atomic
  create semantics the marks rely on; the per-process WAL-index cost at
  realistic sizes.
- **Costs are estimates**, not measurements.
- **The shared-lock-file ruling is cited from project memory**; it is not yet
  written into `X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` or
  `X64BASE_ODBC_PDLC_V1.md` as of `cd932536c` (grep for "lock.r" and "shared
  lock" found nothing in either). Codex's shared reader locks (D6) have
  since been committed as `ac02c2804`; not re-read for this revision.

## GOOD NEIGHBOR

- WHAT CHANGED: one new document, this file. No source, data, or other
  document touched.
- WHOSE AREA: design for the owner. H1 sits in AIF-023's area, H2 in AIF-061's;
  both are named here for their owners and not fixed.
- AUTHORIZATION: owner, 2026-12-02, "yes" to scoping MVCC-style snapshot reads
  as their own design lane, design and scoping only.
- VERIFY / UNDO: read the cited lines at `cd932536c`; delete this file to undo.
