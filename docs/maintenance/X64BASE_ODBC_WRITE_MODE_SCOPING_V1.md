# x64base ODBC write mode -- scoping and rulings V1 (AIF-177)

Status: **design and scoping only, review-needed. No code changed.**
Rulings OW1-OW13: section 3. **OW1, OW2, OW4, OW5, OW7, OW10 and OW13 ruled by the
owner 2026-12-04 PT** (five decision cards, each the recommended option, and OW7
in the project thread). OW3, OW6, OW8, OW9, OW11 and OW12 are recommendations
that stand unless the owner objects.
Owner: `member.derald`. Author: `member.ai.claude` (project thread "Scope ODBC
write mode"). Date: 2026-12-04 (PT).
Baseline: `development` at `7b4dcb6d2`, working tree on Grimwood as of this date.
Lane: AIF-177 (steward `member.ai.codex`). Builder: Codex.
Read with: `X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` (rulings D1-D7, sections
5.2, 5.5, 6, 12), `X64BASE_WAL_SNAPSHOT_READS_SCOPING_V1.md` (AIF-178, rulings
R-a..R-i), `X64BASE_WAL_S0_AIF178_CLOSEOUT_V1.md`, `X64BASE_ODBC_PDLC_V1.md`.

## How to read the marks

- **[V]** verified by reading the cited `file:line` at the baseline.
- **[I]** inferred from verified lines; not run.
- **[DOC]** stated by a tree document, not re-checked in source.
- **[RULED]** an existing owner ruling (D1-D7, R-a..R-i, W-a..W-g).
- **[REC]** a recommendation of this document.

Nothing here was compiled or run. Line numbers drift; re-anchor before citing.

---

## 0. Summary

ODBC write mode means a client (a .NET program, Access, DBeaver, a script)
sends `INSERT`, `UPDATE` and `DELETE` through the driver, in autocommit or in a
manual-commit transaction, and the change lands in an x64base table with the
same guarantees the CLI's SQLsel DML has today: write-ahead journal, one group
decision for a multi-table transaction, no silent truncation, NULL only where a
field is declared NULL.

Owner framing (2026-12-04): **the ODBC driver must carry most of the CLI's
engine functionality, without the bells and whistles.** Indexing, the table
buffer, the journal, group commit and locking are engine, not bells.

The SQL side already exists. The problem is where it lives: the whole DML path
(SQLsel INSERT/UPDATE/DELETE, the table buffer, group commit, the journal) is
compiled only into the CLI and keeps its state per process. The driver compiles
none of it. So most of the work is extraction, not new SQL.

The shape recommended here:

1. **One DML implementation, per-connection state** (OW1). Extract the DML core
   from the CLI the way ODBC-008 extracted SELECT. Each ODBC connection owns its
   transaction, its buffers and its lock owner (OW3). The CLI keeps one default
   context and its transcripts stay byte-identical.
2. **Write access is opt-in per connection** for the first release (OW2).
3. **x64 tables only** (OW10). dBASE/FoxPro/VFP tables stay read-only over ODBC.
4. **Readers keep working while a writer stages** (OW4). The writer's table lock
   becomes a write-intent lock; readers are shut out only for the short
   prepare-apply window at commit. No reader ever sees a half-applied commit.
5. **ODBC transaction semantics follow the ODBC/SQL standard** where the CLI
   differs: a failed commit is rolled back and reported (OW5); a failed statement
   undoes only itself (OW6).
6. **Never a silent wrong index or memo.** The driver builds with indexing on and
   LMDB off: a disk `.cdx` falls back to native CDX-V64 sorted indexing, as in a
   vRAM workspace, and every index of a written table is brought up to date
   inside the commit (OW7, owner ruling). LMDB is turned on later. Memo columns
   are refused in the first slice, then written copy-on-write (OW8).
7. **Network shares wait for host-aware lock reclamation** (OW12, AIF-178 F-4).

Section 15 orders the work into fourteen steps; section 14 is the proof plan.

---

## 1. Starting point (measured)

| # | Fact | Evidence |
| --- | --- | --- |
| F1 | The DML path is compiled only for the CLI. Everything from `SqlEnlistment` to the BEGIN/COMMIT/ROLLBACK dispatch sits inside `#ifndef SQLSEL_CORE_ONLY`; the driver's `sqlsel_native` library is built with `SQLSEL_CORE_ONLY=1`. The driver's `Session` says "No mutations are exposed". | `src/cli/sqlsel_statement.cpp:4324`, `:5362-5404`; `bindings/odbc/CMakeLists.txt` (`target_compile_definitions(sqlsel_native PRIVATE SQLSEL_CORE_ONLY=1)`); `bindings/odbc/include/session.hpp` [V] |
| F2 | The driver declares itself read-only: `SQL_ATTR_ACCESS_MODE` accepts only `SQL_MODE_READ_ONLY`; `SQL_ATTR_AUTOCOMMIT` other than ON is HYC00 "Transactions are unsupported"; `SQL_TXN_CAPABLE` is `SQL_TC_NONE`; `SQL_DATA_SOURCE_READ_ONLY` is `Y`; preparation is SELECT-only. | `bindings/odbc/src/driver.cpp:469-474`, `:584`, `:598`, `:1554` [V] |
| F3 | Process-global state: one `static SqlTransactionState` per process; table-buffer state keyed by work-area slot; one lock owner per process ("singleton per process"). The owner-aware lock API already exists: `try_lock_table(area, Owner)`, `try_lock_record(area, recno, Owner)`, `new_owner()`. | `sqlsel_statement.cpp:4335-4382`; hand-off s7; `include/xbase_locks.hpp:48-49`, `:94`, `:125`, `:138` [V] |
| F4 | A table enlists lazily on its first DML statement and takes a non-blocking table lock then, held to COMMIT/ROLLBACK. Locks never wait; opposite acquisition orders give a refusal, not a deadlock. | `sqlsel_statement.cpp:4537-4605` (lock at `:4574`), comment `:4357-4374` [V] |
| F5 | D6 reader files: JOIN readers are refused while a foreign table lock exists, and writers are refused while a foreign reader exists. Single-table SELECT takes no lock. **Changed in WM-6** (s15.1): a write-intent lock admits readers, and single-table SELECT takes a lease. | hand-off s10 D6 [RULED]; `include/xbase_locks.hpp:98-100` [V] |
| F6 | The commit applies record by record. An unlocked single-table reader can therefore see part of a multi-row commit. **Fixed in WM-6** for SQL transactions (s15.1). | `src/cli/cmd_commit.cpp:363-530` (per-record apply) [V]; the torn read itself [I, not measured] |
| F7 | The driver is built with indexes OFF. COMMIT maintains CDX/LMDB per record only under `SET INDEXTXN ON` (default OFF). Otherwise it marks the area stale and rebuilds CNX/INX for the **active order only**. The stale mark lives in process memory. | `bindings/odbc/CMakeLists.txt:9-10`; `cmd_commit.cpp:17-24`, `:156-160`, `:431-492`, `:537-600`; `include/cli/table_state.hpp:171-205` [V] |
| F7a | The pieces for an LMDB-free index build exist. `DOTTALK_INDEX_MODE=LEGACY` builds `xindex` without LMDB. The native CDX-V64 backend (`CdxNativeBackend`) serves a `.cdx` with no LMDB, but only a `.cdx` under a mounted ramfs root is routed to it; a disk `.cdx` always goes to the LMDB `CdxBackend` and fails without an LMDB env. Native CDX does not maintain incrementally: `upsert`/`erase` only set `stale_` ("batch-family contract"), and `rebuild()` rewrites the container. CNX has realtime maintenance (XIDX-TXN-02 M1). The index manager already reports a false-to-true `wasStale()` transition across an apply as "not maintained". | `CMakeLists.txt:220-245`; `src/xindex/index_manager.cpp:111-125` (ramfs route), `:200-230` (disk route, LMDB env gate), `:700-708`; `src/xindex/cdx_native_backend.cpp:381-420`, `:523-537`; knowledge `FACT_CDX_FALLS_BACK_TO_CNX_MODE_IN_A_VDISK`; `SESSION_CLOSEOUT_CNX_REALTIME_INDEX_MAINTENANCE_2026-07-31.md` [V] |
| F8 | SQLsel refuses memo-field DML "until the memo store joins the DBF WAL atomicity boundary". AIF-061 (memo/WAL atomicity) is design-intended, not started. AIF-178 M2 syncs the memo before the DBF. Non-x64 memo writes are refused everywhere. | `sqlsel_statement.cpp:4762-4763`; `docs/maintenance/AI_MEMO_WAL_ATOMICITY_LANE_V1.md:3`; AIF-178 closeout; commit `b82238c60` [V] |
| F9 | NULL: stored only in a field declared NULL, otherwise refused naming the field. An INSERT that omits a nullable column stores NULL (R2); a non-nullable omitted column stays blank. | `sqlsel_statement.cpp:4736-4770`, `:5085-5094` [V] |
| F10 | A statement that fails **validation** leaves an explicit transaction open. A statement that fails **while staging** (capacity, buffer, journal) rolls back the whole transaction, explicit or not. Journal lines are appended per staged change, so a half-staged statement has already written lines to the `.tbj`. | `sqlsel_statement.cpp:5097-5106` (INSERT; UPDATE `:5222-5230`, DELETE `:5288-5296`), `:4812-4860` (`journal_note_change` at `:4849`) [V] |
| F11 | A failed autocommit is held open and further DML is refused until SQL COMMIT/ROLLBACK (the 2026-12-02 fix). | `sqlsel_statement.cpp:4942-4967`, `:4976-4979`; hand-off s5.2 [V] |
| F12 | The 5.5 journal refusal categories are not built: no category type exists, and enlistment still reports the generic "could not open the table-buffer write-ahead journal". | `sqlsel_statement.cpp:4596-4603`; no `JournalOpenRefusal` in `include/` or `table_state.cpp` [V absence] |
| F13 | D3 is not built: SELECT still reads committed truth inside a transaction. **Fixed in WM-5** (s15.1). | `sqlsel_statement.cpp:3664` (`opts.overlay_table_buffer = false`) [V] |
| F14 | Journal recovery runs on CLI `USE` only. The driver's session never calls it, so an ODBC reader opening a table whose decided transaction was not yet applied (crash after the decision row) reads the pre-commit rows and is not told. | `src/cli/cmd_use.cpp:1112`; no call in `bindings/odbc` [V absence; consequence I] |
| F15 | The stale-lock rule reclaims by pid liveness and records the host without comparing it, so two machines on one share could reclaim each other's live locks (AIF-178 F-4). | `src/xbase/xbase_locks.cpp:405`, `:442`; host written at `:47-67` [V] |
| F16 | Durability under the SQL path: enlistment selects `RamJournal`, so a commit writes and syncs the redo log, writes the group decision row, applies, then syncs the DBF before the log is deleted. | `sqlsel_statement.cpp:4590-4595`; `cmd_commit.cpp:78-86` [V] |
| F17 | Parameter markers render as safe literals; preparation and execution are SELECT-only. | hand-off s12.8; `driver.cpp:1554` [V] |

---

## 2. The central choice: where ODBC DML runs (OW1)

ODBC clients expect independent connections, possibly on different threads, in
one process (Excel, a .NET service, a linked server). F3 makes that impossible
today: two connections in one process would share one transaction, and because
they share one lock owner each would "borrow" the other's table lock (hand-off
s7). The only thing that currently stops two connections buffering one table is
the journal's R1 check, by accident.

