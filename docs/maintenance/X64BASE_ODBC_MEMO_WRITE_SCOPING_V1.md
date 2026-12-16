# x64base ODBC memo writes -- what is left, scoping and rulings V1 (AIF-177)

Status: **review-needed. Original scoping is source-evidenced; MW-0 fixture measurements are recorded in section 8. No engine or driver change.**
Rulings MW1-MW10: section 4. **MW5 ruled by the owner 2026-12-05 PT** (three retention classes, plain memos keep the current version only by default); MW1 narrow-text half ruled 2026-12-06 PT (ANSI code page both ways); the others are **[REC]**, not ruled.
Owner: `member.derald`. Author: `member.ai.claude` (project thread "Scope memo
writes over ODBC"). Date: 2026-12-05 (PT).
Baseline: `development` at `6a26721b5` (driver 0.3.2, both flavors).
Lane: AIF-177 (steward `member.ai.codex`). Related: AIF-180 (VFP/dBASE memo
writer, background), AIF-163 (memo sidecar reclamation), AIF-172 (memo slot
predicate, one owner), AIF-061 (memo/WAL atomicity), AIF-178 (WAL).
Read with: `X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` s8 (OW8) and s15.1
WM-10/WM-10b; `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md` (ODBC-017,
ODBC-018, Write mode); `docs/manuals/user/odbc.md` s4 "Memo columns";
`AIF163_MEMO_SIDECAR_RECLAMATION_LANE_V1.md`; `GENERAL_FIELD_FPT_READS_SCOPING_V1.md`
s8e (W-a..W-g).

Marks, as in the write-mode scoping doc: **[V]** read at the cited
`file:line` on the baseline; **[I]** inferred from verified lines, not run;
**[DOC]** stated by a tree document, not re-checked; **[RULED]** an existing
owner ruling; **[REC]** a recommendation of this document. Line numbers drift.

---

## 0. Summary

The brief for this thread said memo DML is refused over ODBC. **It is not, as
of `c6ce577ce` (WM-10, WM-10b, 2026-12-05).** On x64 tables a text memo is
written from a literal or a parameter, a binary memo from an `SQL_C_BINARY`
parameter, long values in pieces with `SQLPutData`, and every write is
copy-on-write: a new DTX object, synced before the commit decision, linked to
the object it replaces. OW8's second stage is done.

So this document scopes **what is left** for memo writes over ODBC. Ten gaps,
four of them correctness:

1. **A never-written memo on a CLI-appended row reads as object id
   2314885530818453536** (eight spaces taken as a number). Over ODBC that row's
   memo is expected to fail `Memo reference is missing or invalid` instead of
   reading as empty, and an UPDATE links its new object to that id. [I, confirmed by MW-0, s8]
2. **PACK and ZAP take no table lock** [V], so a CLI PACK can run while an ODBC
   transaction has staged a memo object that no committed row references yet.
   PACK keeps only referenced objects and renumbers them, so the commit could
   then point at nothing or at another row's memo. [I, refuted in measured Windows cases; portable risk remains, s8] The write-mode design
   (s5.2) says PACK is refused under the writer's lock; the code does not do it.
3. **Non-ASCII text cannot be written into a memo** (`22018`) even though the
   memo store is UTF-8 and reads already convert UTF-8 to UTF-16 [V].
4. **The memo sidecar grows without limit under updates.** Every write keeps
   the old object, and PACK only rewrites the sidecar when rows are deleted
   [DOC, AIF-163]. There is no PACK MEMO.

The rest are bounds, documentation and things to keep refused. Section 5 orders
the work into six steps. The first step is probes only, so every [I] above is
measured before anything is built.

## 1. Plan and assumptions, in plain words

What I did: read the method doc, the write-mode scoping doc, the WM-10 commit,
the driver and session code, the SQL memo path and the memo slot predicate, then
wrote down what WM-10 guarantees, what it does not, and what needs an owner
decision.

Assumptions:

- **x64 tables only** (OW10 [RULED]). dBASE/FoxPro/VFP memo writes stay
  refused over ODBC; they belong to AIF-180, which never holds up ODBC.
- **The gold standard is the reference** (owner design rule): ODBC 3.x
  long-data behaviour, VFP's memo semantics where x64base inherits xBase
  semantics, SQL Server's `varchar(max)` where a modern client expects it.
  Where that is costly, the trade-off is spelled out.
- **Copy-on-write stays.** Nothing here reopens WM-10's design. The owner said
  "make sure we don't destroy our object oriented memos"; every proposal
  below keeps engine containers intact and never rewrites an object in place.
- **One SQL path.** ODBC and CLI SQL share the DML core, so a memo fix to that
  core changes CLI SQL too. Each step says so.

## 2. Where memo writes stand (measured by WM-10, re-read here)

| # | Fact | Evidence |
| --- | --- | --- |
| F1 | Text memo INSERT/UPDATE from a literal or a parameter writes a new `TextUtf8` object and stages its id; the value stays text until every value of the statement passed, so a refused statement leaves no object. | `src/cli/sqlsel_statement.cpp:5481-5493`, `append_memo_objects` `:5564-5640` [V]; probes `write.memo`, `write.memo-insert`, `write.memo-param` [DOC] |
| F2 | Binary memo written only from `SQL_C_BINARY` (per-statement nonce token beside the SQL text); a binary parameter in a WHERE is `07006`, into another column `0A000`. | `sqlsel_statement.cpp:5461-5479`; `bindings/odbc/src/driver.cpp:1595`, `:1872` [V] |
| F3 | Data-at-execution (`SQLParamData`, `SQLPutData`, `SQLCancel`) is provided; pieces accumulate in memory (`ParamValue::text`). | `driver.cpp:1640-1672` [V]; `write.memo-dae-*` [DOC] |
| F4 | Copy-on-write: each write links the new object to the old one (`update_text_id(old_id, ...)`); rollback leaves the new object an orphan; the store takes a kernel lock per write and re-reads its header; it is synced before the write-ahead marker. | `sqlsel_statement.cpp:5582-5627` [V]; WM-10 runs `20261205_aif177_wm10_*` [DOC] |
| F5 | Refused `0A000`: engine containers (MiniDB, DTWSSNAP, DTSHEMA) as value or as the row's current object; M(16) token memos; non-x64 memos; a binary object under a text column. | `sqlsel_statement.cpp:5484-5492`, `:5592-5610` [V] |
| F6 | `''` into a text memo writes a new object with an empty payload, not a zero slot. | `append_memo_objects` calls `update_text_id` for every non-NULL value `:5617` [V] |
| F7 | A zero M(8) slot reads as `""`; the generic decoder treats only `0` as empty. An APPENDed row leaves the slot as eight ASCII spaces, which decode as `2314885530818453536`. | `src/xbase/record_view.cpp:212-214`, `:327-332` [V]; `src/cli/cmd_pack.cpp:423-440` (PACK's own guard, and the comment naming APPEND) [V]; AIF-163 charter `:201` [DOC] |
| F8 | The ODBC session reads that decimal string as a valid id and throws `Memo reference is missing or invalid` when the store has no such object. | `bindings/odbc/src/session.cpp:153-176` [V]; runtime effect [I] |
| F9 | Every WM-10 census shows `prev 0x2020202020202020` on the first write to a blank slot: the bogus id from F7 recorded as the previous version. | write-mode scoping s15.1 WM-10 "Reported, not changed" [DOC] |
| F10 | `cmd_pack.cpp` and `cmd_zap` call no `xbase::locks` function; the files that do are listed by `grep -l "locks::" src/cli/*.cpp` and neither is among them. | grep on the baseline [V]; runtime effect [I] |
| F11 | PACK's memo copy-forward rebuilds the sidecar from the objects surviving rows reference and renumbers them, but only when a deletion triggers the rewrite. | `cmd_pack.cpp:607-651`, `:755` [DOC AIF-163, re-anchored]; WM-10 `s5_delete_pack` [DOC] |
| F12 | Non-ASCII in any `SQL_C_WCHAR` parameter is `22018` "Non-ASCII text encoding is not defined by this slice", memo or not; SQL text is ASCII-only (`HYC00`). | `driver.cpp:1660-1671`, `:2024`, `:2097` [V] |
| F13 | Reads: a text memo is `SQL_LONGVARCHAR`, `SQL_C_WCHAR` converts UTF-8 strictly to UTF-16, invalid UTF-8 is `22018`. | `driver.cpp:1016-1018`, `:1117` [V]; contract ODBC-017 [DOC] |
| F14 | `SQLGetTypeInfo` advertises MEMO and BLOB with column size 2,147,483,647 and `SQL_PRED_NONE`; `SQL_NEED_LONG_DATA_LEN` is `N`. | `driver.cpp:1535-1537`, `:797` [V] |
| F15 | `SQLSpecialColumns(SQL_ROWVER)` returns no columns. `SQLSetPos` and `SQLBulkOperations` are not exported. | `driver.cpp:1426`, `:1446`; `driver.def` [V] |
| F16 | The DTX object header carries 64-bit sizes; no store-side size limit. | `include/memo/dtx_format.hpp:114`, `:232` [V] |

## 3. Gaps

| Gap | What goes wrong | Class |
| --- | --- | --- |
| G1 Blank slot | F7+F8: selecting the memo of a row APPENDed in the CLI and never given a memo is expected to fail over ODBC instead of returning `''`. F9: the first SQL write to such a row records a bogus previous version, which any future history walk or reclamation must not follow. | correctness [I, confirmed in s8] |
| G2 PACK/ZAP during a transaction | F10+F11: PACK is not refused while an ODBC writer holds the table. A staged memo object is unreferenced until commit, so PACK drops it and renumbers survivors; the commit then names a missing or wrong object. A plain PACK also moves record numbers under staged rows. | correctness, silent wrong memo [I, refuted for measured Windows cases; portable risk unproven, s8] |
| G3 Unicode | F12 vs F13: a memo is UTF-8 on disk, reads are Unicode, writes are ASCII-only. Access and .NET bind text as `SQL_C_WCHAR`; any accented letter is refused. | user value, high |
| G4 Growth | F4+F11: update-heavy clients (Access forms) grow the sidecar with every save; PACK is a no-op without deletions. VFP has the same bloat and answers it with `PACK MEMO`. | maintenance |
| G5 Size bound | F3+F14+F16: a long value is held whole in driver memory; the advertised column size is 2^31-1 but nothing enforces it on write. The method requires bounded memory. | safety |
| G6 Empty vs blank vs NULL | F6+F7: `''` writes an empty object, a never-written slot reads `''` (once G1 is fixed), NULL is NULL only in a field declared NULL. Today's blank N/F = NULL ruling raises the question for memos; it is unwritten. | contract clarity |
| G7 Lost update | F15: no row version column, no positioned update. Two Access users saving the same memo: last writer wins with no error. Not memo-specific, but memos are where it hurts. | known limit |
| G8 CLI memo encoding | F13 assumes `TextUtf8` objects really hold UTF-8. CLI `REPLACE` of console input has not been measured for encoding; if it stores the console code page, ODBC reads of CLI-written accented text fail `22018` today. | [I, confirmed for explicit ANSI input, refuted for explicit UTF-8 input; s8] |
| G9 Foreign memos | FPT/DBT writes stay refused (OW10, AIF-180 W1-W4 not started). | parked [RULED] |
| G10 Token memos, containers, General | Refused `0A000` / never written. Not yet stated as permanent. | contract clarity |

## 4. Proposed rulings (MW1-MW10)

| # | Topic | Recommendation | Mark |
| --- | --- | --- | --- |
| MW1 | Unicode into memos | Accept non-ASCII `SQL_C_WCHAR` for **memo columns only**: strict UTF-16 to UTF-8 (unpaired surrogate `22018`), stored as `TextUtf8`. C fields keep `22018` until the code-page ruling, because a C field has a code page and a memo does not. `SQL_C_CHAR` non-ASCII: **RULED by the owner 2026-12-06 PT (card): convert narrow text through the process ANSI code page in both directions** (narrow memo reads stop returning raw UTF-8; unencodable characters on a narrow read follow the ODBC conversion rules). Correction (outside review, s9): the driver runs in the client's process, so it does know the ANSI code page (`GetACP()`); the earlier reason given here was wrong. Today narrow memo reads return UTF-8 while narrow writes refuse, an asymmetry the ruling must close. This is what Microsoft's drivers do. A surrogate pair split across `SQLPutData` calls must be joined, not refused. SQL text stays ASCII; use parameters. Gate: G8 measured first. | REC |
| MW2 | Blank memo slot | An M(8) slot of all zeros **or all spaces** is "no memo". Fix it once, in the AIF-172 predicate owner (`x64_memo_slot.hpp`) and the decoder, not in the driver. Reads give `''`; a write to such a row records no previous version. Changes CLI reads too (they would stop seeing the decimal id). | REC |
| MW3 | PACK and ZAP | Both require the table exclusively, as VFP requires `EXCLUSIVE`: PACK/ZAP **acquire and hold** the exclusive table lock for the whole operation, sidecar swap included, and are refused if they cannot get it. Checking for lock files and then acting is not enough (a writer can arrive in between; outside review, s9). Pending journal recovery is resolved under the lock before PACK proceeds. CLI behaviour change. | **RULED 2026-12-15 PT** (owner: "Go: all four commands, readers too": PACK, ZAP, TURBO PACK, MODIFY STRUCTURE / FIELDMGR APPEND; readers refused as well) |
| MW4 | Compaction | Add a sidecar-only compaction (VFP's `PACK MEMO`), CLI only, exclusive (MW3), built on AIF-163 M1 (orphan sweep, id-preserving) and M1a (directory sync), obeying the MW5 retention classes (s4.1). Never automatic, never over ODBC. | REC |
| MW5 | Version history | **Retention depends on the payload** (owner, 2026-12-05: "it depends on the payload ... if we are talking workspace.dbf we are versioning our minidbs"). Three classes, decided per object at compaction time, with a per-field override; see s4.1. Default: containers and catalog memos are kept whole; plain text and binary memos keep only the current version. | **RULED** 2026-12-05 PT (owner: "1 yes", answering "current version only by default, or keep every version?") |
| MW6 | Size bound | Enforce the advertised limit on write (ODBC states column size for text in characters and octet length in bytes; the cap is checked on the bound input, on each `SQLPutData` piece and on the UTF-8 payload after conversion; outside review, s9). Limit: 2,147,483,647 bytes per memo value (`22001` above it, nothing written). Add a connection attribute for a lower cap. Streaming pieces straight to the store instead of RAM is parked: worth it only when a client needs memos near that size. | REC |
| MW7 | Empty, blank, NULL | Write the contract as: `''` is a zero-length memo (an object, version chain kept); a never-written slot reads `''`; NULL only in a field declared NULL, else `23000`. Unlike blank N/F, a blank memo has a safe reading (empty text), so it does **not** read as NULL. Matches VFP's ODBC driver; in SQL, `''` and NULL are different values (`'' = NULL` is UNKNOWN, not true or false; corrected per outside review, s9). Reads: length 0 for `''` and for a never-written slot, `SQL_NULL_DATA` only for NULL. | REC |
| MW8 | Lost update | Accept last-writer-wins for this release and document it. The fix belongs to ODBC-04, not the memo lane: an original-row-version predicate with an affected-row check (`SQL_ROWVER` discovers the version column), which also catches a stale form that saves in a fresh transaction; WAL S5 first-committer-wins alone does not (outside review, s9). | REC |
| MW9 | Permanent refusals | Containers, M(16) token memos and General fields are refused over ODBC **by design**, not "not yet". They are changed by the CLI commands that own them. Document them as permanent so nobody schedules them. | REC |
| MW10 | Foreign memos | No ODBC FPT/DBT write work until AIF-180 W1-W4 land and OW10 option B is ruled. | REC (follows OW10, W-a..W-g) |

### 4.1 MW5 in detail: retention by payload (ruled 2026-12-05 PT)

**How versions are kept today** [V]:

- **WORKSPACES catalog (workspace.dbf).** History is row-level and append-only
  (owner ruling D4, `src/cli/cmd_workspace.cpp:3040-3052`): a re-save marks the
  prior live row `SUPERSEDED=1` and appends a new row, with `PREV_ID` naming
  the row it superseded (`:3174-3175`). Each row's `SNAPSHOT` is an M(16) token
  memo (`:3182`) naming its own object (a DTSHEMA posture, or a MINIDB
  container whose payload is the tables themselves). So a mini-DB's versions
  are **rows**, each holding one object; the DTX previous-version link plays
  no part.
- **Plain memos written by SQL or ODBC** (WM-10). History is the DTX
  previous-version link: each write makes a new object linked to the old one;
  no row references the old one any more.
- **Over ODBC none of the first kind can be written**: containers as a value,
  a row whose current object is a container, and every M(16) field are refused
  `0A000` (F5, `sqlsel_statement.cpp:5375-5404`). ODBC writes only ever create
  plain-memo objects, so it cannot cut a mini-DB's history.

**Classes** [RULED 2026-12-05]:

| Class | Applies to | Compaction keeps |
| --- | --- | --- |
| VERSIONED (keep all) | any object whose payload is an engine container (MINIDB, DTWSSNAP, DTSHEMA); every object in an M(16) field (the workspace catalog); and its whole previous-version chain | everything, as long as any row (live, superseded or deleted-not-yet-packed) references it or a kept object links to it |
| CURRENT (default for everything else) | plain text and binary memos | only the object each row references; superseded versions and orphans go |
| VERSIONED by declaration | a text or binary memo field the owner marks versioned (a field property in the data dictionary; optional count N) | the current object plus its last N versions (N absent = all) |

**What compaction (MW4) must do with it**:

1. Build the reference set from **every row, including superseded and deleted
   rows**. A superseded workspace row is history, not garbage.
2. Add each referenced container's previous-version chain, and each declared
   field's last N versions.
3. Drop only objects outside that set: orphans from rollback, and superseded
   versions of CURRENT memos.
4. Never renumber, so M(16) tokens and M(8) ids stay valid (AIF-163 M1 is
   already specified id-preserving).
5. Retiring workspace history stays with the commands that own it (`WORKSPACE
   DESTROY` / `DELETE`, then PACK of the catalog). That is AIF-163 M2's open
   ruling; this compaction does not answer it and does not touch catalog rows.

Measured gap this makes urgent: PACK of the M(16) catalog already removes
deleted rows and **strands** their objects (AIF-163, runtime-proven
2026-09-14). Under these classes those objects are reclaimable only once
their rows are gone, which is exactly the stranded case.

Alternative considered: one retention rule for all memos (keep everything, or
keep only current). Keep-everything makes Access-edited notes grow forever;
keep-current would destroy mini-DB history the moment a container chain is
compacted. Per-payload costs one classification pass, which compaction needs
anyway.

## 5. Staged plan

Each step names its probes; every write probe keeps the WM-10 `CowCheck` DTX
census. Sizes are S/M/L as in the write-mode doc.

| Step | Work | Depends | Proof | Size |
| --- | --- | --- | --- | --- |
| MW-0 | **Measure, no code.** Probes that record today's behaviour, expected red where marked: `read.memo-blank-slot` (CLI APPEND, ODBC SELECT memo; expect the error, G1), `write.memo-blank-slot-prev` (census: prev id), `lock.pack-during-txn` and `lock.zap-during-txn` (CLI PACK while an ODBC transaction holds a staged memo; then commit and read back, G2), `write.memo-wchar-nonascii` (expect `22018`), `write.memo-empty-string`, `write.memo-null-*`, a CLI REPLACE of accented text then an ODBC read (G8), and a growth soak (N updates of one memo, sidecar bytes). | none | inspection report; red results recorded, not fixed | S |
| MW-1 | Blank slot (MW2) in the AIF-172 owner; driver unchanged. | MW-0 | `read.memo-blank-slot` green, prev 0 in census; CTest, curated, memo regression set, memo zoo soak | S |
| MW-2 | PACK/ZAP exclusive (MW3). Built 2026-12-15 PT, see s5a. | MW-0 | `lock.pack-during-txn` refused, table and DTX byte-equal after; PACK specs in curated still green | S-M |
| MW-3 | Unicode memo parameters (MW1), driver only, plus the CLI fix if G8 measured red. | MW-0 | `write.memo-wchar-nonascii` stores and reads back, round trip through .NET and Access; C field still `22018` | S-M |
| MW-4 | Size bound (MW6). | none | one byte over the cap `22001` with no object written; the cap itself writes | S |
| MW-5 | Compaction command (MW4, MW5), CLI only. | MW-2, MW5 ruled, AIF-163 M1/M1a | soak: sidecar returns to live size; every row's memo byte-equal before and after; containers untouched | M-L |

### 5a. MW-2 as built (2026-12-15 PT)

Found by AIF-203 L4 (Linux ODBC oracle): on Linux CLI PACK/ZAP ran inside an
open ODBC write transaction, so COMMIT returned SQL_SUCCESS and the staged
update was lost (copy-on-write census FAIL). Windows refused only because the
OS would not rename a file the driver held open. The owner then ruled MW3 for
all four file-replacing commands, readers included.

- One helper, `xbase::locks::ExclusiveTableHold` (`include/xbase_locks.hpp`).
  It takes `try_lock_table`, which already refuses a foreign table lock, a
  write-intent lock (the ODBC transaction), any foreign record lock, any
  foreign reader lease and a pending commit. No waiting.
- It DETACHES the lock from the area's bookkeeping, because `DbArea::close()`
  calls `release_held()` and every one of these commands closes the area
  before it swaps the files: a plain table lock would be dropped at exactly
  the moment it matters. The hold owns `<table>.dbf.lock` by path until the
  command returns. The renames never touch that name.
- A table lock the caller already held (FLOCK, then PACK) is kept and handed
  back to the reopened area, not removed.
- Taken BEFORE the area is touched (order cleared, memo store closed, area
  closed), so a refusal changes nothing. Message
  `TableExclusiveRefusedText` ("refused -- the table is in use (...)").
- Sites: `cmd_PACK`, `cmd_ZAP`, `cmd_TURBOPACK`, and `fields_mgr.cpp`
  `append_rewrite_table` (FIELDMGR APPEND, the tree's MODIFY STRUCTURE).
- Journal recovery: a table's dead-writer journal is recovered at USE, and all
  four commands need an open table; a live foreign pending commit refuses the
  hold.
- Proof: `dottalkpp_lock_protocol_test` G9 (each foreign holder refuses, a
  refusal leaves nothing, the hold survives close, own FLOCK handed back);
  probes `lock.pack-during-txn` and `lock.zap-during-txn` now want the
  refusal, COMMIT success, the staged memo read back and Cow PASS on BOTH
  platforms (the AIF-203 Linux known-gap overrides are removed).
- Measured 2026-12-15 PT, cloud Linux (Ubuntu 24.04, g++ 13.3, unixODBC
  2.3.12): lock test PASS, and red with the detach line removed (5 G9 checks
  fail); both probes PASS with the MW3 CLI and FAIL with the pre-MW3 CLI;
  ODBC inspection nolmdb 239 PASS / 3 expected-red / 0 known-gap / 0 FAIL /
  2 SKIP, lmdb 246 / 3 / 0 / 0 / 3; a planted foreign reader lease refuses all
  four commands with nothing changed; REGRESSION CURATED SUITE verdicts
  identical to the pre-MW3 binary (cloud environment gaps unchanged);
  m16_guard_regression transcript and FIELDMGR_APPEND markers identical.
  Windows (MSVC) proof is the Grimwood check, owed.

MW-1 and MW-2 are correctness and should go first. MW-3 is the one users will
notice. MW-5 can wait for a real sidecar that hurts.

Each engine step also runs the gates WM-10 ran: journal gate, SQLSEL 18,
curated, CTest, driver ctest, ODBC inspection in both flavors, and the memo
regression set.

## 6. Not in scope

Memo reads beyond G1 (search predicates on memos, `LIKE` on LONGVARCHAR),
streaming long data to the store, positioned updates (`SQLSetPos`), memo
compression (parked by the owner in AIF-163), and any FPT/DBT write.

## 7. The PDLC method: friction found, improvements proposed

Derald asked for notes on the method itself. What got in the way while doing
this scoping, and what would fix each.

| # | Friction | Proposed fix |
| --- | --- | --- |
| P1 | **The brief was stale by one commit.** It said memo DML is refused; WM-10 had landed hours earlier. Nothing short of reading a 2,121-line doc's progress log, or the user manual, says what is supported today. | The method's definition of done already requires an updated **capability matrix**, but none exists. Add one (a table in the driver contract, one row per capability: supported / refused with SQLSTATE / planned, with the probe id and commit), updated in the same commit as each step. A brief cites it and its baseline commit. |
| P2 | **The method doc's classification block is stale.** `X64BASE_ODBC_PDLC_V1.md` still says `sdlc_lane: design`, `proof_state: source inspection; no ODBC runtime proof` and `next_gate: connection-owned query context`, while the driver is at 0.3.2 with 201/209 inspection passes. | Per the house rule against perishable literals, replace those fields with a pointer to the capability matrix and the latest release note, or update them in each release commit. |
| P3 | **Two numbering schemes.** The method's backlog is ODBC-00..06; the work ran as WM-1..WM-14 plus ODBC-0NN slices. Neither doc maps one onto the other. | One line per WM step naming the ODBC-0N backlog item it advances; or retire the ODBC-0N table as superseded. |
| P4 | **The scoping doc became the build log.** Section 15.1 is most of the write-mode doc's 2,121 lines. Rulings and design are hard to find under progress entries. | Freeze a scoping doc once its rulings are ruled; keep progress in a separate `..._PROGRESS_V1.md` or in the run directories the entries already cite. |
| P5 | **Rulings live in five places** (D1-D7 in the SQLsel hand-off, OW1-OW13 in the scoping doc, W-a..W-g in the FPT doc, blank N/F in the contract, T-field UTC in s15.2) and none is in `R_RULING_REGISTER_V1.md`. | One row per owner ruling in the register, pointing at the doc that explains it. This doc's MW rulings would be the first to follow that. |
| P6 | **A design claim drifted from the code without anything noticing.** s5.2 says PACK and ZAP are refused while a writer holds the table; they take no lock (F10). | Every "is refused" or "guarantees" sentence in a design doc either names the probe that proves it or carries [I]. A probe id in the doc is cheap to grep against `probes.psd1`. |
| P7 | **Cross-lane defects stay "reported, not changed".** WM-10 recorded the `prev 0x2020...` oddity; AIF-163 had found the same blank-slot defect in September; nobody connected them to an ODBC read failure. | A "reported, not changed" note gets an owner lane and an open-item row in `coordination/OPEN_ITEMS.md` the same day, so the next lane that touches it finds it. |

What worked and should stay: the [V]/[I]/[DOC] marks (they made the stale
brief visible in minutes), numbered rulings with one recommendation each, the
DTX census on every memo write probe, and "measure first, then build" as a
standing first step.


## 8. MW-0 results (2026-12-07)

Fixture-only measurement, not approval of MW1-MW10 or an engine/driver fix.
The completed Windows runs were recovered from the interrupted Codex session;
their five harness-file hashes still match the working files at closeout.

| Flavor | Report stamp | PASS | EXPECTED-RED | FAIL | Baseline retained |
| --- | --- | --- | --- | --- | --- |
| nolmdb | 20261206-215232 | 208 | 4 | 0 | all 201 prior probe IDs PASS |
| lmdb | 20261206-215400 | 216 | 4 | 0 | all 209 prior probe IDs PASS |

Reports: `tools/odbc_inspect/reports/ODBC_INSPECTION_20261206-215232.json`
and `tools/odbc_inspect/reports/ODBC_INSPECTION_20261206-215400.json`, with
matching Markdown reports. The JSON `Measurements` retain raw DTX census,
script bytes, process code page, diagnostics and readback for all 11 MW-0 probes.
Both reports record development `9ff84867c` plus the enumerated dirty inputs;
they are not represented as fresh runs against the later closeout commit.

| Gap / inference | Measurement in both flavors | Disposition |
| --- | --- | --- |
| G1; s0 item 1; F8 runtime inference | `read.memo-blank-slot`: SQL_ERROR/HY000. `write.memo-blank-slot-prev`: writes and reads `first write`, but links to previous ID 2314885530818453536 (0x2020202020202020). | Confirmed; both expected-red. No repair. |
| G2; s0 item 2; F10 runtime inference | PACK and ZAP cannot rename the open DBF on Windows; commit succeeds and the staged text reads back. PACK survivors are ID 1 and ID 3 with their correct memos. | Refuted for these measured Windows cases: the predicted bad commit did not occur. Absence of an explicit table lock remains source-evidenced; portable safety is unproven. |
| G3 | `write.memo-wchar-nonascii`: accented UTF-16 parameter refused with 22018; table bytes unchanged. | Confirmed current refusal, expected-red. |
| G4 | Ten successful updates; sidecar sizes 4240, 4304, 4368, 4432, 4496, 4560, 4624, 4688, 4752, 4832 bytes (initial 4176). | Growth observed; copy-on-write passes after every step and for the full run. No compaction or unbounded-size claim measured. |
| G6 | Empty string creates a zero-byte text object, prev 1, and reads as empty. Declared-NULL accepts NULL and reads NULL; not-NULL refuses 23000 with unchanged table bytes. | Confirmed current behavior; MW7 remains a proposed contract. |
| G8 | Explicit UTF-8 script stores `636166c3a9`, strict UTF-8 valid, and wide ODBC read returns the accented text. Explicit ACP 1252 script stores `636166e9`, invalid UTF-8; wide fetch reports 22018. | Confirmed conditional encoding defect for ANSI input; refuted for explicit UTF-8 input. ANSI case expected-red. Interactive console input was not measured. |
| G5, G7, G9, G10 | No new size-bound, lost-update or foreign/container-write experiment in MW-0. Existing inspection baseline stays PASS. | Existing classifications and owner gates unchanged. |

Every MW-0 probe retained the CowCheck census. PACK/ZAP only target guarded
`t_mw_*` copies below the inspection run's fixture-write root. Windows file
sharing is not evidence that MW3's exclusive-lock contract is implemented.
No real-table damage was observed and no stop condition requiring a ruling was hit.

Windows CLI Release build and both five-test ODBC CTest suites passed in the
original run. WSL confirmation and the scoped closeout are recorded in
`docs/maintenance/SESSION_CLOSEOUT_ODBC_MW0_2026-12-07.md`.
Initial failed probes remain as provenance: the first blank-slot expectation
and the first G8 probe-file encoding were corrected in the harness, not in the
engine. Final reports above supersede those initial verdicts.

## 9. Outside reviews (2026-12-06)

Two hosted AIs reviewed this lane; their reports are opinions, filed in the
project's outside-assessments folder, checked by Claude before anything here
changed.

- **ChatGPT web** (`member.ai.chatgpt.openai`, read at `0598f8ee7`): agreed
  with all nine open rulings, with changes. Adopted above: MW1 (the driver
  knows the code page; narrow policy ruled 2026-12-06: ANSI code page both ways), MW3 (hold the lock,
  do not check-then-act), MW6 (characters vs bytes), MW7 (`'' = NULL` is
  UNKNOWN), MW8 (row-version predicate for ODBC-04). MW4's point that memos of
  deleted, still-recallable rows must be kept is already s4.1 step 1.
- **Grok** (`member.ai.grok.xai`, read at `be3cac1ca`), on the ODBC contract's
  SQLSTATEs generally: HY000 is used where a specific code fits; an audit is in
  the Codex hand-off of 2026-12-06 s4, report-only. Its claim that ODBC 3.x
  folded 22008 into 22007 is wrong: 22008 (datetime field overflow) still
  exists.

---

## Good Neighbor

WHAT_CHANGED: this new document; a three-line pointer at the end of s8 in
  `X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md`. No code, no other document.
WHOSE_AREA: AIF-177 (steward `member.ai.codex`); touches AIF-163, AIF-172 and
  AIF-180 only by reference.
AUTHORIZATION: the owner asked for memo-write scoping in the project chat,
  2026-12-05 PT, relayed by the coordinator.
VERIFY: re-read the cited lines at `6a26721b5`.
UNDO: delete this file and the pointer.