| Option | What it means | Cost | Verdict |
| --- | --- | --- | --- |
| **A. Extract a per-connection DML core** | A `DmlContext` (or the hand-off's `sqlsel::Session`) owns the transaction state, the enlisted areas, their buffers and journals, the lock `Owner` and a diagnostics sink. `commit_group`, the table buffer and the journal take the context and the area, not a slot and a process global. The CLI holds one default context. The driver holds one per connection. | L (the biggest step here; WM-3) | **Recommended (gold).** One implementation, the CLI suites stay the net, connections are truly independent, and AIF-178's WAL work later plugs into the same seam. |
| B. Embed the CLI engine in the driver, one writer per process | Link the shell engine; DML from any connection is serialized through it; a second connection that writes while another holds a transaction is refused. | M | Not recommended. It ships sooner, but the restriction is invisible to clients (two pooled connections in one .NET app collide), stdout and global settings come along, and the extraction has to happen later anyway. |
| C. Out-of-process server | The driver forwards DML to a long-running x64base process. | XL | Parked. This changes the product from a file-based driver into a client/server one. |

**OW1 RULED (owner, decision card, 2026-12-04 PT): option A.** It is also the owner's framing: the
driver carries most of the CLI engine, minus the bells and whistles (shell
verbs, help, browsers, LabTalk, reports). Option A is how that engine gets
into the driver once, not twice.

---

## 3. Rulings

| # | Topic | Proposal | How decided |
| --- | --- | --- | --- |
| OW1 | Architecture | Extract the DML core with per-connection state (section 2). | **RULED** (owner, card, 2026-12-04 PT): option A |
| OW2 | Write access | Off by default. The connection string opts in (`ACCESS=READWRITE`). DML on a read-only connection gets `25006`. (Section 4.1.) | **RULED** (owner, card, 2026-12-04 PT): opt-in, default read-only |
| OW3 | Lock owner, granularity | Each ODBC connection is its own lock owner (`new_owner()`). Writers stay **table-level**; record-level writer concurrency is parked (section 5.3). | REC |
| OW4 | Readers vs writer | A write-intent lock at enlistment, with readers allowed. Commit-time exclusivity with a "pending" flag. Single-table SELECT also takes the D6 reader file. (Section 5.2.) | **RULED** (owner, card, 2026-12-04 PT): option A |
| OW5 | Failed commit over ODBC | Roll back and report. A `40001` always means the whole transaction was rolled back. The CLI keeps its hold-open rule. (Section 4.3.) | **RULED** (owner, card, 2026-12-04 PT): option A |
| OW6 | Failed statement in a transaction | Statement-level atomicity: the failing statement leaves no trace and the transaction continues. (Section 4.4.) | REC |
| OW7 | Indexes | Driver builds with indexing ON and LMDB OFF. **Refined 2026-12-04 ("gold", option A, s7.0):** an x64 table without LMDB writes through the CNX fallback, and CNX updates **every** tag per record (CNX learns to maintain non-active tags); INX keeps its re-sort at commit; native CDX-V64 rebuild-at-commit stays only where a `.cdx` is opened directly. Every index of a written table is up to date before the commit releases the table. LMDB is turned on later, when the rest is smooth. Never silently stale. (Section 7.) | **RULED** (owner, 2026-12-04; refined same day) |
| OW8 | Memo | First slice refuses memo-column writes (`0A000`). Then measure the x64 memo store and write memos copy-on-write if it never overwrites in place; otherwise wait for AIF-061. (Section 8.) | REC |
| OW9 | NULL vs blank | Same rules as SQLsel DML. With the D1 blank-as-NULL opt-in on, a NULL written to a non-nullable D or L field stores blank, so a read-modify-write round-trips. (Section 9.) | REC |
| OW10 | Writable formats | x64 tables only. dBASE / FoxPro 2.6 / VFP tables are read-only over ODBC: `0A000`. (Section 11.) | **RULED** (owner, card, 2026-12-04 PT): option A |
| OW11 | Transaction-control text | `BEGIN` / `COMMIT` / `ROLLBACK` sent as SQL text are refused `0A000`; use `SQLEndTran` and `SQL_ATTR_AUTOCOMMIT`. (Section 4.2.) | REC |
| OW12 | Network shares | Writes are refused when the data root is on a remote drive or UNC path, until AIF-178 F-4 (host-aware stale rule) is fixed and SMB behaviour is measured. (Section 5.5.) | REC; **LIFTED in WM-12** (2026-12-05): F-4 fixed, SMB measured on a loopback share, two-machine run owner-reported correct 2026-12-06 (logs not kept) |
| OW13 | Versioned field edits in the table buffer | The buffer already has a versioned mode (`TABLE BUFFER HISTORY ON`). Make it sound (a 64-bit write sequence instead of the 1..255 wrap, a statement mark per write), then use it for OW6 savepoints. Last-edit-wins stays the default and stays enough for indexes. (Section 4.5.) | **RULED** (owner, project thread, 2026-12-04 PT): option B |

Existing rulings this design depends on, unchanged: D2 (refused lock = `40001`),
D3 (SELECT inside a transaction sees its own staged rows), D4 (UPDATE/DELETE
without WHERE = `0A000`), hand-off s5.5 (R1/R2 = `40001`, R3/R4 = `HY000`), D6
(shared reader lock files; a read-only connection may create lock sidecars), D1
(blank date/logical opt-in), R-a..R-i (WAL), W-a..W-g (VFP memo writer, AIF-180).

---

## 4. Connection, autocommit and manual commit

### 4.1 Access mode (OW2)

- New connection-string key `ACCESS=READONLY|READWRITE`, default `READONLY` for
  the first write release. A DSN can carry it.
- `SQL_ATTR_ACCESS_MODE`: `SQL_MODE_READ_ONLY` is always accepted (a client may
  tighten). `SQL_MODE_READ_WRITE` is accepted only when the connection string
  allowed it; otherwise `01S02`, substituted with read-only.
- DML, or a manual-commit transaction that reaches DML, on a read-only
  connection: `25006` (read-only SQL transaction). Nothing is locked or staged.
- `SQL_DATA_SOURCE_READ_ONLY` answers per connection.
- Why opt-in [REC]: the driver is already registered for Excel and Power Query
  as read-only, and a data folder on Grimwood holds working tables. Opt-in means
  no existing registration silently becomes a writer. Flip the default after a
  release of soak if the owner wants ODBC's normal read-write default.
- Rejected for now: gating writes on x64base member identity (UID/PWD checked
  against SYSUSER.CRED). File permissions are the gate, as for every file-based
  ODBC driver. Identity-gated writes can be a later lane (`identity-security`).

### 4.2 Mapping onto SQLsel transactions

| ODBC | SQLsel / core behaviour |
| --- | --- |
| `SQL_AUTOCOMMIT_ON` (default) | Each DML statement opens an implicit scope, enlists, stages, commits at statement end (`prepare_dml_table` / `finish_dml_statement`, F11). SELECT reads committed truth. |
| `SQLSetConnectAttr(SQL_ATTR_AUTOCOMMIT, OFF)` | Turns on manual mode. No transaction starts yet; the first DML statement begins one in the connection's context (`begin_dml_scope(true)` semantics, without the process-global `SET MODE SQL` gate; hand-off s5.1 [REC]). SELECTs before the first DML read committed truth. |
| DML in manual mode | Enlists the table on first touch (lock per OW4), stages, journals. `SQLRowCount` = rows staged by that statement. |
| SELECT in manual mode, after DML | D3: overlays this connection's staged rows (WM-5). |
| `SQLEndTran(SQL_COMMIT)` | `commit_sql_transaction` on the context. Success: `SQL_SUCCESS`. Decided but a member's apply did not finish: `SQL_SUCCESS_WITH_INFO` `01000` (the transaction happened; hand-off s5.2). Not decided: rolled back per OW5, `SQL_ERROR`. |
| `SQLEndTran(SQL_ROLLBACK)` | `rollback_sql_transaction` on the context (section 10). |
| `SQLEndTran` with no open transaction | `SQL_SUCCESS`, a no-op (ODBC spec). |
| Autocommit OFF -> ON with a transaction open | Commits it (ODBC spec); a failure follows OW5 and `SQLSetConnectAttr` returns the error. |
| `SQLDisconnect` with a transaction open | `25000`; the connection stays connected (ODBC spec). |
| `SQLFreeHandle` / process exit / crash with a transaction open | Rolled back; presumed abort for any prepare without a decision row. |
| `SQL_ATTR_TXN_ISOLATION` | Only `SQL_TXN_READ_COMMITTED`. A `READ_UNCOMMITTED` request is substituted (`01S02`); `REPEATABLE_READ` / `SERIALIZABLE` are `HYC00`. |
| SQL text `BEGIN` / `COMMIT` / `ROLLBACK` (OW11) | `0A000` "use SQLEndTran or SQL_ATTR_AUTOCOMMIT". Accepting the text would let the server state and the Driver Manager's idea of the transaction disagree. |

The CLI is unchanged: `BEGIN` still requires `SET MODE SQL` there.

### 4.3 A failed commit (OW5)

The CLI rule (F11) holds a failed autocommit open, because a refused commit
must never throw away work the user typed. Over ODBC that rule turns into a
trap. A client in autocommit mode never calls `SQLEndTran`, so it would meet
refusals on every later statement for a transaction it never opened. And
`40001` by definition (SQL class 40, "transaction rollback") tells the client
the transaction **was rolled back** and should be retried from the start.
Every ODBC client library and ORM retry loop is written to that meaning.

| Option | Behaviour | Verdict |
| --- | --- | --- |
| **A. Roll back and report** | A commit that reaches no decision (lock/reader contention, journal refusal, I/O) is rolled back through `rollback_sql_transaction`. `SQL_ERROR` with `40001` (retryable: contention, R1/R2) or `HY000` (not retryable: R3/R4, I/O; message says the transaction was rolled back). A refused enlistment lock in a manual transaction (D2) also rolls the whole transaction back, so `40001` keeps one meaning. Nothing is lost that the client does not still hold: it has its statements. | **Recommended (gold, ODBC standard).** |
| B. Hold open (CLI parity) | Failed commit leaves the transaction open; further DML is `25000` until `SQLEndTran`. | Not recommended: it contradicts `40001`'s meaning and strands autocommit clients. |

The policy is a property of the context (`on_commit_failure = RollBack | Hold`).
ODBC contexts choose RollBack, and the CLI keeps Hold. Its specs do not change.

### 4.4 A failed statement inside a transaction (OW6)

Standard SQL: a statement that fails has no effect, and the transaction goes
on. Today a staging failure kills the whole transaction (F10). For ODBC that is
both non-standard and surprising: a client that catches `22001` on its 40th
INSERT and fixes the value finds its 39 earlier rows gone.

[REC] **Statement savepoint in the core**: before a DML statement stages, record
each enlisted member's buffer state and journal length. On any failure in that
statement (validation, capacity, buffer, journal note), restore the buffer to
the mark and **truncate the journal back to the recorded length**. Truncation is
required, not tidiness: recovery replays every line under a decision. Then
report the statement's error. The transaction continues. Exception: a failure
that rolled the transaction back by OW5 (a `40001` enlistment refusal) is not a
statement failure.

The CLI gets the same behaviour through the same core [REC]. It is the better
rule there too. If any SQLSEL spec grades the old whole-transaction rollback
text, the step must say so and update the spec with the owner's agreement.

**Added 2026-12-25 PT (owner, card "Refuse the save").** The statement rule
stands, but a SCRIPT cannot catch the error as the client above does, and saved
half a payment. In a script the CLI's COMMIT now refuses and rolls back after a
failed line (`SET TXNABORT`, default ON). The prompt and the drivers keep this
section's rule. `docs/manuals/user/sqlsel.md` section 9.

Capacity (`TableBuffer::kMaxChanges`, `sqlsel_statement.cpp:4836`) becomes a
statement failure: `HY000` "transaction would exceed N buffered changes for
<table>; commit and continue in a new transaction", with the transaction intact.

### 4.5 Versioned field edits in the table buffer (OW13, ruled option B 2026-12-04)

Owner, 2026-12-04: "each change of each field can be 'versioned too' in the
buffer, right now it's last edit wins". Asked to scope it beside OW6.

**What the tree already has (read 2026-12-04, not yet run).**

- The default buffer keeps ONE merged entry per record. A later write to a
  field overwrites the earlier one (`TableBuffer::add_change`,
  `src/cli/table_state.cpp`, the `!history_enabled` arm).
- A versioned mode **already exists**: `TABLE BUFFER HISTORY ON|OFF`
  (`src/cli/table_buffer.cpp`, the `history` verb; `is_history_enabled` in
  `include/cli/table_state.hpp`). Each write appends its own `ChangeEntry` with
  a priority. COMMIT folds them by taking the highest priority per field
  (`aggregate_for_recno`, `src/cli/cmd_commit.cpp`).
- The journal already writes one redo line per write, with its priority and an
  `H`/`S` mode flag (`I|U <recno> <priority> <H|S> ...`, table_state.cpp near
  the TBJ1 record comment). Recovery replays in **append order** and reads the
  priority as an unused string. So versioning per write needs **no TBJ format
  change**, which corrects what this thread first assumed.
- SQLsel turns history OFF for the areas it enlists and restores it after
  (`sqlsel_statement.cpp`, `prior_history_enabled`). SQL transactions are
  last-edit-wins today.

**Defects in the existing history mode.**

1. Priority is 1..255 and **wraps** (`next_prio` in `add_change`). After 255
   writes, a newer write gets priority 1 and loses the fold to an older 255,
   so COMMIT applies an OLD value. **Measured 2026-12-04, Windows MSVC
   Release:** 300 REPLACEs of one field under `TABLE BUFFER HISTORY ON`, then
   COMMIT, stored **255**, not 300 (`ow13_history_wrap_probe.dts`,
   `run5_ow13_history_wrap.txt` in `labtalk/proofs/runs/20261204_aif177_ow7_index/`).
   Pre-existing; silent data loss for anyone using history mode today.
   **Fixed in WM-4a** (s15.1): the same probe stores 300.
2. Every write uses one slot of `kMaxChanges`, not one slot per record, so a
   history transaction reaches the capacity refusal much sooner.
   **Fixed in WM-4a** (s15.1): capacity counts records.
3. There is no statement or savepoint mark, so nothing can say "undo back to
   here".
   **Fixed in WM-4b** (s15.1): a statement savepoint per staging call.

**Options.**

| Option | What | For | Against |
| --- | --- | --- | --- |
| A. Leave last-edit-wins; OW6 snapshots the enlisted buffers at each statement start | Copy each enlisted area's entries for the records a statement will touch, restore on failure | Smallest change; no new mode | A copy per statement; no history to show anyone |
| **B. Make history mode sound, then build OW6 on it** | 64-bit write sequence (no wrap); each entry carries the statement number; savepoint = "drop entries after sequence N" plus the journal truncation OW6 already needs; SQL transactions run with history ON | Savepoints and statement rollback almost free; same mechanism the CLI already exposes; an inspectable per-field history for TableTalk (`TABLE BUFFER DUMP`); no WAL format change | More memory per edit; capacity has to count records, not writes, or the limit must be raised; the fold cost grows with edits per record |
| C. B plus a user-visible UNDO / savepoint command in the CLI | `SAVEPOINT name` / `ROLLBACK TO name` over B | Teaching value; SQL-standard verbs | New grammar and help surface; not needed by ODBC (the driver has no savepoint API in scope) |

**Recommendation: B. RULED by the owner 2026-12-04 PT ("yes").** C stays a later lane if the owner wants it for
TableTalk. **C BUILT 2026-12-29 (owner: "do it")** for native `TABLE ON`
changes at the prompt: `src/cli/table_savepoint.cpp`, manual `sqlsel.md` 9c. SQL
transactions, ODBC and JDBC still have no savepoints (OW11 unchanged). Indexes do not need any of this: COMMIT moves each tag entry from
the old key (still in the DBF record) to the final key (the fold), so OW7 is
unaffected by the choice.

**Proof before it is relied on.** A spec that writes the same field more than
255 times under `TABLE BUFFER HISTORY ON` and checks the committed value
(fails today, defect 1, measured); a spec that a failed statement inside a
history-ON transaction leaves the earlier statements' values staged.

---

## 5. Locking and multi-user behaviour

### 5.1 Who is an owner (OW3)

Each ODBC connection mints its own `Owner` with `new_owner()` (F3) and passes it
to every lock call: table, record, reader, journal (`<table>.dbf.tbj.lock`).
Two connections in one process then refuse each other exactly as two processes
do (`40001`), and the "borrowed lock" path in enlistment
(`sqlsel_statement.cpp:4570-4573`) only ever matches the same connection. `LOCK
WHO` shows the connection's owner string; the owner body should carry
`member=` when a member is known (WAL doc s13.2).

### 5.2 Readers and the writer (OW4)

Today (F4, F5) a writer's table lock, taken at its first DML, shuts out every
JOIN reader until it commits or rolls back. A client that opens a manual
transaction and walks away blocks every ODBC JOIN on that table. Single-table
SELECT is not blocked, but it can read a commit half-applied (F6).

| Option | Readers during staging | Readers during commit apply | Cost | Verdict |
| --- | --- | --- | --- | --- |
| **A. Write-intent lock with commit-time exclusivity** (the SQLite RESERVED / PENDING / EXCLUSIVE ladder, without waiting) | allowed | refused `40001` | M | **Recommended (gold short of WAL).** |
| B. Today's protocol, plus single-table SELECT takes a reader file | refused `40001` for the whole transaction | refused | S | Fallback: correct but harsh on long transactions. |
| C. Today's protocol unchanged | JOIN refused, single-table SELECT allowed | single-table SELECT may see a torn commit | 0 | Not acceptable once writes arrive. |
| D. WAL snapshots first (AIF-178 S2-S4) | allowed | allowed (snapshot) | L+L | The destination, not the first write release (R-e: readers first, writer isolation later). |

Option A in detail [REC]:

1. **Enlistment** takes the table lock as today, with `kind=intent` in the lock
   body. Toward **writers** it is exactly today's table lock: another writer's
   enlistment, CLI record locks, CLI `COMMIT`, `APPEND`, `PACK` and `ZAP` are
   refused (`40001` over ODBC). Toward **readers** it is new: D6 reader files may
   still be created while only an intent lock exists.
2. **Commit, before the prepare markers**: the writer sets `pending=1` in its
   lock body. From then on new reader files are refused (`40001`), so readers
   drain and cannot starve the writer. It then checks for foreign reader files.
   If any remain, the commit is refused with `40001` and rolled back (OW5). The
   pending flag clears when the transaction ends.
3. **Prepare, decision, apply, sync** run with no reader present. Readers see the
   table entirely before or entirely after the commit.
4. **Single-table SELECT** over ODBC and SQLsel now takes the D6 reader file for
   the statement, as JOIN does. That closes F6. The cost is one sidecar create
   and delete per statement; D6 already allows a read-only connection to do it.
5. **No waiting**, the house contract (F4). A client retries on `40001`. A bounded
   busy-wait (a connection attribute in milliseconds, default 0) can be a later
   ruling if clients need it.
6. On WAL-mode tables (AIF-178 S3), reader marks replace reader files and
   readers stop blocking at all. The intent/pending ladder still orders writers.
7. **CLI xBase navigation** (`LIST`, `BROWSE`, `SEEK`, `SKIP`) still takes no
   reader lock and can see a commit land record by record, as it can with any
   CLI COMMIT today. Changing that is S6 of the WAL lane (platinum, parked).

This changes `xbase_locks` (AIF-150 lock protocol, owner `member.derald`). The
step must keep the AIF-150 multi-process tests green and extend them (s14).

### 5.3 Granularity (OW3, second half)

Writers stay table-level. Record-level writer concurrency would need a journal
per transaction instead of per table (R1/R2 make the `.tbj` single-owner),
record-lock bookkeeping for staged rows, and phantom rules for INSERT. That is
WAL S5 territory (first-committer-wins). Parked.

UN-PARKED IN PART 2026-12-19 PT (owner: "record level locks", after the
metadata viewer M5c two-app test). Pessimistic row locks at stage, not WAL S5's
first-committer-wins: `docs/maintenance/lanes/record_locks/RECORD_LOCKS_SCOPE_V1.md`
(R1 = lock primitives + one journal per writer; R2 = SQLsel wiring). This
paragraph is left standing because it was the ruling until then.

### 5.4 Mixed CLI and ODBC writers

- An ODBC writer holds the table lock (intent) from its first DML. A CLI
  `REPLACE` (record lock), `APPEND`, `COMMIT` of buffered changes, or a CLI SQLsel
  transaction on that table is refused while it is held.
- A CLI session with `TABLE ON` buffering holds no lock until its COMMIT. If it
  read rows, then an ODBC transaction committed changes to them, then the CLI
  commits, the CLI's values win (last writer wins). That is today's optimistic-free
  buffering between any two writers, not new with ODBC. [I] It is recorded here
  because ODBC makes it more likely. The fix is WAL S5 or a commit-time
  version check; parked.
  **Superseded 2026-12-28 PT:** a `TABLE ON` change now locks its record until COMMIT,
  and COMMIT refuses a record that changed anyway (`lanes/record_locks/TABLE_ON_LOCKS_V1.md`).
- An ODBC enlistment is refused (`40001`) while a CLI session holds the table or
  record locks, or while its journal is live (R2).

### 5.5 Network shares (OW12)

Until AIF-178 F-4 is fixed, a dead-looking pid on another machine can make one
host reclaim another host's live lock (F15). With writers that means two
writers in one table. So [REC]: when the data root resolves to a remote drive
(`GetDriveTypeW == DRIVE_REMOTE`) or a UNC path, DML is refused `HY000` "writes
to a network share are not yet supported (host-aware lock reclamation pending)".
Reads stay allowed. Lift it in WM-12, after F-4 is fixed and SMB create-exclusive
and append semantics are measured (R-f already requires that measurement).

**Lifted in WM-12 (2026-12-05).** See s15.1, "WM-12": the stale rule is
host-aware, the semantics were measured over SMB, and a share is written like
a local folder.

---

## 6. What other connections and CLI work areas can see

READ COMMITTED, with commit atomicity for every SQLsel/ODBC reader after OW4.

| Observer | This transaction's staged rows | While it commits | After it commits |
| --- | --- | --- | --- |
| Same connection, SELECT | **sees them** (D3, WM-5) | n/a | sees |
| Same connection, UPDATE/DELETE source | sees them (`materialize_dml_source`, `sqlsel_statement.cpp:4881-4940`) | n/a | sees |
| Another ODBC connection, same or other process | never | refused `40001` (pending/exclusive), never torn | sees, from its next statement |
| CLI SQLsel SELECT / JOIN (other process) | never | refused `40001`, never torn (after OW4 point 4) | sees |
| CLI xBase work area: LIST, BROWSE, SEEK (other process) | never | may see some records applied and others not (5.2 point 7) | sees. Record count and header refresh across processes must be measured (s14 `vis.cli-sees-append`), not assumed. |
| CLI writer on the same table | refused | refused | allowed |
| Foreign program (VFP, another DBF driver) | never | may see a torn commit; does not honour x64base lock files | sees. This is why OW10 keeps foreign formats read-only. |

Inserted rows have no record number until COMMIT (OI-043 option A, hand-off
s5.3). A client must not use a staged row's position as an identity. The
driver returns no "last insert id" in v1.

---

## 7. Index guarantees (OW7, owner ruling 2026-12-04)

Owner, verbatim: "It is simpler than you think to add the indexing since we have
tried to stay orthogonal about so much of our design. Fold in CDX without LMDB
to start. It will fall back to simple sorted indexing like when we run a
database in vRAM. When everything is smooth - we turn on LMDB."

### 7.0 Refinement: per-record CNX for every tag (owner ruling 2026-12-04, "gold")

Owner's model, verbatim: "dbase type files can use the simple inx index type if
x64base, vfp can use either or inx or cnx. x64base uses cdx with fall back to cnx
if lmdb is not available. cnx, inx are for now, simple sorted indexes but their
keys are updated just like with lmdb." On INX: "my earliest model forces a sort
after every mutation session." Asked "test that feature still works", then ruled
**option A ("gold")** over B (active tag per record, rebuild the rest at commit)
and C (the rebuild-every-tag plan below as first written).

Measured on HEAD (`891aea977` + WM-2, Windows MSVC Release, 2026-12-04 PT;
probes and transcripts `labtalk/proofs/runs/20261204_aif177_ow7_index/`), no
REINDEX/REBUILD between edit and read:

| Table + index | APPEND / REPLACE / DELETE, order and SEEK | Verdict |
| --- | --- | --- |
| x64 + CNX | 12/12 | per-record [V] |
| VFP + CNX | 12/12 | per-record [V] |
| VFP + INX, dBASE + INX | stale right after a direct edit (INDEXSEEK misses the new key); `REINDEX INX` fixes it; a buffered COMMIT re-sorts it (`cmd_commit.cpp:597`) | re-sort per session, as the owner said [V] |

What the ruling means, and supersedes below where they differ:

1. **x64 without LMDB writes through CNX**, the attach fallback the CLI already
   has, instead of routing a disk `.cdx` to native CDX-V64 (7.2). Native CDX-V64
   rebuild-at-commit (7.3) remains only for a `.cdx` opened directly (vRAM).
2. **CNX maintains every tag per record.** Caveat measured in code:
   `CnxBackend::upsert`/`erase` maintain only the ACTIVE tag
   (`cnx_backend.cpp:741-805`, `activeTag_()`); any other tag is marked stale.
   An ODBC connection usually has no active order, so teaching CNX to maintain
   its non-active tags is part of WM-8. The CLI gains the same.
   **What the table buffer does today (measured 2026-12-04, Windows MSVC
   Release, `run3_cnx_two_tag.txt` / `run4_cnx_two_tag_indextxn.txt` in the
   OW7 proof dir).** The TABLE BUFFER command is `src/cli/table_buffer.cpp`;
   the buffer itself (`include/cli/table_state.hpp`) keeps, per record, the
   changed-field bits and new values, plus a per-area stale-field set. It does
   NOT keep per-tag key changes. Two-tag CNX table, order on LNAME, SID edited:
   - Direct REPLACE (buffer off): SID tag is wrong afterwards.
   - Buffered COMMIT, SET INDEXTXN OFF (default): correct. COMMIT sees the
     area stale and runs CNX REBUILD, which rebuilds EVERY tag
     (`cmd_commit.cpp` `auto_reindex_if_needed`, the `isCnx` arm).
   - Buffered COMMIT, SET INDEXTXN ON: SID tag is wrong. CNX reports
     `maintainsIncrementally()`, so COMMIT maintains per record (active tag
     only) and then skips the rebuild because `index_maintained` is true.
     Pre-existing defect, same root cause as this item.
     **FIXED 2026-12-05 in WM-8a** (s15.1): every CNX tag is maintained per
     record, on direct and buffered writes alike.
   So buffered writes are safe today only through the full rebuild. Gold OW7
   (per record, every tag) needs CnxBackend to maintain all tags; the buffer's
   changed-field bits tell it which tags a record actually touched, and the
   before-key can be read from the DBF before the record is applied.
3. **INX keeps its re-sort at commit**, inside the lock window (7.3 rules 1-3
   still apply to it).
4. Caveat: the CDX-to-CNX fallback is decided at **index attach**
   (`WORKSPACE ... FALLBACK`, `cmd_workspace.cpp:1273`), not inside
   `IndexManager::openCdx`, which has no CNX route (`index_manager.cpp:101-125`).
   The driver's attach must make the same choice.
5. Found by the same probe: a buffered COMMIT on a **VFP table with INX** routed
   its re-sort to CDX/BUILDLMDB ("v64-like table"), reported "INX/IDX reindex did
   not clear stale state", failed and kept the buffer. A second defect hid behind
   it: the bare INX rebuild guessed `<table>.inx`, so an INX named apart from its
   table was never found (dBASE too). **FIXED 2026-12-04 (owner "go")** in
   `src/cli/cmd_reindex.cpp`: an active INX order routes to INX, and the rebuild
   uses the attached INX. Guarded by CTest `dottalkpp_inx_commit_routing_test`
   (VFP and dBASE, index named apart; red without the fix, green with it). Proofs:
   `labtalk/proofs/runs/20261204_aif177_inx_commit/`, and the earlier probe re-run
   as `run6_inx_session_after_fix.txt` in the OW7 proof dir.

F7 is the reason it is needed: an ODBC commit with no index code would leave
every index stale, and another process's `SEEK` would return wrong answers with
no message. F7a is why it is cheap: the LMDB-free index family is already built
and in use for vRAM workspaces.

### 7.1 Build

- The driver (and the `sqlsel_dml` core it links, WM-3) builds `xindex` the way
  `DOTTALK_INDEX_MODE=LEGACY` does: `DOTTALK_HAS_XINDEX=1`, `DOTTALK_WITH_INDEX=0`,
  `lmdb_backend.cpp` excluded, no LMDB link. Replace the spike's
  `DOTTALK_HAS_XINDEX=0 DOTTALK_WITH_INDEX=0` (`bindings/odbc/CMakeLists.txt:9-10`).
- A 32-bit driver build becomes possible with the same switch, since LMDB's
  32/64-bit portability problem (PDLC open item ODBC-X86) does not arise.

### 7.2 Routing a disk `.cdx` without LMDB

- When the build has no LMDB, `IndexManager::openCdx` routes a **disk** `.cdx` to
  `CdxNativeBackend`, exactly as it routes a ramfs `.cdx` today
  (`index_manager.cpp:111-125`), instead of reaching the LMDB env gate
  (`:200-230`). It is a build-time choice in the orthogonal index layer, not an
  ODBC special case. The CLI's own LEGACY build gets the same behaviour for free.
- Keep the AIF-110/AIF-157 fingerprint checks that apply to the container
  (`cdx_meta`), so a container whose table layout changed is refused, not served.
- CNX and INX open as they do today.

### 7.3 What a write does to each family

| Family | During the transaction | At commit, after apply, before the table lock is released |
| --- | --- | --- |
| CNX | nothing (rows are staged in the buffer) | realtime per-record maintenance (XIDX-TXN-02 M1), as `SET INDEXTXN ON` does in the CLI |
| native CDX-V64 (disk or vRAM) | nothing | `upsert`/`erase` only mark it stale (F7a), so the commit **rebuilds every stale tag of every container bound to the table** |
| INX (legacy) | nothing | reindex |

Rules:

1. **Every tag of every index bound to the table**, not only the active order.
   The CLI's `auto_reindex_if_needed` rebuilds only for the active order
   (`cmd_commit.cpp:555-560`). The ODBC commit must not inherit that limit,
   because an ODBC connection usually has no active order at all.
2. **Inside the lock window.** The rebuild runs while the writer still holds
   the exclusive (pending) state of OW4. No reader can open the table between
   "rows applied" and "index current". If OW4 is not taken, it runs before the
   table lock is released, with the same effect.
3. **Failure after the decision row.** The data is committed. The client gets
   `SQL_SUCCESS_WITH_INFO` with `01000`, and the container gets a **persistent**
   needs-rebuild mark (in the `cdx_meta` sidecar or the container header) that
   every opener honours by rebuilding before ordered access, or by refusing
   ordered access. The in-process stale flag (F7) is not visible to other
   processes, so it is not enough.
4. **Cost and the later speed-up.** A rebuild per commit is O(table) per
   container. That is acceptable for the first write release and matches how
   vRAM workspaces already work. [REC] The follow-up is realtime upsert/erase
   for native CDX, the same change CNX got in XIDX-TXN-02 M1. It is a
   performance step, not a correctness step.
5. **A standalone index the engine does not bind to the table** cannot be found
   and is not maintained, as in every xBase engine. Document it; do not guess.

### 7.4 Tables whose index data lives in LMDB (the one guard)

A table indexed by an LMDB-built CLI keeps its sorted data in an LMDB env
(`lmdb/.../<name>.cdx.d`), and the `.cdx` holds the tag definitions (knowledge
`FACT_CDX_AND_CNX_ARE_CONTAINERS_NOT_THE_INDEX`). An LMDB-free driver that
writes rows maintains its native index but cannot touch that env, so the CLI's
LMDB index would be stale.

- **Measure first (WM-8):** does the CLI's LMDB open path (the AIF-110/AIF-157
  fingerprint guard) detect a table changed by another writer, and then rebuild
  (`BUILDLMDB`) or refuse ordered access? Probe
  `index.lmdb-cli-after-odbc-write`.
- **If it does:** writes are allowed. The driver also marks the LMDB store
  needs-rebuild through the same persistent mark as 7.3 rule 3.
- **If it does not:** DML on a table that has an LMDB env is refused `0A000`
  "table <t> is indexed in LMDB; ODBC writes will maintain it once LMDB is on in
  the driver", until WM-14. This is the only index refusal left.
- **Measured 2026-12-05 (WM-8c): it does NOT.** The answer is the second
  branch, and the guard is in. See s15.1 WM-8c.

### 7.5 Turning on LMDB (WM-14)

When the write path is smooth: build the driver with `DOTTALK_INDEX_MODE=LMDB`,
restore the disk `.cdx` LMDB route, maintain LMDB inside the commit through
`index_hooks` (the `SET INDEXTXN ON` path), lift the 7.4 guard, and keep the
LEGACY build as the 32-bit and vRAM configuration. The harness then runs both
builds.

- **Status (WM-14, 2026-12-06):** done as the `lmdb` flavor beside `nolmdb`,
  which stays. The 7.4 guard is lifted in lmdb only; a crash marks the LMDB
  container needs-rebuild until `BUILDLMDB`. See s15.1 WM-14.

## 8. Memo (OW8)

- **First slice:** an INSERT or UPDATE that names a memo column, or a binary
  memo / General column, is refused `0A000`. This is the CLI's own SQLsel rule
  (F8). DELETE of a row with a memo is allowed: it is logical and leaves the
  memo where it is.
- **Second stage (WM-10)**: measure whether the x64 memo store ever overwrites a
  stored object in place. If every write creates a new object, memo writes can
  be **copy-on-write**:
  1. write the new memo object and sync it (AIF-178 M2 ordering) before the
     group decision;
  2. the field's new object id goes through the table buffer and journal like any
     field value;
  3. rollback or a crash before the decision leaves an orphan object, never a
     torn pointer. AIF-163's reclamation lane collects orphans.
  If the store overwrites in place, memo writes wait for AIF-061.
- Clients write long data with `SQLPutData` / `SQL_DATA_AT_EXEC` (ODBC's chunked
  input, the twin of D7's chunked reads). That is part of WM-10.
- Non-x64 memo writes stay refused (b82238c60, AIF-180). OW10 makes that moot
  for ODBC anyway.
- **Status (WM-10, 2026-12-05):** measured copy-on-write, and built that way;
  see s15.1 WM-10. Text memos on x64 tables are written; binary memos,
  M(16) token memos and engine containers are refused `0A000`;
  data-at-execution is still refused `HYC00` (WM-10b).
- **Status (WM-10b, 2026-12-05):** data-at-execution (`SQLParamData`,
  `SQLPutData`, `SQLCancel`) is provided, and a binary memo is written from a
  binary parameter (`SQL_C_BINARY`) as a new Binary object. M(16) token memos
  and engine containers stay `0A000`. See s15.1 WM-10b.
- **What is left (2026-12-05):** blank-slot reads, PACK/ZAP under a writer,
  Unicode, growth and size bounds are scoped in
  `X64BASE_ODBC_MEMO_WRITE_SCOPING_V1.md` (rulings MW1-MW10, steps MW-0..MW-5).

---

## 9. NULL vs blank on write (OW9)

| Client sends | Field | Result |
| --- | --- | --- |
| SQL NULL (`NULL` literal, or a parameter with `SQL_NULL_DATA`) | declared NULL | stored NULL |
| SQL NULL | not declared NULL | `23000`, naming the field (F9) |
| SQL NULL, connection has the D1 blank-as-NULL opt-in on | non-nullable **D or L** | stores **blank**, `01000` info. This is the mirror of D1: a client that read a blank date as NULL and writes the row back unchanged gets the same bytes. Not extended to other types, because D1 covers only D and L. |
| column omitted from INSERT | nullable / not nullable | NULL (R2) / blank |
| `''` | C | blank (spaces). Not NULL (R3). |
| `''` | N, F, I, B, Y | `22018`. A blank number is written only by omitting the column. |
| `''` | D | `22007`. A blank date is written only by omission or the D1 opt-in. **Ruled 2026-12-05 and built** (s15.1, "Empty date refused"), for ODBC and then for CLI SQL too. |
| C value wider than the field | C | `22001`, no truncation (`sqlsel_statement.cpp:4566-4570` area) |
| number too large for N(n,d) / I / Y | numeric | `22003` |
| more decimals than N(n,d) holds | numeric | rounded to the field's decimals, `01S07` (fractional truncation). Measure what SQLsel does today first, and align with the engine's REPLACE rounding. |
| non-ASCII text (`SQL_C_WCHAR`) | C | `22018`, the same as parameters and reads today, until the code-page ruling. |

Trailing spaces in C are not preserved on read (`rtrim_copy`), so `'abc '`
reads back as `'abc'`. That is the DBF fixed-width rule. Document it in the
contract.

---

## 10. Rollback, crash and recovery

- **`SQLEndTran(SQL_ROLLBACK)`**: buffers discarded, journals deleted (a decided
  journal refuses deletion by design, `journal_note_rollback`), locks this
  context acquired released, prior buffer policy restored
  (`release_sql_transaction`, `sqlsel_statement.cpp:4471-4516`). DBF, index and
  memo bytes are unchanged. With OW8's second stage, a rolled-back memo write
  leaves an orphan object, collected by AIF-163.
- **Statement failure**: OW6. **Commit failure**: OW5.
- **Crash before the decision row**: presumed abort. The next opener discards
  the journal; AIF-178 M1 makes recovery skip a log whose owner is alive.
- **Crash after the decision row**: the next `USE` replays it (CLI). **The
  driver must do the same (F14)** [REC]:
  - a read-write connection opening such a table runs
    `recover_table_buffer_journal` before its first read or write;
  - a read-only connection may not replay (it never writes table bytes, D6). It
    refuses the table with `HY000` "table <t> has a committed transaction not yet
    applied; open it once read-write or in the CLI to recover", and never
    returns the pre-commit rows as current.
- **Durability**: `SQL_SUCCESS` from a commit means the redo log and decision
  row were synced, then the DBF was synced before the log was deleted (F16).
  Advertise nothing weaker or stronger.

---

## 11. Which table formats are writable (OW10)

| Option | Writable over ODBC | Verdict |
| --- | --- | --- |
| **A. x64 only** | x64 (DBF64). dBASE III, FoxPro 2.6 and VFP tables return `0A000` "table format is read-only over ODBC" on DML. | **Recommended.** |
| B. x64, plus dBASE/FoxPro/VFP tables with no index file, no memo column written and (VFP) no nullable field | as A, plus those | Possible later. Each condition is a guard someone must keep true. |

Why A:

- x64base has no writer for the other products' index files (`.cdx` as VFP
  means it, `.idx`, `.mdx`, `.ndx`). x64base's own CDX is an LMDB container, a
  different thing (knowledge `FACT_CDX_AND_CNX_ARE_CONTAINERS_NOT_THE_INDEX`). A
  write would leave the product's own index stale for every VFP or dBASE program
  that opens it.
- VFP and dBASE programs lock with OS byte-range locks and do not see x64base
  lock files, and x64base does not see theirs. Two writers could overwrite each
  other with no refusal on either side. That is real corruption, not a
  staleness.
- The x64 writer does not emit VFP `_NullFlags` (open design question), and
  memo writes into FPT/DBT are AIF-180's background lane (W-a..W-g).
- Reads of all formats stay as they are.

Revisit B when AIF-180 lands an FPT writer and someone owns foreign-index
detection.

---

## 12. SQLSTATE map for write mode

Adds to hand-off section 6; categories come from the seam (WM-2), never from
parsing text.

| Cause | SQLSTATE | Transaction afterwards |
| --- | --- | --- |
| DML on a read-only connection (OW2) | `25006` | unchanged |
| table lock / reader / pending refused at enlistment (D2, OW4) | `40001` | **rolled back** (OW5) |
| journal refused R1 / R2 (s5.5) | `40001` | rolled back |
| journal refused R3 (kept committed log) / R4 (I/O) | `HY000`, no retry advice for R3 | rolled back |
| commit not decided: contention / other | `40001` / `HY000` | rolled back (OW5) |
| committed, a member's apply or an index update unfinished | `01000` with `SQL_SUCCESS_WITH_INFO` | committed |
| UPDATE/DELETE without WHERE (D4); memo write (OW8); foreign format (OW10); LMDB-indexed table while LMDB is off, only if 7.4's measurement requires it (OW7); transaction-control text (OW11) | `0A000` | statement failed, transaction continues (OW6) |
| NULL into non-nullable | `23000` | statement failed, continues |
| too wide / out of range / not a number / bad date | `22001` / `22003` / `22018` / `22007` | statement failed, continues |
| buffer capacity | `HY000` with the limit | statement failed, continues |
| network share (OW12) | `HY000` | statement failed, continues |
| table needs recovery, read-only connection (s10) | `HY000` | n/a |
| `SQLDisconnect` with a transaction open | `25000` | unchanged |

`SQLRowCount` after DML is the number of rows inserted, updated or deleted by
that statement. Access and .NET use a row count of 0 to detect a write
conflict, so it must be exact.

### 12.1 What the driver advertises once writes land

`SQL_TXN_CAPABLE` = `SQL_TC_DML`; `SQL_DEFAULT_TXN_ISOLATION` and
`SQL_TXN_ISOLATION_OPTION` = `SQL_TXN_READ_COMMITTED`;
`SQL_MULTIPLE_ACTIVE_TXN` = `Y` (after OW1/OW3); `SQL_DATA_SOURCE_READ_ONLY`
per connection; `SQL_CURSOR_COMMIT_BEHAVIOR` and `..._ROLLBACK_BEHAVIOR` =
`SQL_CB_PRESERVE` (results are fully materialized and statements re-parse;
prove it with a probe); `SQL_INSERT_STATEMENT` = `SQL_IS_INSERT_LITERAL`. No
change to: `SQL_ROW_UPDATES` (N), `SQL_POS_OPERATIONS` (0), read-only
concurrency, DDL (none), batch support (0), `SQL_PARAM_ARRAY_*` (no arrays in
v1: `SQL_ATTR_PARAMSET_SIZE` > 1 is `HYC00`). Same principle as ODBC-013:
advertise only what a probe proves.

---

## 13. Not in this design (parked)

Positioned updates (`SQLSetPos`, `SQLBulkOperations`, `WHERE CURRENT OF`) and
keyset cursors; parameter arrays; DDL (`CREATE`/`DROP`/`ALTER`); `INSERT ...
SELECT`; last-insert-id / generated keys (keys are minted at append);
record-level writer concurrency and writer snapshot isolation (WAL S5, R-e);
non-ASCII text writes (code page); a busy-wait timeout; identity-gated writes;
dBASE/VFP writes (OW10 B); out-of-process server (OW1 C).

Unknown to check during WM-3 [I]: whether BEFORE/AFTER triggers registered in a
CLI session are stored with the table or live only in that session. If the
latter, they do not fire for ODBC writes (nor for another CLI process).
Document whichever is true.

---

## 14. Test and proof plan

**Every step keeps the engine net green**: `REGRESSION CURATED SUITE` (39/39),
the 18 SQLSEL specs, the journal version gate (102/102), full main CTest, the
binding CTest, and the inspection harness (`Invoke-OdbcInspection.ps1`, exit 0)
with its report committed. WM-3 changes CLI code, so CLI transcripts graded by
exact text must stay byte-identical.

**Byte discipline.** Read probes keep their byte-identical guard. Every write
probe states the exact expected difference (the records touched and the header
count) and fails on any other byte change in the DBF, memo or index files.

**New harness probe kinds** (`tools/odbc_inspect/probes.psd1`): `dml`, `txn`,
`concurrency` (two connections in one process; two processes), `crash`, `cli`
(drives `dottalkpp.exe` beside the driver).

| Group | Probes |
| --- | --- |
| Access mode | `write.readonly-default` (`25006`), `write.access-readwrite`, `write.access-attr-substituted` (`01S02`) |
| Autocommit DML | `write.insert` (row count 1; a second connection sees it), `write.update-param`, `write.delete-param`, `write.multi-row-values`, `write.no-where` (`0A000`, D4), `write.rowcount-zero` |
| Values (OW9) | `write.null-nullable`, `write.null-not-nullable` (`23000`), `write.blank-as-null-roundtrip` (D/L with opt-in), `write.empty-string-c`, `write.empty-numeric` (`22018`), `write.overwide` (`22001`), `write.overflow` (`22003`), `write.decimals` (`01S07`) |
| Gates | `write.foreign-format` (VFP and dBASE fixtures, `0A000`), `write.memo` (`0A000`, first slice), `write.txn-text` (`0A000`), `write.network-share` (UNC root, `HY000`) |
| Transactions | `txn.commit`, `txn.rollback` (all files byte-identical to before), `txn.read-own-writes` (D3), `txn.no-dirty-read` (second connection), `txn.statement-atomic` (third INSERT fails, first two survive, transaction alive, journal length restored), `txn.multi-table` (one group decision), `txn.autocommit-on-commits`, `txn.disconnect-open` (`25000`), `txn.capacity` |
| Locking (OW3/OW4) | `lock.two-conn-one-process` (second writer gets `40001` and is rolled back; the first is untouched), `lock.two-processes`, `lock.reader-during-staging` (allowed), `lock.commit-with-reader` (`40001`, rolled back), `lock.pending-blocks-new-reader`, `lock.single-select-not-torn`, `lock.cli-replace-refused`, `lock.cli-holds-odbc-refused` |
| Indexes (OW7) | `index.cnx-all-tags-per-record` (s7.0: a non-active CNX tag is current after each ODBC write, no rebuild), `index.inx-resort-at-commit`, `index.cnx-maintained`, `index.native-cdx-maintained` (disk `.cdx`, no LMDB: after an ODBC INSERT/UPDATE/DELETE, CLI `SEEK` in another process finds the new key and not the old one), `index.all-tags` (a non-active tag is current too), `index.reader-never-stale` (reader during commit refused, after commit current), `index.rebuild-fails-after-decision` (`01000`, persistent mark, next opener rebuilds), `index.lmdb-cli-after-odbc-write` (7.4 measurement) |
| Journal (s5.5) | `journal.r2-foreign-owner` (`40001`, no table bytes changed), `journal.r3-kept-log` (`HY000`, not retryable) |
| Crash (s10) | test-only hook `X64BASE_ODBC_TEST_CRASH_AT=prepare|decision|apply-1`, compiled in test builds only: `crash.before-decision` (nothing applied after reopen), `crash.after-decision` (replayed by a read-write connection; read-only connection refuses), `crash.stale-lock-reclaimed` |
| Visibility (s6) | `vis.cli-sees-commit` (CLI `LIST` in another process), `vis.cli-sees-append` (record count refresh), `vis.cli-seek-after-insert` |
| Clients | `.NET` `OdbcTransaction` commit/rollback and `ExecuteNonQuery` row counts; Access linked table update (manual, WM-11); DBeaver or LibreOffice Base if available |

**Oracle.** Run each DML probe's script through SQLite as well and compare the
final table contents (AIF-169 cascade prior art,
`validate_sqlsel_oracle_rows`). This catches wrong answers that a
"did it error" probe cannot see.

**Multi-process harness.** Extend the AIF-150 lock-protocol test
(`src/tests/test_lock_protocol.cpp`, G6 pattern) for intent/pending/reader
interleavings, so OW4 is proven below the driver, not only through it.

---

## 15. Ordered implementation steps

Sizes: S under a day, M one to three, L more. Each step: harness run, closeout
with a Good Neighbor block, commit of own hunks only. ODBC step numbers
(ODBC-019 onward) are Codex's to assign.

| Step | What | Depends on | Size |
| --- | --- | --- | --- |
| WM-0 | Owner rulings on OW1-OW12 recorded in this file and in the hand-off s10. | cards | - |
| WM-1 | Journal refusal categories and SQLSTATE hints (hand-off s5.5 items 1-4). Touches AIF-178's `table_state.cpp`: signature and the four return sites only; run the journal gate. | - | S |
| WM-2 | Statement result seam for DML and transaction control: `StatementResult { RowCount, Diagnostics with categories }` (hand-off s2.3). The CLI renders it byte-identically. | WM-1 | M |
| WM-3 | **Per-connection DML core (OW1, OW3).** Move `SqlTransactionState` and enlistment into a context. Key buffer and journal state by area within the context, not by process slot. Pass `Owner` explicitly. Decouple `commit_group` from CLI output (sink) and settings. A `sqlsel_dml` library the driver can link. The CLI uses one default context. Do this as several commits. | WM-2 | L |
| WM-4 | Statement savepoint (OW6) built on sound history mode (OW13 option B: 64-bit write sequence replacing the 1..255 wrap, statement mark per write, SQL transactions run with history ON; s4.5), commit-failure policy per context (OW5). | WM-3 | M |
| WM-5 | D3: SELECT overlays the context's staged rows inside a transaction; `SQLSEL_BUFFER_VIS` stays green outside. | WM-3 | M |
| WM-6 | Lock ladder (OW4) in `xbase_locks`: intent kind, pending flag, commit-time reader check; single-table SELECT reader file; `LOCK WHO` shows intent/pending; multi-process tests. | WM-3 | M |
| WM-7 | **Driver write mode**: OW2 access, autocommit attribute, `SQLEndTran`, DML through `SQLExecDirect`/`SQLPrepare` (markers rendered as today), `SQLRowCount`, isolation attribute, `SQLGetInfo` (12.1), gates OW8/OW10/OW11/OW12, D4, recovery-on-open (s10). All `write.*`, `txn.*`, `lock.*`, `journal.*` probes, first on index-free x64 fixtures. | WM-4, WM-5, WM-6 | L |
| WM-8 | **Indexes without LMDB (OW7, ruled; refined 2026-12-04 "gold", s7.0)**: driver and core build LEGACY-style `xindex` (7.1); an x64 table without LMDB attaches its CNX fallback, and CNX maintains **every** tag per record (teach `CnxBackend` its non-active tags); INX re-sorts at commit inside the lock window (VFP+INX COMMIT routing fixed 2026-12-04, s7.0 item 5); native CDX-V64 rebuild-at-commit only for a `.cdx` opened directly (7.3); **fix the SET INDEXTXN ON defect (s7.0 item 2: in-COMMIT maintenance updates only the active CNX tag and then skips the rebuild; folded in by the owner 2026-12-04)**; persistent needs-rebuild mark; the 7.4 LMDB measurement and, only if needed, its guard. All `index.*` probes. Can be built in parallel with WM-7 once WM-3 lands. | WM-3 (WM-7 for the probes) | M |
| WM-9 | Crash probes and the test-only crash hook. | WM-7 | M |
| WM-10 | Memo store measurement, then copy-on-write memo writes and `SQLPutData` (OW8), or a recorded hand-off to AIF-061. | WM-7 | M |
| WM-11 | Client matrix: .NET transactions, Access linked tables (needs `SQLStatistics` with a unique index), DBeaver/LibreOffice; each finding becomes a probe. | WM-8 | M |
| WM-12 | Network shares: AIF-178 F-4 host-aware stale rule, SMB measurement, lift OW12. | WM-7 | M |
| WM-13 | Contract doc section, hand-off update, user manual page, release note. First write release = WM-1..WM-9 plus WM-13. | - | S |
| WM-14 | **Turn on LMDB** in the driver when the rest is smooth (7.5): LMDB build, disk `.cdx` LMDB route, in-commit LMDB maintenance, lift the 7.4 guard, keep LEGACY as the 32-bit/vRAM build. Optional before it: realtime upsert/erase for native CDX (7.3 rule 4). | owner's go | M |

Critical path to a first write release: WM-1, WM-2, WM-3, then WM-4/5/6 in any
order, then WM-7 and WM-8 (in parallel), WM-9, WM-13. LMDB (WM-14) follows when the owner says it is smooth.

### 15.1 Progress

- **WM-1 done** (`891aea977`, 2026-12-04 PT). Owner ruling the same day: a lock
  released while being checked (gone, or Windows delete-pending) is contention
  (`40001`), not I/O; graded by `JVG_WM1_vanished_lock_is_contention`.
- **WM-2 done** (2026-12-04 PT, review-needed until committed).
  `sqlsel::execute_dml_statement` returns a `StatementResult`
  (`include/sqlsel/statement_result.hpp`): kind (`RowCount`,
  `TransactionControl`, `Refused`, `NotAStatement`), exact `affected`, and
  every SQLSEL line as a categorized `Diagnostic`. The CLI prints the same
  bytes at the same moment (`try_execute_statement` = this call plus the SELECT
  fallback). New categories: `23000`, `22001`, `25000`. Graded end to end by
  ctest `dottalkpp_sqlsel_statement_result_seam_test` (real CLI, throwaway
  data root, opt-in stderr trace `X64BASE_SQLSEL_RESULT_TRACE`).
  Deferred, each named in the source:
  - `22003` / `22018` / `22007` are reported as `22000` until the REPLACE type
    gate it shares (`fieldstore::validate_and_normalize`) reports a cause.
    Touches native REPLACE; needs the owner's OK.
  - A commit that reaches no decision is `HY000`; `commit_group` does not say
    whether contention caused it. `40001` for that row waits for WM-3.
  - Lower layers (journal-open notice, commit internals) still print directly;
    WM-3 gives them the sink. The run pointer is process-global like
    `SqlTransactionState`; WM-3 moves both into the per-connection context.
  - DML is still outside the driver's `SQLSEL_CORE_ONLY` build (WM-3).
- **WM-3 drift gate done** (2026-12-04 PT, owner "go" on the WM-3 plan). CTest
  `odbc_driver_build_and_test` (`src/CMakeLists.txt`, Windows x64) builds
  `bindings/odbc` from the same commit into `build/odbc-check` and runs the
  driver's three tests. Measured: about 110 s cold, 4-25 s incremental; red on
  an injected `#error` under `SQLSEL_CORE_ONLY` in `tuple_builder.cpp`, green
  again once removed. Before it, only the inspection harness built the driver.
  Owner question behind it: how the CLI and the driver stay in step. Answer
  agreed: one tree, no copies; this gate first; 3c shrinks the 21
  `SQLSEL_CORE_ONLY` blocks by a file split; 3e defines the SQL/DML library
  once for both and retires `build-odbc-spike`.
- **WM-3a/3b done** (2026-12-04 PT, review-needed until committed). The SQL
  transaction moved into `sqlsel::DmlContext` (`include/sqlsel/dml_context.hpp`):
  transaction, enlisted tables, lock owner. `default_dml_context()` is the CLI's
  and owns as the process (`current_owner()`), so CLI output is unchanged
  (SQLSEL 18 transcripts identical apart from timestamps). `create_dml_context()`
  gives a fresh owner; `DmlContextScope` makes one current per thread.
  Enlistment, the borrowed-lock test, the table lock and its release, and the
  CLI SELECT read lock now use the context's owner. Still process-wide until
  3c/3d: the table buffer and journal (slot-keyed), and the owner the journal
  and `commit_group` lock under. A test with two contexts in one process waits
  for 3e, the first point the DML core links without the shell.
- **WM-3c done** (2026-12-04 PT, review-needed until committed).
  - `commit_group(members, CommitOptions)` (`include/cli/table_buffer.hpp`):
    talk, interactive rebuild and SET INDEXTXN arrive as arguments, and
    `CommitOptions::out`, when set, receives every line the commit itself
    prints (20 catalogue lines and 6 direct lines in `cmd_commit.cpp`). Null
    prints exactly as before; the old signature forwards with the CLI's
    values. Not yet routed: the INX/CNX re-sort runs the CLI's REINDEX /
    REBUILD commands, which print through the output router (WM-8, with
    xindex). The sink path has no test of its own yet; it gets one with the
    two-context test in 3e.
  - `SQLSEL_CORE_ONLY` blocks in `sqlsel_statement.cpp`: **21 -> 3**. The
    14 inline work-area guards and the CLI tuple calls go through
    `sqlsel::detail::CliHooks` (`src/cli/sqlsel_cli_hooks.hpp`), a table a CLI
    execution points at and the driver leaves null; `if (execution.cli)` reads
    as before. The table and `resolve_sqlsel_area` live in
    `src/cli/sqlsel_statement_cli.cpp`, which only the CLI compiles. The three
    left: `cli_execution()`, the DML block, and one tail block (the CLI SELECT
    wrapper, `transaction_active`, the dispatch). 3e moves the DML into the
    shared library and removes the last two. `tuple_builder.cpp` carries 10
    more blocks of its own; not touched here.
- **WM-3d done** (2026-12-04 PT, review-needed until committed).
  - Table buffers and journals now live in a `dottalk::table::TableStateStore`
    (`include/cli/table_state.hpp`). The CLI keeps the default store: its
    indexes are work-area slots and it locks as the process owner, so nothing
    the CLI does changes (SQLSEL 18 transcripts identical apart from
    timestamps). `create_table_state_store(owner)` makes a store with its own
    lock owner; `TableStateStoreScope` makes one current on a thread. All seven
    journal-lock sites take `store_lock_owner()`.
  - A created `DmlContext` owns a store and numbers the tables it enlists 0
    upward (`dml_context_area_index`) in place of CLI slots; `DmlContextScope`
    switches the store with the context. Destroying a store closes its
    journals and returns their locks.
  - Test `dottalkpp_table_state_store_test` (12 markers): a new store starts
    empty, stores do not see each other's buffers, scopes nest, a store locks
    as its own owner, a second store (and the CLI's) is refused a journal
    another store holds as a FOREIGN owner, and the journal opens again once
    the holder is destroyed.
  - Known limits, each for a later step: the CLI's work-area resolver serves
    the default store only, so a created store reopens a journal from the path
    it was given; the group-commit decision log and its row key stay
    process-wide; the INX/CNX re-sort during COMMIT still runs CLI commands on
    CLI slots (WM-8); the driver's SELECT overlay of its own buffer is WM-5.
  - Drift gate fix, same commit: `odbc_driver_build_and_test` passed
    `--build-generator-platform x64` to every generator, and Ninja (the CI
    Windows job) refuses a platform. Now only Visual Studio generators get it;
    others get `--build-makeprogram`. Re-measured green on Visual Studio; the
    Ninja path is a code-read fix, not yet run.
- **WM-3e-1 done** (2026-12-04 PT, review-needed until committed). The SQL
  core's source list is defined once, in `cmake/X64baseSqlselCore.cmake`. The
  driver builds `sqlsel_native` from it (`x64base_add_sqlsel_core`) in place
  of its hand-written list. The CLI checks at configure time that it compiles
  every file in the list and stops with the missing file's name if not
  (falsified: a listed file the CLI lacks stopped the configure; removing it
  restored it). No source changed; SQLSEL 18 transcripts identical apart from
  the banner. `bindings/odbc/README.md` now points at the CTest gate; the
  standalone `build-odbc-spike` tree is retired there. The folder itself is
  left on disk: older close-out and review documents cite logs inside it.
  Owner rulings for 3e-2 (2026-12-04): extract commit, rollback and the
  field-store check into shell-free core files; merge the three field
  validators (REPLACE, MULTIREP, CALCWRITE) onto REPLACE's rule, each command
  keeping its own wording through a cause out-parameter; SQL date forms must
  not change (the SQL path already uses REPLACE's copy, and none of the three
  reads SET DATE); the 22003/22018/22007 split follows as its own commit.
- **WM-3e-2a done** (2026-12-04 PT, review-needed until committed). One
  field-store type gate, `src/cli/field_store_validation.cpp`, shell-free and
  in the SQL core list. REPLACE, MULTIREP, CALCWRITE and SQLsel DML all call
  it; the three private copies and their normalize helpers are gone. It
  reports a cause (`StoreRefusal`: the field type, and Format or Range) beside
  REPLACE's wording; MULTIREP maps the cause to its own catalogue lines and
  CALCWRITE keeps its detail line, so no message text changed.
  - Date forms, measured before and after with
    `dottalkpp/data/scripts/wm3e_date_forms_probe.dts` (18 SQL INSERT forms, 3
    SQL UPDATEs, and the same edges through REPLACE, MULTIREP and CALCWRITE).
    Every SQL line is identical. SQL accepts `YYYYMMDD`, `MM/DD/YYYY` (fixed
    MDY, never SET DATE), `TODAY`, blank and NULL; it refuses ISO
    `YYYY-MM-DD`, DMY, `1/5/2024`, `2024/01/15`, month names and impossible
    dates. The only differences are the two ruled CALCWRITE edges: a blank
    date now clears the field, and `123` into N(3,1) is now refused.
  - Found while measuring, not changed: `CTOD('01/15/2024')` in a SQL INSERT
    stores a blank date; CALCWRITE truncates `12.3` to `12.` for N(3,1)
    before the gate sees it.
  - `dottalkpp_lock_protocol_test` went red once in the full CTest run
    ("race winner did not remove its table sidecar") and 1 in 15 on rerun. It
    links only `xbase` and `memo`, none of the files this step touches: a
    standing race flake, the same shape as the journal gate's churn race.
- **WM-3e-2c done** (2026-12-04 PT, review-needed until committed). SQL DML
  refusals from the type gate now carry their own SQLSTATE instead of 22000:
  a date or datetime the gate cannot read is **22007**, a number that does
  not fit the field (too wide, too many decimals, outside the type) is
  **22003**, and any other text that is not a value of the field's type is
  **22018**. New `DiagnosticCode` values `InvalidDatetimeFormat`,
  `NumericOutOfRange`, `InvalidCharacterValue`, appended. Printed text is
  unchanged (date-forms probe stdout identical); the codes are measured with
  `X64BASE_SQLSEL_RESULT_TRACE` in `20261204_aif177_wm3e2c/`
  (`date-forms-trace.txt`, `sqlstate-cases.txt`: 22018 for `'abc'` into N and
  `'maybe'` into L and `'12x'` into I; 22003 for `'12345'` and `'1.25'` into
  N(5,1) and `'99999999999'` into I; 22007 for every refused date).
- **Three fixes found while measuring WM-3e-2** (2026-12-04 PT, review-needed
  until committed; owner "yes", separate small commits, file-disjoint). One
  gate run over all three, `20261204_aif177_fixes/`: journal gate 121/121,
  SQLSEL 18 pass (transcripts identical to `_wm3e2c` apart from banner and
  scratch name), curated suite PASS, CTest 50/50, ODBC inspection 93 PASS.
  - **Lock sidecar delete retries** (`src/xbase/xbase_locks.cpp`). The losing
    side of a table-lock race removed its own sidecar while the reader still
    held it open; on Windows that delete fails with a sharing violation and
    the sidecar leaked under a live pid. `remove_lock_file` retries the
    delete up to 50 times, 1 ms apart, and counts an already-gone file as
    removed. `dottalkpp_lock_protocol_test`: 4 of 30 red before, 40 of 40
    green after (`20261204_aif177_lockflake/`).
  - **CTOD reads M/D/YYYY** (`src/cli/expr/date/date_utils.cpp`).
    `parse_ctod` read digits year-first, so every `MM/DD/YYYY` string gave a
    blank date and SQL `CTOD('01/15/2024')` stored blank. It now reads
    `M/D/YYYY` and `MM/DD/YYYY` first (fixed MDY, never SET DATE, per Q-D1),
    returns blank for an impossible date, and falls through to the old
    reading for anything else. `calcwrite-ctod-cases.txt`: 01/15/2024 ->
    20240115, 1/5/2024 -> 20240105, 02/29/2024 -> 20240229, 13/01/2024 and
    02/30/2024 and 01/15/24 -> blank, 2024-01-15 unchanged (20240115).
  - **CALCWRITE does not cut typed values** (`src/cli/cmd_calcwrite.cpp`).
    The candidate was truncated to the field length before the type gate, so
    `12.3` reached N(3,1) as `12.` and `"06/02/2024"` reached a D field as
    `06/02/20`. N, F, I, B, Y, D, L and T values now go to the gate whole;
    only C-like fields are still cut. `12.3` into N(3,1) is now refused (as
    REPLACE refuses it), `"06/02/2024"` stores 20240602.
- **SQL takes ISO `YYYY-MM-DD` into a D field** (2026-12-04 PT,
  review-needed until committed; owner "do it"). `iso_date_to_dtos` in
  `src/cli/sqlsel_statement.cpp`, called for D fields just before the type
  gate: exactly four digits, dash, two digits, dash, two digits becomes
  `YYYYMMDD`; anything else passes through unchanged, so the gate still
  refuses an impossible date (`'2024-02-30'`, 22007). SQL INSERT and UPDATE
  only; REPLACE, MULTIREP and CALCWRITE are not touched, and a WHERE
  comparison against an ISO literal is not part of this step. Date-forms
  probe diffed against `20261204_aif177_fixes/`: the only changes are case 2
  (INSERT `'2024-01-15'`) and the first UPDATE (`'2024-03-01'`) going from
  refused to accepted, and the SELECT gaining row 2 (`20240115`). Gates in
  `20261204_aif177_isodate/`: journal 121/121, SQLSEL 18 pass (transcripts
  identical apart from banner), curated PASS, CTest 50/50, ODBC inspection
  93 PASS.
- **SQL datetime literals into a T field** (2026-12-04 PT, review-needed
  until committed; owner "yes do so", under the s15.2 ruling).
  `iso_datetime_to_stamp` in `src/cli/sqlsel_statement.cpp`, called for T
  fields before the type gate. Accepts `YYYY-MM-DD`, and `YYYY-MM-DD` then `T`
  or a space then `hh:mm:ss`, an optional all-zero fraction, and an optional
  zone: none or `Z` is stored as written, `+hh:mm` / `+hhmm` / `+hh` (either
  sign, up to 14 hours) is converted to UTC across day, month and leap-day
  boundaries. Refused with 22007 and a reason: a non-zero fraction, a
  malformed or over-range offset, an impossible date or hour, a result outside
  years 1-9999. Anything not of the ISO shape goes to the gate unchanged, so
  the compact `YYYYMMDDhhmmss` form behaves as before and `2024-01-15T13:45`
  (no seconds) is refused by the gate. A datetime into a D field is refused
  22007. SQL only: REPLACE still refuses the ISO form. Probe
  `dottalkpp/data/scripts/wm3e_datetime_literal_probe.dts`, transcript
  `20261204_aif177_dtlit/datetime-literals.txt` (12 accepted, 8 refused, each
  with its SQLSTATE; `-08:00` at 23:30 lands on the next day, `+0200` at
  01:00 on 1 March lands on 29 February). Gates shared with 3e-2b below.
- **WM-3e-2b done** (2026-12-04 PT, review-needed until committed). The commit
  protocol and the rollback discard moved out of the command files into
  shell-free core files the driver compiles: `src/cli/table_commit_core.cpp`
  (prepare, write-ahead marker, apply, `commit_group`, and a new
  `cli::commit::commit_one` taking `CommitOptions`) and
  `src/cli/table_rollback_core.cpp` (`discard_slot`, and `rollback_slot`
  taking the slot and a sink). Their catalogue lines go through
  `cli::coreout` (`include/cli/table_core_output.hpp`): to the caller's sink
  when given, else to a host the CLI registers in `cmd_commit.cpp` (cmdout,
  so the console is unchanged), else `std::cout` in the default locale.
  `cmd_commit.cpp` and `cmd_rollback.cpp` keep argument parsing, the
  work-area lookup and the SET TALK / SET INDEXTXN reads. The core list gains
  those three files plus `table_state.cpp`, `group_log.cpp` and
  `help/helpdata_messages.cpp`; `common/path_state.cpp` stays in the driver's
  session library. New driver test `odbc_commit_core`
  (`bindings/odbc/tests/commit_core_test.cpp`), the first program with no
  shell to link and run these bodies: commit_one, rollback_slot and a
  one-member commit_group, every line to the sink and none to stdout, 6/6.
  Found while writing it: `commit_group` needs the SYS path slot for the
  group log and aborts at the decision without it; the test sets one, and the
  driver connection needs its own in 3e-3. Gates over both steps,
  `20261204_aif177_wm3e2b/`: journal 121/121, SQLSEL 18 pass (identical to
  `_isodate` apart from banner), date-forms probe identical to `_isodate`,
  curated PASS, CTest 50/50 (driver sub-build 4/4), ODBC inspection 93 PASS.
- **WM-3e-3 done** (2026-12-04 PT, review-needed until committed; owner
  "go"). The SQL DML and transaction path in `sqlsel_statement.cpp` is no
  longer `#ifndef SQLSEL_CORE_ONLY`: the driver compiles it. What it reached
  outside itself now goes through the current `DmlContext`: the default
  context carries the CLI's hook table and workspace resolver, exactly as
  before; a context made with the new
  `sqlsel::create_dml_context(resolver, out)` resolves table names with its
  caller's resolver, prints its SQLSEL and commit lines to `out` (null:
  recorded in the StatementResult only), and is run with the new
  `sqlsel::execute_dml_statement(context, statement)`. Two hooks join the CLI
  table (`sql_mode`, `index_txn`); BEGIN needs SET MODE SQL only in the CLI.
  The core list gains `field_constraints.cpp`, `rule_catalog.cpp` and
  `unique_registry.cpp`.
  - Found while writing the test: the commit's table fence and record locks
    were taken as the PROCESS owner while the DML had fenced the table as the
    CONTEXT's owner, so every commit from a created context refused itself
    ("insert table lock refused (lock exists)"). New
    `xbase::locks::set_acting_owner` (thread-local; null = the process owner):
    `DmlContextScope` makes a created context's owner the thread's acting
    owner for the statement. The CLI never sets it.
  - New driver test `odbc_dml_context` (`bindings/odbc/tests/
    dml_context_test.cpp`): two contexts as two connections, no shell, 7/7 --
    autocommit lands in its own table only; BEGIN stages in its own context;
    COMMIT lands; ROLLBACK discards; an unknown table is refused; on ONE table
    the second context's write is refused while the first holds it, and the
    first's COMMIT then lands; nothing reaches stdout.
  - Not changed, named: a created context's unknown-table refusal still says
    "not open in the current workspace"; the driver does not yet call
    `execute_dml_statement` (its SQLExecDirect path stays read-only until
    WM-7, driver write mode, which follows WM-4/5/6);
    each connection must name a SYS directory for group commits.
  - Gates, `20261204_aif177_wm3e3/`: journal 121/121, SQLSEL 18 pass
    (identical to `_wm3e2b` apart from banner), date-forms probe identical,
    curated PASS, CTest 50/50, driver ctest 5/5, ODBC inspection 93 PASS.
- **WM-4a done** (2026-12-04 PT, review-needed until committed; owner "1":
  WM-4 in the order this doc gives). History mode made sound (s4.5 defects 1
  and 2; defect 3, the statement mark, is WM-4b).
  - The buffer's write priority is now a 64-bit write sequence
    (`ChangeEntry::priority`, `TableBuffer::next_priority` and
    `add_change`'s return are `std::uint64_t`). It counts 1, 2, 3, ... and
    does not wrap; 0 still means unset. Every reader that ranks entries
    (COMMIT's fold in `table_commit_core.cpp`, read-your-own-writes in
    `tuple_builder.cpp`, `table_object.cpp`) and every caller that journals
    the assigned value takes the wider type.
  - Capacity counts records, not writes: a write to a record the buffer
    already holds consumes no capacity in either mode. The distinct-record
    count is taken only once the entry count reaches the limit.
  - No journal format change: the redo line already wrote the priority as a
    decimal number, and recovery replays in append order.
  - Proof: the OW13 probe, rerun as
    `20261204_aif177_wm4a/wm4a_history_300_probe.dts`, now commits **300**
    (255 before; `run1_history_300.txt`). Three markers join
    `dottalkpp_table_state_store_test` (15/15): 300 writes get sequences
    1..300 with the newest ranked highest; one record takes more writes than
    the record limit; at the limit a new record is refused and a known one is
    not.
  - Gates, `20261204_aif177_wm4a/`: journal 121/121, SQLSEL 18 pass
    (identical to `_wm3e3` apart from banner and verse), date-forms probe
    identical, curated PASS, CTest 50/50, driver ctest 5/5, ODBC inspection
    93 PASS. No spec grades the `TABLE BUFFER DUMP` `seq=` or `next_seq:`
    lines.
- **WM-4b done** (2026-12-05 PT, review-needed until committed; owner "green
  go"). Statement savepoints (OW6, s4.4) on the history mode 4a made sound.
  - SQL transactions run with history ON: enlistment sets it (it used to set
    it OFF) and release restores the prior setting.
  - `stage_dml_rows` takes the mark before the first write: the target
    member's next write sequence and the redo log's length (new
    `journal_mark` / `journal_truncate_to` in `table_state.cpp`; the cut is
    `_chsize_s` on Windows, `ftruncate` elsewhere, and restores the log's
    change count so the C marker stays right). On a staging failure the
    buffer drops every entry from the mark on (`TableBuffer::drop_from`), the
    log is cut back, the dirty flag is restored, and in an explicit
    transaction the refusal is followed by "SQLSEL: the statement was undone;
    the transaction is still open." An autocommit still rolls back its own
    scope, as before. If the mark cannot be honoured (not history mode, no
    log length, the cut refused) the transaction is rolled back as before.
  - Capacity is now a statement failure counted in records: "transaction
    would exceed 10000 buffered changes for <table path>; commit and continue
    in a new transaction" (HY000), with the transaction intact.
  - Read-your-own-writes in SQL DML folds a record's history entries the way
    COMMIT does (new `TableBuffer::fold_record`). Without it the second of two
    UPDATEs to one row read the first entry only and matched nothing.
  - `ROLLBACK: discarded N change(s)` counts records, not entries
    (`discard_slot`). With history ON one staged row in three fields holds
    three entries, and the first gate run showed SQLSEL_DML's "discarded 3"
    become 7. Counting records restores the CLI transcripts; in snapshot mode
    the two counts were always equal. A native `TABLE BUFFER HISTORY ON`
    session's ROLLBACK now reports records where it reported writes; no spec
    grades that.
  - No SQLSEL spec grades the old whole-transaction rollback inside an
    explicit transaction: every graded "transaction rolled back --" line is an
    autocommit refusal, and those are unchanged.
  - Tests: `dottalkpp_table_state_store_test` 17/17 (H4 `drop_from` removes
    exactly the statement's writes; H5 the log is cut to its marked length
    and the next line lands after it). `odbc_dml_context` 9/9 (D8 a capacity
    failure inside a transaction keeps the earlier INSERT and COMMIT lands
    it; D9 two UPDATEs of one row in a transaction, the second reading the
    first, commit the final value).
  - Gates, `20261204_aif177_wm4b/`: journal 121/121, SQLSEL 18 pass (identical to `_wm4a` apart from banner and verse, after the count fix), date-forms probe identical, curated PASS, CTest 50/50, driver ctest 5/5, ODBC inspection 93 PASS.
- **WM-4c done** (2026-12-05 PT, review-needed until committed; owner
  "done" on 4b, which opened 4c). The commit-failure policy (OW5, s4.3) is a property of
  the context: `DmlContext::on_commit_failure`, `Hold` or `RollBack`. The
  default (CLI) context holds, as F11 always did, and its specs are
  unchanged. Every created context rolls back.
  - Under RollBack, a commit that reaches no decision rolls the transaction
    back and reports "...; the transaction was rolled back". The SQLSTATE is
    40001 when the group stopped because a member's commit fence was refused
    (new `GroupCommitResult::contention`, set in pass 1 when the insert table
    lock is refused), and HY000 for anything else (a trigger veto, a journal
    or decision-row failure). So 40001 from a created context always means
    rolled back and retryable.
  - Ruling D2: in a manual transaction under RollBack, a refused enlistment
    lock (another context holds the table) rolls the whole transaction back
    too, and says so.
  - The CLI's COMMIT and autocommit refusals now carry the code
    `commit_sql_transaction` reports instead of a fixed HY000. Under Hold the
    group's contention flag is not read, so CLI codes and text are unchanged.
  - Tests: `odbc_dml_context` 11/11. D10: B stages a row in its own table,
    then its INSERT into a table A holds is refused 40001 with "the
    transaction was rolled back", B's transaction is over and its own row
    never reached disk. D11: A's COMMIT meets a table fence held by a foreign
    owner, is refused 40001, the transaction is over, and nothing reached
    disk.
  - Gates, `20261205_aif177_wm4c/`: journal 121/121, SQLSEL 18 pass
    (identical to `_wm4b` apart from banner and verse), date-forms probe
    identical, curated PASS, CTest 50/50, driver ctest 5/5, ODBC inspection
    93 PASS.
  - WM-4 is complete. Next on the critical path: WM-5 and WM-6, then WM-7
    (driver write mode).
- **WM-5 done** (2026-12-05 PT, review-needed until committed; owner "green -
  go", then option 1 on the spec question). D3: a SELECT inside a SQL
  transaction sees that transaction's own staged rows, in the CLI as well as
  in a created context (owner ruling, option 1: one rule, as standard SQL;
  option 2, driver only, was declined). Closes F13.
  - One reader, `materialize_join_source`, now folds the current context's
    staged rows into what it reads (new `overlay_staged_rows`, the fold
    `materialize_dml_source` used to do alone): staged values replace stored
    ones, staged deletes drop the row, staged inserts are appended. A table
    not enlisted in the current context's transaction -- every read outside
    one -- is returned untouched, so `SQLSEL_BUFFER_VIS` and every other
    spec outside a transaction are unchanged. For a host that decodes what
    it reads (the driver) the staged value is decoded the same way.
  - Single-table SELECT: when its table has staged rows
    (`table_has_staged_changes`), it reads that table once through the
    reader above and runs the same WHERE (subqueries included), ORDER BY,
    LIMIT, DISTINCT and COUNT(*) over those rows; the result and its LIMIT /
    ORDER BY lines are shared with the file scan. Aggregates, expression
    projections, subqueries and set operations all start from this SELECT,
    so they see the rows too.
  - JOIN: multi-join chains already read through `materialize_join_source`.
    A two-table INNER, LEFT or CROSS JOIN over a table with staged rows now
    runs through the multi-join executor (it accepts one JOIN for this).
    RIGHT and FULL exist only in the two-table executor, which reads the
    file, so over staged rows they are refused (0A000, "use INNER, LEFT or
    CROSS, or COMMIT first") rather than answered from committed data.
  - The spec change the owner approved: SQLSEL_DML block S2 (a SELECT
    between BEGIN and ROLLBACK) pinned the committed view. Its SQLite
    reference O2 now runs the same transaction inside SQLite (BEGIN, the
    three writes, the SELECT, ROLLBACK), so SQLite's own read-your-own-writes
    is the reference; S2 now shows `1 ROLLED` and `4 TEMP`, and S3, after the
    rollback, still shows committed rows. The script's header and comments
    say so. NOT YET CHANGED: the spec's catalogue entry in
    `src/cli/cmd_regression.cpp` still lists "committed-view SELECT during a
    transaction" among what the validator pins. That file carries another
    session's uncommitted edits, and a whole-file `git add` would take them;
    the wording fix waits until that work is committed.
  - For WM-7: the driver's SELECT runs through `sqlsel::execute_select`
    (`bindings/odbc/src/session.cpp`), not under the connection's
    `DmlContextScope`, so it would not see that connection's staged rows.
    WM-7 must run the SELECT inside the scope, as `execute_dml_statement`
    runs DML.
  - Proof: `20261205_aif177_wm5/wm5_staged_select_probe.dts`
    (`run1_staged_select.txt`): inside BEGIN, the S2 shape shows the staged
    update, insert and delete; WHERE, COUNT(*), SUM, an INNER JOIN and an
    unrelated table all see them; RIGHT JOIN is refused; after ROLLBACK the
    committed rows return.
  - Gates, `20261205_aif177_wm5/`: journal 121/121, SQLSEL 18 pass with
    SQLSEL_DML's oracle 6/6 (transcript identical to `_wm4c` apart from
    banner, verse, and the S2 / O2 rows above), date-forms probe identical,
    curated PASS, CTest 50/50, driver ctest 5/5, ODBC inspection 93 PASS.
- **WM-6 done** (2026-12-05 PT, review-needed until committed; owner "green -
  go"). The lock ladder, OW4 option A (s5.2). Changes `xbase_locks` (AIF-150
  protocol, owner `member.derald`).
  - Enlistment takes a **write-intent** table lock
    (`try_lock_table_intent`): the lock body carries `kind=intent`, written
    before the `owner=` line so a reader that catches the file half written
    and still finds an owner has seen the kind too. Toward writers it is the
    table lock it was: another owner's table lock, intent lock or record lock
    is refused. Toward readers it is new: reader leases may still be taken,
    and leases already held do not stop the intent lock. An own lock of
    either kind is re-entrant and keeps its kind, so a table the CLI fenced
    with LOCK TABLE before BEGIN stays fenced from readers.
  - **Commit-pending is a sidecar, not a rewritten body** (a deviation from
    s5.2's "pending=1 in its lock body", recorded here). `commit_sql_transaction`
    calls `try_mark_commit_pending` for every member BEFORE `commit_group`,
    so before any prepare marker. It publishes `<table>.lock.pending`, then
    looks for foreign reader leases. A sidecar is created atomically
    (CREATE_NEW / O_EXCL); rewriting a live lock body in place could be read
    half written. The name sits in the `<table>.lock.` namespace on purpose:
    reader leases already refuse any foreign sidecar there that is not a
    lease, so the reader side needed no new check, and `lock_cleanup` already
    reclaims a dead owner's sidecar there. Publish-then-check on both sides
    means a reader and a committer can both be refused, never both admitted.
  - A lease found: the pending sidecar is removed, and the commit is refused
    with 40001. A created context (RollBack) rolls the transaction back and
    says so; the CLI (Hold) keeps it open, as every other refused commit does.
    Another owner holding the table lock is also 40001 (WM-4c's D11 shape);
    a lock that is gone or unreadable is HY000. The marks are cleared however
    `commit_sql_transaction` leaves, and `unlock_table` removes an owner's
    pending sidecar before its table lock.
  - Single-table SELECT holds a reader lease for the statement, as a JOIN does
    (closes F6). A writer that has started to commit refuses it (40001,
    "SQLSEL: read refused -- ..."); a writer that is only staging admits it;
    another owner's plain table lock (LOCK TABLE, APPEND's fence) refuses it,
    where before the SELECT read under it. Nothing is printed when the lease
    is granted, so every SQLSEL transcript is unchanged. Cost: one sidecar
    create and delete and one directory scan per statement, as a JOIN already
    pays. `select_context.hpp`'s "single-table SELECT remains unlocked" is
    corrected.
  - `LOCK STATUS` appends " -- write intent", " -- commit pending" or both to
    the table owner; `LOCK WHO` prints a `LOCK table:` line above the reader
    lines when the table lock is an intent lock. An ordinary table lock
    prints exactly as before.
  - NOT CHANGED, and still open: a native CLI `COMMIT` outside a SQL
    transaction takes record locks one at a time and no pending mark, so a
    JOIN reader can still arrive between two records, and the next record
    lock is then refused (a partial commit). CLI xBase navigation takes no
    lease at all (s5.2 item 7). Both belong to the WAL lane, not to this step.
  - Tests. `dottalkpp_lock_protocol_test`: G7, the ladder in one process with
    separate owners (intent admits readers and refuses three writer paths;
    pending refused while a lease is held and leaves no sidecar; granted, it
    refuses a new reader as contention; clearing admits readers again; unlock
    removes both files), and G8, two processes released by one start gate for
    16 rounds, a reader against a committer that holds an intent lock and
    marks it pending: never both admitted, no sidecar left. 25 consecutive
    runs green. `odbc_dml_context` 15/15: D12 a SELECT under another owner is
    admitted while A stages in the same table; D13 a lease held when A
    commits refuses the commit 40001, rolled back, nothing on disk, no
    sidecar left; D14 with no reader the commit lands and leaves no sidecar;
    D15 a plain foreign table lock refuses a single-table SELECT 40001.
  - Proof: `20261205_aif177_wm6/wm6_lock_ladder_probe.dts`
    (`run1_lock_ladder.txt`): inside BEGIN, LOCK STATUS and LOCK WHO show the
    write-intent lock; the SELECT sees the staged row; after COMMIT the table
    is unlocked.
  - Gates, `20261205_aif177_wm6/`: journal 121/121, SQLSEL 18 pass
    (transcript identical to `_wm5` apart from the build header and verse),
    date-forms probe identical, curated 39 run 0 failed, CTest 50/50, driver
    ctest 5/5, ODBC inspection 93 PASS.
  - Next on the critical path: WM-7, driver write mode. It must run the
    driver's SELECT inside the connection's `DmlContextScope` (WM-5 note) so
    that SELECT sees its own staged rows; its reader lease then belongs to
    the connection's owner and is "mine" against that connection's intent
    lock.
- **WM-7a done** (2026-12-05 PT, review-needed until committed; owner "green
  go"). Driver write mode, first of three commits: autocommit writes. WM-7b
  (manual transactions) and WM-7c (recovery on open, s10) follow.
  - **Access (OW2).** The connection string takes `ACCESS=READONLY|READWRITE`
    (default READONLY; any other value, or the key twice, is refused like any
    unknown option). The completed connection string echoes
    `ACCESS=READWRITE;`. `SQL_ATTR_ACCESS_MODE` may always tighten a
    connection to read-only; it may loosen only as far as the connection
    string allowed, otherwise `01S02` as before. `SQL_DATA_SOURCE_READ_ONLY`
    answers per connection (N only when it is effectively read-write).
  - **DML on a read-only connection is `25006`** (s12), checked before the
    statement reaches the core. **This changes graded behaviour**: before
    WM-7 the driver refused all DML with `0A000`. Changed to the ruled state:
    `connection_test.cpp` (the DML diagnostic, and "prepared DML": a DELETE
    now prepares and its execution is refused `25006`), and the inspection
    probes `guard.insert`, `guard.update`, `guard.delete` (now `25006`) and
    `prepare.dml-refused` (now `SQL_ERROR` with `25006` at execute).
  - **DML through `SQLExecDirect` and `SQLPrepare`.** `SQLPrepare` accepts
    SELECT, INSERT, UPDATE and DELETE; markers are rendered as for SELECT.
    `SQLRowCount` is the exact count of the last INSERT, UPDATE or DELETE on
    that statement, and stays -1 after a SELECT. A core warning (a committed
    transaction whose apply did not finish) becomes `01000` with
    `SQL_SUCCESS_WITH_INFO`; the core's progress lines are not diagnostics.
  - **One DML context per read-write connection** (OW1, OW3): its own lock
    owner, buffers, journals and transaction. Outside a transaction each
    statement is its own (autocommit). The connection's SELECT runs inside
    the same context (`DmlContextScope`) and its reader leases are taken as
    the connection's owner, so the WM-6 intent lock never refuses its own
    connection, and a SELECT inside a WM-7b transaction will see staged rows
    (D3).
  - **Tables are reopened per statement.** `DbArea` has no header refresh, so
    a table this connection opened would keep the record count it saw first
    and miss another connection's appends. Each statement now drops the
    connection's cached read-only scans, and, between transactions, closes
    and reopens each table it holds for writing **in place** (the DML
    context numbers areas by address, so the `DbArea` must not move). Cost:
    one reopen per held table per statement. Inside a transaction (WM-7b)
    enlisted tables are left alone.
  - **Gates.** OW10: a table whose version byte is not x64 is refused `0A000`
    "Table <t> is not an x64 table; dBASE, FoxPro and VFP tables are
    read-only over ODBC"; the version is read through a read-only open, so a
    foreign table is never opened for writing at all. OW8 (memo column named
    by INSERT or UPDATE, `0A000`) and D4 (UPDATE or DELETE without WHERE,
    `0A000`) come from the core unchanged; DELETE of a row with a memo is
    allowed. OW11: BEGIN, COMMIT, ROLLBACK, START, END, SAVEPOINT and RELEASE
    as SQL text are `0A000` "use SQLEndTran or SQL_ATTR_AUTOCOMMIT". OW12: a
    data root that is a UNC path or a drive the OS reports as remote refuses
    DML with `HY000` (reads unchanged). A second statement stacked after `;`
    is `0A000` "One statement per call".
  - **Where the commit decision is recorded (a choice made here, needs the
    owner's review).** A commit's group decision is a row in `GROUPS.dbf`
    under the engine's SYS slot, and recovery of a P-marked journal asks that
    log (`table_state.cpp`): absent means presumed abort, and the journal is
    discarded. The driver never set SYS, so every commit failed at the
    decision ("the SYS path slot is not set"). Rule chosen: the nearest
    folder at or above DATABASE whose `sys` holds an engine SYS table
    (`GROUPS.dbf` or `WORKSPACES.dbf`) is the data root, and its `sys` is
    used; with none, `DATABASE/sys` is created on the first commit. So a
    driver pointed at `dottalkpp/data/DBF` and the CLI running over
    `dottalkpp/data` record decisions in the same log, and CLI recovery of a
    crashed driver commit finds them. The slot is process-wide; the driver's
    global lock serializes connections, and each statement sets it for its
    own tree and restores it afterwards.
  - **Values (OW9), measured through the driver:** NULL into a declared-NULL
    field stores NULL; NULL into a field not declared NULL is `23000`; `''`
    into C stores blank; `''` into N is `22018`; text wider than the field
    is `22001` with no truncation; a number too large for N(12,2) is `22003`.
    Not yet probed: more decimals than the field (`01S07`), `''` into D
    (`22007`), the D1 blank-as-NULL round trip.
  - **Still advertised as before, fixed in WM-7b:** `SQL_DBMS_NAME` still
    says "read-only", `SQL_TXN_CAPABLE` is still `SQL_TC_NONE`, and
    `SQL_ATTR_AUTOCOMMIT` off is still refused (`attr.autocommit-off-refused`).
    s12.1 lands with the transactions it describes.
  - **Harness.** A new probe kind `dml`: it copies the probe's tables, with
    every sidecar, to a scratch folder of its own beside the fixtures (so
    the fixture byte guard still covers every read probe), connects there
    with `ACCESS=READWRITE`, runs `Steps` in order (SQL, `ATTR:` or `INFO:`),
    judges the last one by its return code and `SQLRowCount`, then reads the
    result back on a fresh read-only connection (`CheckSql`). New Want keys
    `CheckRows` and `TableBytes` (changed / unchanged). New fixtures
    `t_dbase` (dBASE III) and `t_vfp` (VFP). 26 `write.*` probes;
    `write.network-share` reaches the scratch folder through the local admin
    share (`\\localhost\D$\...`) and skips when that share is off.
  - Gates, `20261205_aif177_wm7a/`: journal 121/121, SQLSEL 18 pass (transcript identical to `_wm6` apart from the build header and verse), date-forms probe identical, curated 39 run 0 failed, CTest 50/50, driver ctest 5/5, ODBC inspection 119 PASS (93 before, plus 26 `write.*`).
- **WM-7b done** (2026-12-05 PT, review-needed until committed; owner "green
  -- go"). Manual transactions over ODBC, s4.2 as written.
  - `SQL_ATTR_AUTOCOMMIT` off is accepted (before or after connecting) and
    reads back. No transaction starts then; the first DML statement begins
    one in the connection's context, and SELECTs before it read committed
    truth. Back on with a transaction open commits it first; a commit that
    fails was rolled back (OW5) and `SQLSetConnectAttr` returns the error.
    A read-only connection may switch to manual mode; its DML is still
    `25006`.
  - `SQLEndTran` is exported and advertised. On a connection: COMMIT or
    ROLLBACK through the context, with the commit's own diagnostics (`40001`
    or `HY000` after OW5's rollback, `01000` with `SQL_SUCCESS_WITH_INFO`
    when a decided commit's apply did not finish); nothing open is a
    successful no-op. On an environment: each connected connection in it,
    each its own transaction (no two-phase commit across connections); any
    failure makes the call `SQL_ERROR` with that connection's diagnostic.
  - `SQLDisconnect` with a transaction open is `25000` and the connection
    stays. A session destroyed with a transaction open (the driver unloading,
    an environment torn down) rolls it back: a created context does not do
    that itself, and its intent locks and journals would otherwise outlive it
    in the process. A crash is presumed abort, as before.
  - `SQL_ATTR_TXN_ISOLATION`: reads `SQL_TXN_READ_COMMITTED`; setting it is
    accepted, `READ_UNCOMMITTED` is substituted (`01S02`), `REPEATABLE_READ`
    and `SERIALIZABLE` are `HYC00`, and any change while a transaction is
    open is `HY011`.
  - s12.1 advertised: `SQL_TXN_CAPABLE` = `SQL_TC_DML`;
    `SQL_DEFAULT_TXN_ISOLATION` and `SQL_TXN_ISOLATION_OPTION` =
    `SQL_TXN_READ_COMMITTED`; `SQL_MULTIPLE_ACTIVE_TXN` = Y;
    `SQL_INSERT_STATEMENT` = `SQL_IS_INSERT_LITERALS`; `SQL_DBMS_NAME` loses
    "read-only" ("x64base experimental SQL"). Cursor commit and rollback
    behaviour stays `SQL_CB_PRESERVE`, now proven by `txn.cursor-preserved`.
  - **Tables reopen lazily now** (changes WM-7a's eager reopen). A write
    table is reopened in place the first time a statement, or a transaction,
    names it, and not again inside that transaction: once enlisted it must
    keep its state. WM-7a reopened every held table between statements but
    none inside a transaction, so a table first touched in the middle of a
    transaction would have kept a stale record count. A connection's SELECT
    reads a write table through its `DbArea` (and so sees staged rows) only
    when the open transaction has touched it; otherwise it reads fresh, as a
    read-only connection does.
  - **Changes graded behaviour:** `connection_test.cpp` asserted that
    autocommit off is refused; it now asserts that it is accepted, reads
    back OFF and switches back on, and takes its HY-class diagnostic from a
    SERIALIZABLE request instead. Probe `attr.autocommit-off-refused` (id
    kept so the report shows the change) now wants `SQL_SUCCESS` and readback
    0.
  - **Found, not changed:** writes are subject to the engine's bootstrap
    field constraints (`field_constraints.cpp`), which apply by field NAME to
    every table: STATUS must be A, I or S; STATE two upper-case letters;
    PRICE, AMOUNT and BALANCE at least 0; GPA 0 to 4; AGE and DRIVER_AGE at
    least 16. Over ODBC a violation is `23000`. The fixture `orders` holds
    STATUS values such as CONFIRMED, which no write could now store. The CLI
    behaves the same; this belongs to whoever owns that catalog, and the
    contract doc (WM-13) must say it.
    **Resolved 2026-12-09 (AIF-184 P5):** the name-keyed catalog is retired.
    Rules now come only from the table's own database
    (`docs/maintenance/FIELD_RULES_PER_DATABASE_SCOPING_V1.md`), so `orders`
    can store CONFIRMED unless its database binds STATUS.
  - Harness: `dml` steps gained `ENDTRAN:`, `DISCONNECT`, `PEEK:` (a second,
    read-only connection), `OTHER:` (a second, read-write connection),
    `INFO16:` / `INFO32:` and a `TRY:` prefix; a SELECT step's row count is
    the rows it fetched. The harness rolls back a transaction a probe left
    open before disconnecting. 18 `txn.*` probes and 3 `lock.*` probes:
    `lock.two-conn-one-process` (the second writer gets `40001`, its
    autocommit statement rolled back), `lock.first-writer-untouched`,
    `lock.reader-during-staging`. A reader that holds a lease while another
    connection commits needs two processes; that interleaving is proven
    below the driver by WM-6's G8 and D13, not by a probe yet.
  - Gates, `20261205_aif177_wm7b/`: journal 121/121, SQLSEL 18 pass (transcript identical to `_wm7a` apart from the build header and verse), date-forms probe identical, curated 39 run 0 failed, CTest 50/50, driver ctest 5/5, ODBC inspection 140 PASS (119 before, plus 21 `txn.*` and `lock.*`).
- **WM-7c done** (2026-12-05 PT, review-needed until committed; owner "green,
  go"). Recovery on open, s10 (F14). WM-7 is complete with this step.
  - New in the core, read-only: `inspect_table_buffer_journal(dbf_path)`
    (`table_state.cpp`, AIF-178's file; no existing path changed) says what
    an opener that must not replay needs to know about `<dbf>.tbj`. None: no
    log, or one that never reached a decision (no C; a P the group log did
    not decide, which recovery would discard as presumed abort). InProgress:
    the log's writer is alive (this process, or another whose journal lock
    is live), so its transaction is still staging or applying and the WM-6
    locks govern readers. NeedsRecovery: a decided transaction no live
    writer will finish, or a log shape recovery refuses. Liveness is tested
    the way recovery tests it, by taking the journal's owner lock and giving
    it back.
  - The session settles a table before its first read or write in a
    statement (catalog calls read the header only and are not gated). A
    read-write connection replays a NeedsRecovery journal with
    `recover_table_buffer_journal`, as the CLI's `USE` does, in the
    connection's context and SYS; recovery's own report lines (written to
    stdout for the CLI) are captured, not sent to the host application. A
    foreign-format table is not replayed (OW10). If the log is still there
    afterwards (a version this build refuses, a partial replay), the
    statement is refused `HY000` "has a committed transaction that could not
    be applied here; open it in the CLI to see why".
  - A read-only connection refuses a NeedsRecovery table with `HY000` "Table
    <t> has a committed transaction not yet applied; open it once read-write
    or in the CLI to recover". It never returns the pre-commit rows as
    current and writes no table bytes (the fixture byte guard covers it).
  - A read-only connection now finds its data tree's SYS as a read-write one
    does (WM-7a's rule), because whether a P journal was decided is in that
    SYS's group log.
  - Cost: one `exists` check per table per statement when no journal is
    present, the common case.
  - Probes, on three new fixtures that carry a journal written the way the
    journal version gate forges them: `journal.readonly-refused`,
    `journal.readwrite-recovers` (and a fresh read-only connection then reads
    the committed row), `journal.recovered-before-write`,
    `journal.presumed-abort-readable` (a P with no decision row) and
    `journal.r3-kept-log` (a TBJ9 log: kept, refused `HY000`). A live writer's
    journal not refusing a reader is already shown by `txn.no-dirty-read`.
    Not probed: `journal.r2-foreign-owner` (needs a live foreign journal
    lock; covered by WM-1's journal gate arms) and the crash probes, which
    are WM-9's with the test-only crash hook.
  - Gates, `20261205_aif177_wm7c/`: journal 121/121, SQLSEL 18 pass (transcript identical to `_wm7b` apart from the build header and verse), date-forms probe identical, curated 39 run 0 failed, CTest 50/50, driver ctest 5/5, ODBC inspection 145 PASS (140 before, plus 5 `journal.*`).
- **WM-8a done** (2026-12-05 PT, review-needed until committed; owner "wm-8").
  CNX keeps every tag current on a record write (s7.0 item 2, OW7 "gold"). A
  CLI fix the ODBC work found; the driver needs it because an ODBC connection
  usually has no active order.
  - Cause: `IndexManager::capture_delete_snapshot_for_current_record`
    (`src/xindex/index_manager.cpp`) captured every tag for CDX/LMDB but only
    the ACTIVE tag for CNX, so `apply_replace_snapshot` maintained one tag and
    left the rest wrong with no message. `CnxBackend::upsert`/`erase` already
    work on whichever tag is selected.
  - Fix: for a CNX backend the capture walks `listTags()`, switching to each
    tag in turn as the CDX arm does. Every caller of the snapshot pair gets it
    at once: direct REPLACE and CALCWRITE (through `index_hooks`), REPLACE_MULTI,
    and the buffered COMMIT apply. Only tags whose key moved are written (the
    existing diff). No other file changed.
  - Measured before and after on the OW7 probes (Windows MSVC Release):
    `wm_cnx_two_tag_indextxn_probe.dts` D1 (direct REPLACE of a non-active tag)
    and B2 (buffered COMMIT, SET INDEXTXN ON, non-active tag) were `.F.` and are
    `.T.`; `wm_cnx_two_tag_probe.dts` and `wm_index_realtime_probe.dts` are
    otherwise unchanged (INX keeps its per-session re-sort, as ruled).
  - Guard: CTest `dottalkpp_cnx_every_tag_test`
    (`src/tests/cnx_every_tag_test.cmake`), x64 and VFP, two tags, each edit
    on the tag that is not the order: direct REPLACE, buffered UPDATE and APPEND
    with SET INDEXTXN ON, then a reopen that reads the saved container. 12 of 12
    green; red on the build before the fix (first failure at the direct edit,
    10 of 12 `.F.`).
  - Not changed: a CNX tag over an expression (no single field) gets an empty
    key and is skipped, as the active tag already was. CNX tags are field tags
    today (`CNX ADDTAG <field>`).
  - Gates, `20261205_aif177_wm8a/`: journal 121/121, SQLSEL 18 pass (transcript identical to `_wm7c` apart from the build header and verse), curated 39 run 0 failed, CTest 51/51 (50 before, plus `dottalkpp_cnx_every_tag_test`), driver ctest 5/5, ODBC inspection 145 PASS.
- **WM-8b done** (2026-12-05 PT, review-needed until committed; owner "green"
  on WM-8a). The driver maintains an x64 table's bound CNX (s7.1, s7.0 item 1,
  s7.3).
  - Build (s7.1): `bindings/odbc/CMakeLists.txt` builds `src/xindex` the
    LEGACY way, `DOTTALK_HAS_XINDEX=1 DOTTALK_WITH_INDEX=0`, so
    `lmdb_backend.cpp` drops out and nothing links LMDB. In the core-only
    build (`SQLSEL_CORE_ONLY`) `table_commit_core.cpp` leaves out the shell's
    REBUILD and REINDEX commands and the order-navigation reconcile; the
    driver has no order state, and an active order the commit did not maintain
    there is reported as the finalize failure it is, never as success.
  - Found on the way: `include/xindex/cdx_backend.hpp` switched the LMDB
    backend on whenever `lmdb.h` was visible. A machine-wide vcpkg MSBuild
    integration makes it visible to every project and auto-links `lmdb.lib`,
    so the first LEGACY driver build linked LMDB and then failed to load
    ("lmdb.dll is not found", every driver test 0xc0000135). The header now
    asks `DOTTALK_WITH_INDEX && __has_include(<lmdb.h>)`: the build mode
    decides. The CLI's LMDB mode defines it as 1, so nothing changes there;
    the driver DLL's import table no longer names `lmdb.dll` (`dumpbin
    /dependents`).
  - Maintenance: a created DML context (every ODBC connection's) maintains the
    indexes attached to its areas at commit (`DmlContext::maintain_indexes`,
    the CLI context still asks SET INDEXTXN). That is the CLI's INDEXTXN ON
    path: before and after snapshots per record, every CNX tag (WM-8a), then
    `saveIndex` before the decision row. An interrupted save leaves
    `CNX_HDRF_DIRTY` set and every opener rebuilds before trusting it, which is
    the persistent mark of s7.3 rule 3 for CNX.
  - Binding (s7.3 rule 5): when the driver opens a table for writing, it
    attaches `<table>.cnx` from, in order, the table's folder, an `indexes`
    folder beside it, `<data root>/indexes`, and `<data root>/indexes/<the
    table's folder below <data root>/dbf>` (the CLI's INDEXES slot and its SET
    PATH mirror). First found wins, as USE's auto-attach does. A CNX anywhere
    else is not bound and is not maintained. Reopening a table for a new
    statement or transaction reads its CNX again.
  - A bound CNX that cannot be opened is refused `HY000` "Table <t> has an
    index that could not be opened for maintenance (<file>); rebuild it in the
    CLI", and nothing is written: rows written past it would leave another
    process's SEEK wrong with no message (F7).
  - The engine's index code reports on stdout, for the CLI. The driver keeps
    that output (`QuietStdout`, under the driver's global lock) so it never
    reaches the host application.
  - Harness: the fixture generator builds `t_ix` (ID, NAME; `t_ix.cnx` beside
    it, tags NAME and ID, made as CNX CREATE / ADDTAG / REBUILD make one) and
    `t_ixbad` (a `.cnx` that is not a container), and gains
    `--cnx-order <dbf> <cnx> <TAG> <FIELD>`, which reads a tag's order from
    the file (or says DIRTY). A dml probe's `IndexCheck=@('TAG:FIELD', ...)`
    runs it after the connection closes; Want key `IndexOrder`.
  - Probes: `index.insert-every-tag`, `index.update-key`,
    `index.update-other-tag`, `index.delete`, `index.manual-commit` (one
    maintenance at SQLEndTran for every statement), `index.manual-rollback`
    (table and index unchanged), `index.unopenable-refused`. Red with
    maintenance switched off (created contexts not maintaining): the five
    that move a key FAIL; the rollback and refusal probes do not depend on it.
  - Known, not changed: (1) a CLI session that already holds the same CNX in
    memory does not see the driver's edits until it reopens it, and its own
    save on close would write its older ordering over them. That is the
    existing rule for two processes on one CNX, not new with ODBC; s7.4's
    measurement and WM-9 take it further. (2) REBUILD keeps deleted records in
    a CNX order while per-record maintenance removes them (CLI and driver
    alike); SET DELETED hides them either way.
  - Gates, `20261205_aif177_wm8b/`: journal 121/121, SQLSEL 18 pass (transcript identical to `_wm8a` apart from the build header and verse), curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC inspection 152 PASS (145 before, plus 7 `index.*`).
- **WM-8c done** (2026-12-05 PT, review-needed until committed). Tables
  indexed in LMDB (s7.4), and the needs-rebuild mark (s7.3 rule 3). WM-8 is
  complete with this step.
  - Measured (`index.lmdb-cli-after-odbc-write`, Windows MSVC Release, the
    LMDB-mode CLI; `20261205_aif177_wm8c/lmdb_cli_after_foreign_write_probe.dts`,
    transcript `run1_lmdb_cli_after_foreign_write.txt`). An x64 table with an
    LMDB-backed CDX (tags SID, LNAME; BUILDLMDB), then rows changed by a writer
    that does not touch LMDB, then the LMDB CLI opens it again. The writer is
    the CLI itself under `USE ... NOINDEX`, which opens the table with no index
    attached and so writes exactly what the LEGACY driver wrote before this
    step: rows, no index. Result: the CLI attached the container without
    complaint, its LNAME order still started ANDERSON, MILLER (the new top
    row AAAAA was missing), `SEEK "AAAAA"` said "Not found.", and the SID
    order did not show the new SID 5. No message at any point. The AIF-110 /
    AIF-157 fingerprint checks layout (kind, version, record length, fields,
    schema hash), not content, so a row change passes it.
  - So s7.4's second branch: DML on a table with a bound `.cdx` is refused
    `0A000` "Table <t> is indexed in LMDB; ODBC writes will maintain it once
    LMDB is on in the driver", before any byte is written. A bound `.cdx` is
    found where WM-8b finds a CNX. Any disk `.cdx` counts: on disk it is the
    tag directory of an LMDB index (native CDX-V64 is for vRAM only), and the
    driver cannot see the LMDB slot to tell a built env from an unbuilt one.
    Reads are unaffected. This is the only index refusal besides an unopenable
    CNX (WM-8b), and WM-14 lifts it.
  - s7.3 rule 3, failure after the decision. For a CNX the save is part of
    each member's apply, after the group's decision row. A failure there
    already reaches the client as `SQL_SUCCESS_WITH_INFO` `01000` (the core's
    "the transaction COMMITTED; ..." warning, WM-4). What was missing is the
    persistent mark: recovery replays the unapplied rows with no index
    maintenance, so a CNX saved on close would be trusted and wrong. The
    session now closes each bound CNX after such a commit and sets its
    `CNX_HDRF_DIRTY` flag, and every opener rebuilds a dirty CNX before it
    serves an order. Not reachable without a fault inside the apply, so not
    probed here; WM-9's test-only crash hook is what can drive it, and a probe
    for it belongs there. **Probed in WM-9**: `index.rebuild-fails-after-decision`.
  - Probes: `index.lmdb-refused` (0A000, table bytes unchanged) and
    `index.lmdb-readable` (a read-write connection still reads it), on fixture
    `t_ixlmdb` (a table with a `.cdx` beside it).
  - Code landed in commit 36ce8405d together with WM-8b; this entry and the proof run follow it.
  - Gates, `20261205_aif177_wm8c/`: journal 121/121, SQLSEL 18 pass (transcript identical to `_wm8b` apart from the build header, verse and timings), curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC inspection 154 PASS (152 before, plus 2 `index.lmdb-*`).
- **WM-9 done** (2026-12-05 PT, review-needed until committed; owner "wm-9
  go"). Crash probes and the test-only crash hook (s10, s14 "Crash"). The
  probes found two CLI defects and one driver defect, all on the recovery
  path, all silent.
  - The hook. `src/cli/table_commit_core.cpp` has four test points, compiled
    only when `X64BASE_TEST_CRASH_HOOKS` is defined; everywhere else they are
    empty inlines. `X64BASE_ODBC_TEST_CRASH_AT` names one: `prepare` (every
    member's P record durable, no decision row), `decision` (decided, nothing
    applied), `apply-1` (the first record of the first member applied, the
    rest not), and `fail-index-save` (not a crash: the CNX save after the
    apply fails, s7.3 rule 3). A crash is `std::_Exit(86)`: no destructors, no
    flush, no lock release. `bindings/odbc` gets option
    `X64BASE_ODBC_TEST_HOOKS` (OFF); only the inspection harness's build turns
    it on. The shipped driver, `build/odbc-check` and the CLI carry none of it.
  - The crash child: `odbc_inspect_fixture --crash-write <database> <sql>`
    writes once through the driver's session layer, read-write, and dies at
    the armed point (exit 86), or exits 0 clean, 1 error, 2 warning. The
    harness kind `crash` runs it before the probe connects and records
    `ChildExit`.
  - Probes (fixture `t_ix`; the child renames rows 2 and 3 to `zulu`, which
    moves both in the NAME tag): `crash.before-decision` (presumed abort; the
    next connection sees the old rows and the old order),
    `crash.after-decision-readonly` (`HY000`, no replay),
    `crash.after-decision-recovers` (a read-write connection replays both rows
    and the CNX is marked for rebuild), `crash.mid-apply` (one row applied,
    one not; the whole transaction replays, and the next write rebuilds the
    CNX and then maintains it), `crash.stale-lock-reclaimed` (a writer that
    died holding its locks does not block the next one) and
    `index.rebuild-fails-after-decision` (child exit 2 = `01000`; the CNX is
    left DIRTY; the next write rebuilds it).
  - **Defect 1, driver: recovery left the CNX stale.** Measured red
    (`crash.after-decision-recovers`, NAME order `zulu,zulu,delta`, wanted
    `delta,zulu,zulu`). `settle_journal` replays rows with no index attached,
    so the bound CNX served the pre-commit positions, and nothing said so.
    Fix: a replay that applied rows sets the bound CNX's dirty flag (the WM-8c
    mark, reached by a crash).
  - **Defect 2, CLI: a committed driver transaction deleted by `USE`.**
    Measured red (`20261205_aif177_wm9/run1_run2_cli_after_driver_crash_RED.txt`,
    run1). A database folder outside the CLI's data root: the driver keeps its
    group log in that folder's `sys/` (s15.1 WM-7a, "Where the commit decision is
    recorded"), the CLI asked only its own SYS slot, found no decision row, and
    presumed abort deleted the journal. The committed rows were gone, with no
    message. Fix (`group_log` `is_committed(key, dbf_path)`): ask the SYS slot,
    then the catalog of the table's own data root, by the driver's rule. A key
    is minted from the writer's owner id and a counter, so a row found in
    either is that decision; absent from both is still presumed abort. Used by
    recovery and by `inspect_table_buffer_journal`. Still open: a CLI group
    commit on a table outside its data root writes its decision to the CLI's
    SYS, which the driver does not read; the same shape the other way round.
  - **Defect 3, CLI: `USE` recovery left the CNX stale.** Measured red (run2:
    recovered, then `SET ORDER TAG NAME` listed `zulu,zulu,delta`). The CLI's
    replay has the same no-index shape as the driver's. Fix in `cmd_use.cpp`:
    after a replay that applied rows, every `<table>.cnx` beside the table,
    in its `indexes/` folder, or under the INDEXES slots is marked for rebuild,
    and USE says so (`USE: t_ix.cnx marked for rebuild -- the recovered rows
    were written without it.`). Attaching it then prints `[CNX DIRTY] ...
    rebuilding` and the order is right (run3). An LMDB-backed CDX has the same
    exposure; it is refused for ODBC writes (WM-8c) and is WM-14's.
  - Gates, `20261205_aif177_wm9/`: journal 121/121, SQLSEL 18 pass (transcript identical to `_wm8c` apart from the verse and the scratch catalog name), curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC inspection 160 PASS (154 before, plus 5 `crash.*` and `index.rebuild-fails-after-decision`). Report `ODBC_INSPECTION_20261205-114436`.

- **WM-13 done** (2026-12-05 PT, review-needed until committed; owner "green
  -- go"). The first write release's documents: the contract section "Write
  mode (WM-1..WM-9)" in `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`
  (with a superseded-in-part note over the spike's read-only text), hand-off
  section 12.14, the user page `docs/manuals/user/odbc.md` (indexed in the
  user manual README), `bindings/odbc/RELEASE_NOTES.md`, and the driver
  README's stale opening and closing paragraphs.
  - Four write cases the user page needed and no probe covered, measured
    through the driver: more decimals than N(12,2) holds is refused `22003`,
    not rounded with `01S07` as s9 proposed (`write.decimals-over`); `''`
    into a D field stores a blank date, where s9 proposed `22007`, and a
    read of that row is then refused `22007` under D1's default
    (`write.empty-date`; a finding, not changed: the SQL date rule was ruled
    unchanged in WM-3e); ISO `YYYY-MM-DD` into D stores and reads back
    (`write.iso-date`); an ISO datetime with an offset into T is accepted
    (`write.iso-datetime`; T is not readable over ODBC yet).
  - Inspection `ODBC_INSPECTION_20261205-115957`: 164 PASS (160 before, plus
    the four). No engine or driver source changed, so the other gates stand at
    `20261205_aif177_wm9/`.
- **WM-10 done, first part** (2026-12-05 PT, review-needed until committed;
  owner "go", then "make sure we don't destroy our object oriented memos" and
  "our memo object can support standard odbc memo logic", then "continue"
  on the store fixes). Memo writes through SQL, CLI and driver alike,
  copy-on-write. Every step was measured with a census of the DTX objects
  before and after (`tools/odbc_inspect/dtx_objects.py compare`: every old
  object at the same offset with the same id, size, link and payload bytes;
  only a state word may change).
  - **What the store already did right** (`20261205_aif177_wm10_measure/`):
    REPLACE, a buffered COMMIT and a ROLLBACK each append a new object linked
    to the old one; nothing is rewritten. ROLLBACK leaves an orphan. PACK
    compacts and renumbers (s5 there; existing, not touched).
  - **Defect 1, store: an id given out twice after a crash.** Measured red
    (`t2_*`): an object written past the header's append offset (a process
    that died between payload and header) was found on open, but the id
    counter came from the stale header, so the next write reused id 3. Fix
    (`memostore.cpp` `rebuild_index_`): the counter moves past every id the
    file carries (`20261205_aif177_wm10_store_fix/`).
  - **Defect 2, store: two processes overwrote each other's objects.**
    Measured red (`20261205_aif177_wm10_twoproc/`): CLI process A opened a
    table, process B replaced row 2's memo (object 3), then A replaced row
    1's memo and wrote it at the same offset with the same id. B's object was
    gone and row 2 read back row 1's text. No crash, no ODBC: two CLI
    sessions were enough. Fix: every write to the sidecar (append, tombstone,
    header) holds a kernel lock on the file (LockFileEx / flock, one byte past
    any data, released by the OS if the holder dies) and re-reads the header
    under it; if another process moved it, the index is rebuilt first. A read
    of an id this process has not seen looks again once. Green:
    `20261205_aif177_wm10_twoproc_fixed/` (objects 3 and 4, both rows right).
  - **Sync before the decision** (`table_commit_core.cpp`
    `commit_prepare_area`): with persistence on, the memo store is flushed
    and synced before the write-ahead marker, so a committed row never names
    an object the store did not keep. Measured why: a torn tail is dropped
    on open without a message (`t1_*`). A failure refuses the commit with
    nothing written and the buffer kept. The AIF-178 M2 sync after apply is
    unchanged.
  - **SQL memo values** (`sqlsel_statement.cpp`): the old refusal is gone.
    A value is checked with the others, and only once every value of the
    statement passed does `append_memo_objects` turn each memo text into a
    new object (`update_text_id`, linked to the row's current object) and
    stage its id. Refused `0A000`: a binary-flagged memo (needs a byte
    parameter path), an M(16) token memo (the WORKSPACES catalog's kind),
    a non-x64 memo, a value that is an engine container header (MINIDB,
    DTWSSNAP, DTSHEMA) and an UPDATE of a row whose current object is one.
    Containers stay readable. CLI measured in
    `20261205_aif177_wm10_sql_cli/` (q1..q7, every census PASS).
  - **Driver** (`session.cpp`): a write table gets the same writable memo
    store CLI USE binds (`memo_auto_on_use`), bound again at every reopen and
    unbound before the area closes.
  - **Probes** (eight new and `write.memo` changed; every write has `CowCheck`): `write.memo`
    (was the refusal; now writes), `write.memo-insert`, `write.memo-param`,
    `write.memo-long-param` (20,000 characters bound as SQL_WLONGVARCHAR in
    one buffer; one 20,000-byte object), `write.memo-rollback` (row keeps
    its old object, the new one is an orphan), `write.memo-container-value`,
    `write.memo-container-row` (new fixture `t_memo_minidb`),
    `write.memo-binary` and `crash.memo-after-decision` (child dies at
    `apply-1`; the next connection replays the row and the memo reads back).
  - **Not done (WM-10b, done since; see the WM-10b entry):** data-at-execution
    (`SQLPutData`) and binary memo writes. **Reported, not changed:** the first REPLACE
    on a blank memo records the blank field's spaces as its previous version
    (`prev 0x2020202020202020` in every census).
  - Gates, `20261205_aif177_wm10_gates/`: journal 121/121, SQLSEL 18 pass, curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC inspection 172 PASS (164 before; `write.memo` changed from the refusal, eight new). Report `ODBC_INSPECTION_20261205-123250`. Memo set, `20261205_aif177_wm10_memo_regression/`: 13 REGRESSION specs with 0 `.F.` markers, `dottalkpp_fpt_reader_test` pass, memo zoo soak PASS (104044 operations, as recorded).
- **WM-10b (2026-12-05): data-at-execution and binary memo writes.**
  - **Store** (`memostore.cpp`): `update_binary_id` appends a Binary-kind
    object (kind 2) linked to the row's current object, by the same
    copy-on-write path and write lock as `update_text_id`.
  - **Byte values beside the SQL text** (`dml_context.hpp`,
    `sqlsel_statement.cpp`). SQL text cannot carry bytes (a NUL, or a
    megabyte of `CHR()` terms), so a caller with byte values puts a token in
    the SQL where each belongs and holds a `ByteValueScope` for the call. The
    token prefix carries a per-statement random nonce, so SQL text cannot
    forge one. A token is accepted only as the whole value of a
    binary-flagged memo column in INSERT or UPDATE; anywhere else a store
    refuses it `0A000`. A binary memo takes nothing but a token, so in the
    CLI (no scope) it is still refused `0A000`, now with the reason.
  - **Driver** (`driver.cpp`, `driver.def`): `SQL_C_BINARY` parameters to
    `SQL_BINARY`, `SQL_VARBINARY` and `SQL_LONGVARBINARY`. A binary
    parameter must meet a binary SQL type (else `07006`), and is refused
    `07006` before anything runs unless the statement is an INSERT or it
    sits in an UPDATE's SET list: in a WHERE a comparison would not refuse
    it, so it could only be wrong. Data-at-execution: a parameter bound
    with `SQL_DATA_AT_EXEC` or `SQL_LEN_DATA_AT_EXEC(n)` makes
    `SQLExecute` / `SQLExecDirect` return `SQL_NEED_DATA`; each
    `SQLParamData` returns the next such parameter's bound value pointer;
    `SQLPutData` appends a piece (a fixed-length C type in one piece, else
    `HY019`; `SQL_NTS` for character data, refused `HY090` for binary);
    the last `SQLParamData` runs the statement. `SQLCancel` drops a waiting
    statement. Another execute while one waits is `HY010`.
  - **Probes** (six new, `write.memo-binary` reworded; every write has
    `CowCheck`): `write.memo-binary` (a text literal into a binary memo,
    still `0A000`), `write.memo-binary-param` (5 bytes with NULs, read back
    `00FF00AB10`), `write.memo-binary-insert-long` (100,000 bytes in one
    buffer, one Binary object), `write.memo-dae-binary` (50,000 bytes in 13
    `SQLPutData` pieces), `write.memo-dae-text` (30,000 characters in 30
    pieces, one text object), `write.memo-binary-into-text` (`0A000`),
    `write.memo-binary-in-where` (`07006`). Memo group 24 PASS, every census
    `COPY-ON-WRITE: PASS`.
  - Gates (WM-10b), `20261205_aif177_wm10b_gates/`: journal 121/121, SQLSEL 18 pass, curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC inspection 178 PASS (172 before; six new). Report `ODBC_INSPECTION_20261205-125938`. Memo set,
    `20261205_aif177_wm10b_memo_regression/`: 13 REGRESSION specs with 0 `.F.` markers, `dottalkpp_fpt_reader_test` pass, memo zoo soak PASS (104044 operations, as recorded).
- **Empty date refused (owner ruling 2026-12-05).** "I agree, yes then
  proceed": `''` into a D field is refused `22007` over ODBC, the mirror of
  the D1 read refusal, as s9 proposed. `sqlsel_statement.cpp`
  `evaluate_store_expression`: in a context that is not the CLI's (no CLI
  hooks; an ODBC connection) an empty or all-blank value into a D field is
  refused before the field-store gate. At first the CLI kept its xBase
  rule (`''` stored a blank date, WM-3e-2a); see "CLI SQL too" below. T fields are not
  covered by the ruling and are unchanged. A blank date is written over ODBC
  only by omitting the column (NULL in a field declared NULL).
  - Probes: `write.empty-date` (was SQL_SUCCESS, now `22007`, table bytes
    unchanged), new `write.empty-date-param` (an empty `SQL_C_WCHAR`
    parameter, `22007`) and `write.empty-date-omitted` (SQL_SUCCESS).
  - Gates, `20261205_aif177_emptydate_gates/`: journal 121/121, SQLSEL 18 pass, curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC inspection 180 PASS (178 before; two new, `write.empty-date` changed). Report `ODBC_INSPECTION_20261205-132650`.
- **CLI SQL too (owner ruling 2026-12-05, second).** "i would think we want
  them consistant": `SQLSEL INSERT` / `UPDATE` in the CLI refuse `''` (or
  blanks) into a D field `22007`, like ODBC; the check no longer asks whose
  context it is. Native xBase commands (REPLACE, MULTIREP, CALCWRITE) do not
  pass through SQL and still write blank dates. A GRADED-BEHAVIOUR CHANGE
  for CLI SQL: before it `''` stored a blank date. No graded spec wrote
  one; the ungraded transcript `wm3e_date_forms_probe.dts` changes on rows
  8 and 16 and on `UPDATE ... SET D1 = ''` (now refused). `CTOD('15/01/2024')`,
  an impossible date that evaluates blank, is now refused rather than stored
  blank.
  - Gates, `20261205_aif177_clidate_gates/`: journal 121/121, SQLSEL 22 pass, curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC inspection 180 PASS. Report `ODBC_INSPECTION_20261205-140334`. The tree also held WM-11 work in progress (key minting on SQL INSERT, driver column attributes) when this ran; that lands in its own commit with its own gates. `date-forms.txt` is the WM-3e date-forms transcript after the change.
- **WM-11 client matrix (2026-12-05).** .NET, Access linked tables and
  LibreOffice Base run against the driver; DBeaver is out (below). Each
  finding became a fix with a probe, or a recorded gap. Scripts in
  `tools/odbc_inspect/clients/`, results in `20261205_aif177_wm11_clients/`.
  - **Engine: a SQL INSERT now mints the PRIMARY key.** Found through .NET
    `OdbcCommandBuilder`, which generates `INSERT INTO t_primary (CODE)`: the
    row was stored with a blank key, because SQL INSERT appends through the
    shared commit (`table_commit_core.cpp`), which minted nothing, while
    APPEND mints in `append_support.cpp`. The planners moved, unchanged but
    for a trace switch, to `src/cli/row_key_plan.cpp` (in the SQL core, so
    the driver links them without APPEND's console output); the commit and
    journal replay (`table_state.cpp`) call them for a newly appended row
    and keep a staged non-blank value. Affects the CLI too (transcript
    `dottalkpp/data/scripts/wm11_sql_insert_mints_key.dts`: 3, then 4 and 5
    in one transaction). Probe `wm11.insert-mints-key`. Test targets that
    compile `table_state.cpp` directly now also compile `row_key_plan.cpp`
    and `unique_registry.cpp` (`src/tests/CMakeLists.txt`,
    `src/CMakeLists.txt`, `gui/uidef/CMakeLists.txt`).
  - **Integer N typed by width (owner ruling 2026-12-05).** Access links
    BIGINT as Text(255) (unless a per-database option is on), which broke
    criteria on the key (`3464`) and made deletes look like write conflicts
    (`3197`). N(<=4,0) is SMALLINT, N(<=9,0) INTEGER, N(<=18,0) BIGINT.
    A GRADED-BEHAVIOUR CHANGE for every client: N(5..9,0) read as BIGINT
    before. No existing probe graded the old type of a narrow N (inspection
    stayed 180 PASS with the change). Probes `wm11.n-integer`,
    `wm11.n-smallint`, `wm11.dotnet-int32`.
  - **Driver, for .NET:** `SQL_DESC_BASE_TABLE_NAME` / `TABLE_NAME` for a
    one-table SELECT, `SQL_DESC_UPDATABLE`, `SQL_DESC_AUTO_UNIQUE_VALUE` for
    the PRIMARY key, and a prepared SELECT described before execution (run
    once, rows dropped), which `CommandBehavior.SchemaOnly` needs. With them
    `OdbcCommandBuilder` generates UPDATE / INSERT / DELETE on a keyed table
    and `da.Update` works. Timestamp parameters (`SQL_C_TYPE_TIMESTAMP`,
    what `AddWithValue(DateTime)` binds): midnight into D stored, a time of
    day into D `22007`, into T stored as UTC, fractional seconds `22008`.
    Probes `wm11.timestamp-*`.
  - **Driver, for Access:** ODBC 2 environments (`SQL_OV_ODBC2`) accepted,
    with the 2.x date type codes and `SQL_C_DATE` / `SQL_C_TIMESTAMP`
    fetches; `SQLSpecialColumns` and `SQLStatistics` (probes
    `wm11.special-columns*`, `wm11.statistics`). Measured through DAO:
    link (key found as PRIMARY), edit, add (ID minted), delete, date, memo,
    pass-through UPDATE, rollback.
  - **Driver, for LibreOffice:** named DSNs (`DSN=`, `SQLConnect`, keys read
    with `SQLGetPrivateProfileStringW`; the driver links `odbccp32` and
    `legacy_stdio_definitions`). A per-user DSN needs no elevation.
    Measured headless through `sdbc:odbc:x64dev`: tables, reads, UPDATE,
    INSERT with the key minted. Measured in the Base GUI the same day
    (`libreoffice-gui.txt`, with a screenshot): the table view of
    `t_primary` edits a cell and inserts a row with the ID minted (shown as
    `<AutoField>`), both read back through a separate .NET connection. The
    GUI's earlier IM002 ("data source name not found") did not reproduce in
    a LibreOffice started after the DSN and driver name were registered
    (which step cleared it is not pinned down); the ODBC trace shows
    `soffice.bin` connecting with `SQL_SUCCESS`.
  - **Gaps recorded, not fixed:** isolation other than READ COMMITTED
    (`HYC00`, RepeatableRead / Serializable / Snapshot); a table with no
    PRIMARY key has no key for `OdbcCommandBuilder` and links read-only in
    Access until a pseudo-index is declared; `SQLStatistics` lists no index
    tags; no `ConfigDSN` setup dialog (`Get-OdbcDsn` warns "Registry is
    corrupt" for the DSN); a DSN whose driver name is not registered connects
    but is not listed; DBeaver Community has no ODBC (paid editions or a
    commercial JDBC-ODBC bridge; owner asked about using it beside SQLite).
  - Gates, `20261205_aif177_wm11_gates/`: journal 121/121, SQLSEL 22 pass, curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC inspection 192 PASS (180 before; twelve new `wm11.*`). Report `ODBC_INSPECTION_20261205-144353`. `mint-key.txt` is the CLI minting transcript (KID 1 to 5).
- **WM-12 network shares (2026-12-05).** OW12 lifted; AIF-178 F-4 fixed.
  Evidence in `labtalk/proofs/runs/20261205_aif177_wm12_gates/`; tools in
  `tools/odbc_inspect/smb/`.
  - **F-4 reproduced first** (`f4-repro-before.txt`). A Windows `dottalkpp`
    held a table lock; the WSL build from before this step, on the same
    machine, judged its pid dead (no such pid in Linux), deleted the live
    lock and wrote its own. Two holders of one lock. WSL reports the same host
    name as Windows ("Grimwood"), so a host-name check alone would not have
    stopped it.
  - **The fix** (`src/xbase/xbase_locks.cpp`). Every sidecar now records
    `host=` and `hostid=` before `pid=`. The host id is FNV-1a 64 of the
    machine identity: on Windows the computer name with the system volume's
    serial number, on Linux `/etc/machine-id` (WSL has its own), the host
    name when neither can be read. One
    predicate, `owner_provably_dead`, replaces the three copies of the stale
    test: a lock is reclaimed only when its pid parsed cleanly (AIF-116), it
    was written on this host, and the pid is dead here. A sidecar with no
    `hostid=` (an older writer) is judged by the host name in its owner
    token, case-insensitively: exactly the old rule, never looser. Another
    host's lock is presumed alive and refused; the message names the host
    ("lock exists (held from host SURFACE)"). Recovery of a crashed remote
    host's lock is by that host, or by deleting the `.lock` file by hand.
  - **INIT's sweep** (`src/xbase/lock_cleanup.cpp`) now asks the same
    predicate (`sidecar_owner_provably_dead`) instead of its own host-blind
    copy. BEHAVIOUR CHANGE: it no longer deletes a lock it cannot parse
    (the fail-open AIF-116 closed elsewhere), and it reports how many it
    kept. `cleanup_owned_locks` (no callers) is host-aware too.
  - **After the fix, WSL as the second host** (`wsl-after.txt`, a 20-line
    holder `wsl-lockhold.cpp` linked to the new `libxbase.a`): WSL holds,
    Windows is refused naming host Grimwood; Windows holds, WSL is refused
    naming GRIMWOOD; WSL holds and is killed, Windows is still refused, and
    WSL itself then reclaims its own dead lock.
  - **SMB measured** (`smb-loopback.txt`, `Measure-SmbSemantics.ps1`), one
    folder by its local path and through `\\localhost\C$`: 500 of 500
    exclusive-create races had exactly one winner, the loser always
    `ERROR_FILE_EXISTS`; a lock body written on one side was read whole on
    the other 400 of 400 times; an append with `FlushFileBuffers` was visible
    on the other side at once 400 of 400 times; a delete over SMB while the
    local side held a read handle left the file delete-pending (creates
    `ERROR_ACCESS_DENIED`, the WM-1 contention case); a local delete while
    the SMB side held a handle let a local create through at once and a
    create over SMB got `ERROR_FILE_EXISTS` (contention, fail-closed). A
    loopback share is real SMB but one machine: the client and the server
    share a cache.
  - **Driver** (`bindings/odbc/src/session.cpp`): the OW12 refusal is gone;
    a read-write connection also recovers a journal on a share.
    `write.network-share` is REGRADED: it writes and reads the row back
    (was `HY000`). New probes `wm12.remote-lock-respected` (and `-unc`),
    `wm12.legacy-remote-lock-respected`, `wm12.local-dead-lock-reclaimed`,
    `wm12.legacy-local-dead-lock-reclaimed` plant the first table's lock
    file (runner key `PlantLock`, graded `PlantedLock` kept / gone).
  - **Found in the gates, fixed before commit:** the first cut hashed the
    Windows MachineGuid from the registry. Inside the inspection runner the
    driver cannot read it (the runner redirects HKLM to a private view before
    the driver loads), so the driver fell back to a name-only id while its
    crash child, a normal process, used the GUID: six `crash.*` probes went
    red because the driver judged the child's dead lock to be another host's
    (fail-closed, but wrong). Every process on one host must compute the same
    id, so the Windows id now uses no registry: computer name plus the
    system volume serial (`GetVolumeInformationA`). The probe runner computes
    the same id by P/Invoke (WMI fails under the redirected HKLM too).
  - **Found in passing, not fixed:** the WSL `DEVELOPMENT` build with
    `DOTTALK_INDEX_MODE=LEGACY` fails in `src/cli/order_iterator.cpp`
    (`MDB_val` redefined: `cdx_backend.hpp:46` against vcpkg's `lmdb.h`),
    and the `LEAN` build with `INDEX_MODE=NONE` fails in
    `src/cli/cmd_use.cpp:1160` (`cnxfile` not declared). Both predate WM-12;
    the `xbase` library builds on WSL in both.
  - **NOT CLAIMED:** two physical machines. The run on the Surface
    (`tools/odbc_inspect/smb/README.md`, "The two-machine run") is the
    proof; until it is in, the cross-host evidence is WSL on one machine and
    a loopback share.
    **Owner-reported 2026-12-06:** Derald ran it between Grimwood and the
    Surface (Windows 10) and reported it correct ("the test looks great"),
    then parked it. `D:\x64wm12` was cleaned up before the result was
    recorded, so its logs were not kept: this is the owner's report, not a
    measured record. Rerun from the README to get one.
  - Gates, `20261205_aif177_wm12_gates/`: journal 121/121, SQLSEL 18 of 18
    specs PASS, curated 39 run 0 failed, CTest 51/51, driver ctest 5/5, ODBC
    inspection 197 PASS (192 before; five new `wm12.*`, `write.network-share`
    regraded). Report `ODBC_INSPECTION_20261205-154822`. The inspection was
    rerun on its own after the runner's host-id helper moved off WMI, which
    also fails once HKLM is redirected; the engine and driver were unchanged
    between that run and the rest.
- **WM-14 done: the lmdb flavor** (2026-12-06, review-needed until committed;
  owner "agree" to the plan: every LMDB tag maintained inside the commit, a
  needs-rebuild mark after a crash, CLI-in-another-process tests, one DLL
  with its own name, LMDB tables read-only on a share, both flavors released
  as 0.3.0). The s7.4 guard is lifted in the lmdb flavor and kept in nolmdb.
  - **Build** (`bindings/odbc/CMakeLists.txt`, new `bindings/odbc/vcpkg.json`):
    `X64BASE_ODBC_FLAVOR=lmdb` turns on the vcpkg manifest feature `lmdb` with
    triplet `x64-windows-static-md`, defines `DOTTALK_WITH_INDEX=1`, and names
    the DLL `x64base_odbc_lmdb.dll`. LMDB is linked in statically: the DLL
    imports only system and CRT DLLs (no `lmdb.dll`), measured with `dumpbin
    /imports`. nolmdb is unchanged (`DOTTALK_WITH_INDEX=0`, `x64base_odbc.dll`).
    `SQL_DRIVER_NAME` reports the DLL name of the flavor.
  - **Where the env is.** The driver points the engine's INDEXES and LMDB path
    slots at `<data root>/indexes` and `<data root>/lmdb` for the life of a
    statement (SysScope, restored after), so `resolve_lmdb_env_for_cdx` finds
    the same env the CLI built with `SET PATH LMDB`.
  - **Maintenance.** When a written table has a bound `.cdx`, the lmdb flavor
    checks that its env directory exists and opens it through the index
    manager; the commit core then maintains every tag through `index_hooks`
    inside one LMDB transaction, as the CLI's `SET INDEXTXN ON` path does. A
    missing or unopenable env refuses the write `HY000` naming BUILDLMDB, and
    changes no file. A `.cdx` on a network share refuses `0A000` in both
    flavors (LMDB is not used over SMB); the message says which flavor writes
    it.
  - **Needs-rebuild mark** (`include/cdx/cdx_meta.hpp`, `src/xindex/cdx_meta.cpp`):
    `NEEDS_REBUILD=1` in the container's `.meta` sidecar, written by
    `set_needs_rebuild`. The driver sets it when a recovery replay writes rows
    and when a decided commit was not fully applied (the two places that mark a
    CNX dirty). `IndexManager::openCdx` refuses a marked container ("rows were
    recovered without index maintenance; run BUILDLMDB"), and `BUILDLMDB`
    clears the mark after a good build. **Behaviour change, CLI included:** a
    marked container is now refused at `SET ORDER` (the CLI's `SET INDEX`
    attaches lazily, so that is where the message shows), and `USE` skips its
    auto-attach for it. No graded spec covered a marked container (the mark is
    new), and every gate stayed green.
  - **Probes** (`lmdb.*`, run only with `-Flavor lmdb`): insert, update,
    delete, transaction commit and rollback are each read back by a CLI in a
    separate process (`SEEK` on both tags and the first row in tag order);
    `lmdb.broken-index-refused`; `lmdb.crash-after-decision-marks` and
    `lmdb.crash-mid-apply-marks` (the next write is refused `HY000`, the CLI
    shows "needs a rebuild", and after `BUILDLMDB` the recovered row is found
    and the old one is not); `lmdb.share-refused`. The runner gained
    `CliSetup` / `CliCheck` scripts (presets `T14`, `T14-ONE`) and the gradings
    `CliTrue`, `CliFalse` and `CliLike`.
  - **Found:** an LMDB tag on a numeric field orders its keys as
    left-aligned text in the CLI too (10, 30, 40, 5), so the probes checked
    numeric tags with `SEEK`, not with GO TOP. Fixed the same day; see
    "LMDB numeric key order" below. And `openCdx` writes a `.meta`
    sidecar before it learns the env is missing, which is why the driver
    checks the env directory first: otherwise a refused write would leave a
    new file behind.
  - Gates, `20261206_aif177_wm14_gates/`: journal 121/121, SQLSEL 18 specs
    PASS, curated 39 run 0 failed, CTest 51/51, driver ctest 5/5 in each
    flavor, inspection nolmdb 197 PASS (`ODBC_INSPECTION_20261205-170928`),
    lmdb 205 PASS (`ODBC_INSPECTION_20261205-171226`: the 196 shared probes,
    nine `lmdb.*`; `index.lmdb-refused` runs in nolmdb only). Rerun at
    version 0.3.0, `20261206_aif177_odbc_030/`: nolmdb 197 PASS
    (`ODBC_INSPECTION_20261205-171550`, `SQL_DRIVER_VER` `00.03.0000 nolmdb`),
    lmdb 205 PASS (`ODBC_INSPECTION_20261205-171748`, `00.03.0000 lmdb`),
    lmdb driver ctest 5/5.
- **LMDB numeric key order (2026-12-06, review-needed until committed; owner
  "priorty fix cli index bug", and "yes" to keeping a format check plus a
  one-time BUILDLMDB sweep).** An engine fix found through WM-14; driver 0.3.1.
  - **Measured, before:** an LMDB-backed CDX tag on N (with and without
    decimals), F, I, B or Y ordered 40, 10, 30, 5, -3, 100, 2.5 as -3, 10,
    100, 2.5, 30, 40, 5: text order. C fields holding digits order as text,
    which is correct. CNX and the native CDX compare parsed numbers and were
    never affected. Cause: every LMDB key builder stored the field's get() text,
    trimmed and padded on the right.
  - **Fix:** `include/xindex/lmdb_key.hpp`, one key builder for BUILDLMDB,
    `CdxBackend::rebuild`, IndexManager's seam keys (per-row maintenance,
    ordered stepping, the SQLSEL join probe), SEEK's keyed fast path, the help
    catalog's own LMDB rebuild (`message_catalog.cpp`, MSGID is N(10,0)) and
    LMDB SCAN bounds. A number keys as a fixed 34-byte decimal form whose byte
    order is numeric order: sign class, decimal exponent, 32 significant
    digits, complemented for a negative; built from the text, so no
    floating-point rounding, and 30, 30.0 and 30.00 are one key. A blank N or
    F keys below every value (the CNX rule). I, B and Y have no blank, so a
    blank reads as zero: measured, a Y tag kept a stale blank entry when APPEND
    keyed the new row blank and a later REPLACE of another field rewrote it as
    0; the pre-fix binary does the same.
  - **SEEK** on a numeric field compares numbers (`cmd_seek.cpp`), on every
    backend: `SEEK 30` finds 30.00 and SET NEAR follows numeric order.
    **Behaviour change**, previously a text compare. LMDB DUMP and SCAN show a
    numeric key as its number.
  - **Format check:** BUILDLMDB writes `KEY_FORMAT=2` to the container's `.meta`
    after rebuilding every tag (MSGMGR SEED stamps the catalog containers it
    rebuilds). `openCdx` refuses an env without it that has a non-empty tag on a
    numeric field: "was built before numeric keys were stored in numeric order
    (tag NI); run BUILDLMDB to rebuild it". Envs of character and date tags
    open as before. **Behaviour change:** every existing LMDB index with a
    numeric tag is refused until BUILDLMDB.
  - **Proof,** `labtalk/proofs/runs/20261206_lmdb_numeric_order/`: before and
    after over every numeric type; `dottalkpp/data/scripts/lmdb_numeric_order_probe.dts`
    26 of 26 true (the pre-fix binary: 14 true, 12 false, the negative
    control); the old-format refusal and its BUILDLMDB recovery. ODBC probe
    `lmdb.insert-maintained` now also walks the SID tag: 5 first, 40 last.
  - **Gates at 0.3.1,** same directory: journal 121/121, CTest 51/51, SQLSEL
    18 specs PASS, driver ctest 5/5 in each flavor, inspection nolmdb 197 PASS
    (`ODBC_INSPECTION_20261205-175147`), lmdb 205 PASS
    (`ODBC_INSPECTION_20261205-175359`). Curated first ran 37/39: MWXSHAKE and
    METAREPORT open x64 tables whose LMDB envs were old-format and refused.
    After the sweep, `curated-after-sweep.txt`: 39 run, 0 failed.
  - **One-time sweep** (`sweep-dryrun.txt`, `sweep-run.txt`): every `*.cdx.d`
    under `dottalkpp/data` outside the promotion backups. 63 rebuilt (pinocchio
    ENROLL by hand, `sweep-pinocchio-enroll.txt`: 5.5 million rows filled a 1100
    MiB map with 34-byte keys and needed 3072 MiB), 72 opened as they were. The
    28 skipped are envs with no `.cdx` container (orphans that nothing opens:
    `adbf_*`, root `STUDENTS`, `HIERNODE`, sandbox `PYDT_*` and scratch), help
    `commands` (a v32 table that never attaches a CDX) and the four
    `metadata/portal` SYS tables, whose tags are on character fields and open
    unchanged (checked by SET ORDER). Left stale on purpose:
    `datadict_promotion_backups`, which are copies.
### 15.2 T-field time zone: what is measured today, and the ruling

Asked 2026-12-04 before SQL datetime literals are coded (owner: "utc i would
think local time is calculatable"). Probe
`dottalkpp/data/scripts/wm3e_tfield_zone_probe.dts`, transcript
`labtalk/proofs/runs/20261204_aif177_tzone/tfield-zone-probe.txt`, Windows
host, local offset -08:00.

**Measured.**

- There is no zone convention for T fields today. The field stores 14 digits
  and nothing records which clock they came from.
  `DATETIME()` and `NOW()` with no argument are local (20261204201602);
  `UNOW()` and `DATETIME("UTC")` are UTC (20261205041602), the same instant
  8 hours on. REPLACE, MULTIREP, CALCWRITE and SQL INSERT each stored
  whichever one they were given, side by side in one field.
- No conversion or display function exists: `TTOC`, `CTOT`, `TTOD` and
  `HOUR` are all "function evaluation failed".
- SQL takes only the compact `YYYYMMDDhhmmss` (or `YYYYMMDD`) into T;
  `'2024-01-15T13:45:00Z'` and `'2024-01-15 13:45:00'` are refused.
- In the data root, three T fields exist and all are fixtures: `EXTVFP.TS`
  and `VFPTYPES.TS` (VFP binary datetime) and the backup
  `x64/FMGRTST.__fldbak.dbf` `WHEN`. The engine's own stamps are not in T
  fields: BBS and identity keep epoch seconds (UTC by definition), DDL
  manifests and workspace file ids write UTC ISO text, and the group log,
  workspace save stamp, PACK/ZAP backups and BUILDLMDB names use local time.
- A VFP-format T value written by Visual FoxPro is local by VFP's own
  convention.

**Ruling (owner, 2026-12-04 PT: "y all 5", accepting all five points as
proposed).**

1. A T field holds UTC. Local time is computed for display, never stored.
2. SQL datetime literals: `Z` is stored as written; an offset (`+05:00`,
   `-0800`) is converted to UTC; a literal with no zone is taken as UTC and
   stored as written (deterministic, independent of the machine). `.000`
   accepted; a non-zero fraction refused 22007; a datetime into a D field
   refused 22007.
3. `DATETIME()` and `NOW()` keep their local default (xBase scripts and
   proofs depend on it). Writers into a T field use `UNOW()` or
   `DATETIME("UTC")`; the manual says so where it describes T fields.
4. Add display conversion as its own step: `TTOC(t)` local by default,
   `TTOC(t, "UTC")` as stored.
5. VFP-format T values read from foreign files are local by VFP's
   convention: either converted at import or marked; a separate ruling.

**Migration risk.** Small in this tree (three fixture fields). Any user data
written with `REPLACE T WITH DATETIME()` holds local time and would read 8
hours off under rule 1; no tool can tell such rows apart afterwards, which is
why rule 3 is documentation plus a writer convention and not a silent change
of the default.

### 15.3 DBeaver over driver 0.3.4: three gaps logged, not fixed (2026-12-08)

Found while loading the DBeaver Chinook sample into x64base (Windows 11,
64-bit pwsh with System.Data.Odbc, driver 0.3.4 at
`C:\ProgramData\x64base\odbc\x64base_odbc.dll`). Owner instruction via the
coordinator, 2026-12-08: log these in AIF-177 and do not fix them in the
Chinook import pass. Repro data is the untracked bundle
`dottalkpp/data/systems/chinook/` (README findings F1-F9).

| # | What a client sees | Where | Status |
|---|---|---|---|
| G1 | `SELECT *` over a table with a T field fails 0A000 "Field needs a lossless session-owned ODBC decoder". The session decoder accepts C N F D L I Y B only. Every Chinook table with a date (Invoice, Employee) is unreadable through ODBC as a whole. | `bindings/odbc/src/session.cpp` decoder | Open. A READ gap, not a write one: it blocks DBeaver browsing, and Data Transfer cannot verify what it wrote. The T value rules are the 15.2 ruling. |
| G2 | Any non-ASCII byte fails 22018, on read and on write (Chinook artist and track names). | `bindings/odbc/src/driver.cpp:1037` and `:1768` | Open. Already parked in section 13 as "non-ASCII text writes (code page)"; measured here that READ refuses too. |
| G3 | `CREATE TABLE` fails 0A000 "Only SELECT is accepted by this context", so DBeaver Data Transfer cannot create the target table. | the SQL context the driver hands statements to | Expected: DDL is parked in section 13. DBeaver's create-then-insert flow needs it. |

What worked on a READWRITE DSN in the same probe: INSERT with literals, `?`
parameters, a NULL parameter, and BEGIN/COMMIT. A READONLY DSN refuses INSERT
with 25006. So DBeaver can append into a table that already exists, but cannot
create one (G3), and it cannot browse a dated table afterwards (G1).

The engine-side route (`DDL CREATE DBF X64`, then `IMPORTSQL FILE`) loaded
all 11 Chinook tables, and a 14-query SQLSEL-versus-SQLite oracle matched
14/14. The IMPORTSQL defects that route exposed were fixed in the engine
the same day, outside this lane: ISO D/T values, all-or-nothing, index
maintenance, and CREATE OVERWRITE retiring old indexes.

---

## Good Neighbor / ownership

WHAT_CHANGED: one new documentation file, this one. No source, spec, registry,
build or website file was changed.
WHOSE_AREA: AIF-177 (steward member.ai.codex). The design reaches into AIF-074
(SQLsel), AIF-178 (`table_state.cpp`, WAL), AIF-150 (lock protocol) and AIF-061
/ AIF-163 (memo). Each step that edits those names it in its own Good Neighbor
block.
AUTHORIZATION: Derald, project thread 2026-12-04 ("next"; ODBC write mode is the
agreed next ODBC step; documentation only, Codex implements).
VERIFY: re-read the `file:line` citations in section 1 at the current HEAD.
UNDO: delete this file.
RESIDUE: none.

UPDATE 2026-12-04 (follow-up to c2cbda8a1): OW7 rewritten to the owner's
ruling (build with CDX indexing and without LMDB; disk `.cdx` falls back to
native CDX-V64 sorted indexing as in vRAM; maintain, do not refuse; LMDB later).
Added F7a, section 7.1-7.5, the index probes, WM-8 rewritten, WM-14 added, and
the owner's "most of the CLI without the bells and whistles" framing.
The same day the owner ruled OW1, OW2, OW4, OW5 and OW10 on decision cards
(all option A); section 3 records them.
