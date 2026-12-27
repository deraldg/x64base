# Table File Set ("Bill of Materials") -- Scoping V1

    status   : review-needed. Scoping only. NO CODE WAS WRITTEN.
    author   : member.ai.claude (project thread, 2026-12-08)
    owner    : member.derald
    asked    : one authoritative list of every file (and catalog row) a
               dBASE / x64 table owns, consulted by every command and script
               that deletes, copies, moves, overwrites, packs, bundles or
               promotes a table, plus a gate that fails on a bypass.
    platform : every runtime measurement below is Windows x64, the Release
               dottalkpp.exe staged by datarun.ps1 (build `ad6aa8f8`,
               Dec 08 2026 12:30), in a scratch sandbox
               (DBF/INDEXES/LMDB `.../SANDBOX/BOMPROBE`) that was removed
               afterwards. Everything else is source-read at `60be24363`.
    lane     : none claimed. Proposed ruling P-14 asks whether this gets an
               AIF number.
    update   : 2026-12-08, owner "yes" to fixing the data-loss defects now.
               M1 (ERASE / CREATE OVERWRITE tag-family over-match), M2 and M4
               (COPY TO, COPY TO AS X64 memo loss), M5 (SORT TO memo loss and
               output folder) and COPY TABLE's `.dtx` root (R151) are FIXED
               in the same commit as this update; graded by REGRESSION spec
               TABLE_FILE_SET (10 markers, 6 red on the pre-change build).
               M6 and everything in sections 5-7 remain unruled scope.

---

## 0. Summary for the owner

1. **There is no single list today. There are at least twelve**, in C++,
   Python and PowerShell, and no two agree (section 3). The newest and best
   one is `include/cli/table_companions.hpp`, extracted from ERASE this
   morning for DDL CREATE ... OVERWRITE.
2. **That list has a real defect, measured, and it shipped into a second
   consumer today.** Its tag-family scan treats any `.inx`/`.idx` whose stem
   STARTS WITH the table stem as the table's. `ERASE BOMA CONFIRM` deleted
   `BOMAB_ID.inx`, the index of a different table, `BOMAB` (section 4, M1).
   Since `60be24363`, `DDL CREATE DBF ... OVERWRITE` uses the same list, so
   recreating `INV` would also retire `INVITEM_*.inx`. **Recommend fixing this
   now, ahead of the rest of this scope** (P-03).
3. **Copying an x64 memo table silently loses the memos** in three of the four
   copy verbs measured: plain `COPY TO`, `COPY TO ... AS X64` and `SORT TO`
   each produced a table whose memo field reads empty, with no warning. Only
   `COPY TO ... WITH SIDECARS` kept them (section 4, M2-M5).
4. The design proposed (section 6) is a **code registry as the authority**,
   with a **generated table and JSON as its projection** for DDICT, Python
   tools and the user, a **`TABLE FILES <t>` command** to show the set, and a
   **ratcheting call-site gate** modelled on
   `tools/staging/check_field_write_callers.py` /
   `check_append_callers.py`.
5. Section 7 lists 14 open questions as proposed rulings.

---

## 1. Prior art read before designing

| What | Where | What it gives this scope |
|---|---|---|
| ERASE's companion list, now shared | `include/cli/table_companions.hpp` (`same_stem_companions`, `is_overwrite_retired`); callers `src/cli/cmd_erase.cpp:171`, `src/cli/cmd_ddl.cpp:1112` | The best existing list. Header-only on purpose so two targets cannot disagree. Already knows the TBJ journal is named from the FILENAME, not the stem. |
| COPY's three lists | `src/cli/cmd_copy.cpp`: `copy_sidecars()` ~270, `remove_conversion_artifacts()` ~419, `kTableCompanions` / `kIndexContainers` ~836 | Its own comment (~722) already says the lists disagree and that "which of its two lists is right is a question for the COPY contract and its owner". |
| R151 (2026-10-21) | `docs/ai-friendly/R_RULING_REGISTER_V1.md` | Records the trap that `.dtx` is classed as an INDEX container under IDXROOT in COPY TABLE while it actually sits beside the DBF, so a memo table and its store do not travel together when the roots differ. Also: the archive unit is the PAIR (table + memo store). |
| R136 (2026-08-31) | same register | Multi-file restructures need write-ahead intent; "a stale index that refuses is recoverable, a stale index that answers is wrong". The file set is the member list any such journal needs. |
| OI-062 | `coordination/OPEN_ITEMS.md` | Opening an x64 table without its `.dtx` CREATES one. This is why the memo loss in M2-M4 is silent: the copy has no store, USE makes an empty one, every memo reads blank. |
| Scratch-table convention | `include/dottalk/scratch_sidecar.hpp` (AIF-133) | The registration model this scope copies: "Add a new scratch form by adding it HERE, not beside its writer." |
| Call-site ratchet gates | `tools/staging/check_field_write_callers.py` (AIF-156), `tools/staging/check_append_callers.py` (OI-045) | The gate model: one funnel plus a static gate proving nobody goes around it, with a committed baseline that may only shrink. |
| Database ecology | `labtalk/registries/database_ecology.yaml`, `tools/database_ecology/database_ecology.py` | Already finds orphans this scope would prevent, e.g. `orphan.autodbf_probe_lmdb`: "quarantine tests create and erase the DBFs but the LMDB environments remain". Its `SIDECAR_SUFFIXES` is the only list that knows the DDL receipts. |
| Field-rules survey + owner ruling | project memory `field-rules-per-database`; thread "Design per-workspace field rules" | Rules move to per-database `SYSRULE` / `SYSRULEBIND` tables. That makes a table's file set include CATALOG ROWS, not only files. |
| R139 | `AI_PRIMARY_KEY_POLICY_CHARTER_V1.md` | PK/unique declarations go in a catalog table: another row-member. |
| DDICT | `docs/datadict/contracts/DDICT_FEED_CONTRACT_V1.md`, `src/datadict/ddict_catalog_paths.cpp` | DDICT records tables and fields but has NO file-kind vocabulary; `find_cdx_file` is yet another private locator with hard-coded roots. |
| Promotion scripts | `tools/staging/promote_data_fixtures.ps1`, `tools/staging/rebuild-staging.ps1` | Each carries its own include filter and deny regex. |

**A naming collision to settle first.** In this tree "sidecar" already means
the repository age-out folder `D:\code\ccode.sidecar` and
`SIDECAR_RETENTION_AND_AGING_CONTRACT_V1.md`. Using it for table files too
makes searches return the wrong half. This doc says **table file set** and
**member**; P-01 asks to make that the name.

---

## 2. Every member kind a table can own

Measured from string literals in `src/`, `include/`, `bindings/` and the
runtime probe. "Root" is the path slot it resolves under.

| # | Member | Name pattern | Root | Role | Notes |
|---|---|---|---|---|---|
| 1 | Table | `<stem>.dbf` | DBF | primary | |
| 2 | x64 memo store | `<stem>.dtx` | DBF (beside the table) | table data | `memo_auto.cpp`, `tabledata.cpp` use `replace_extension(".dtx")`. COPY TABLE wrongly looks under IDXROOT (R151). |
| 3 | FoxPro / VFP memo | `<stem>.fpt` | DBF | table data | |
| 4 | dBASE memo | `<stem>.dbt` | DBF | table data | |
| 5 | CDX container | `<stem>.cdx` | INDEXES | index | |
| 6 | CDX metadata | `<stem>.cdx.meta` | INDEXES | index | |
| 7 | LMDB env for the CDX | `<stem>.cdx.d/` (DIRECTORY) | LMDB | derived index | Measured: 0 `.cdx.d` under `data/indexes`, 25 entries under `data/lmdb`. Up to 53 GB (`promote_data_fixtures.ps1`). |
| 8 | CNX container | `<stem>.cnx` | INDEXES | index | |
| 9 | INX container | `<stem>.inx` | INDEXES | index | |
| 10 | IDX | `<stem>.idx` | INDEXES | index | |
| 11 | Tag-named single indexes | `<stem>_<tag>.inx`, `.idx` | INDEXES | index | `INDEX ON ID TAG BOMAB_ID` wrote `BOMAB_ID.inx`. Ownership today is guessed by prefix (M1). |
| 12 | Index stub | `<stem>.dti.json` | DBF | index metadata | |
| 13 | Authored schema | `<stem>.schema.json` | DBF | AUTHORED input | ERASE deletes it; OVERWRITE keeps it (P-06). |
| 14 | DDL receipts | `<stem>.ddl.json`, `.load.json`, `.indexes.json` | DBF | receipts | Written by `cmd_ddl.cpp` ~1194-1250. In NO engine list (M6). |
| 15 | Table-buffer journal | `<file>.dbf.tbj` | DBF | journal | Filename-based. Replayed on USE. |
| 16 | Journal lock | `<file>.dbf.tbj.lock` | DBF | lock | |
| 17 | Table lock | `<file>.dbf.lock`, `.lock.pending` | DBF | lock | `xbase_locks.cpp` ~195-206 |
| 18 | Record locks | `<file>.dbf.lock.<recno>`, `.lock.r<...>` | DBF | lock | `xbase_locks.cpp` ~209, 732 |
| 19 | PACK / ZAP / TURBOPACK scratch | `<stem>.zap.tmp.dbf`, `.zap.bak.dbf`, `.turbo.tmp.*`, `.turbo.bak`, `.pack.tmp.*` | DBF | scratch | Exist only mid-operation or after a crash. |
| 20 | FIELDMGR scratch | `<stem>.__fldtmp.dbf`, `.__fldbak.dbf` | DBF | scratch / backup | Registered in `scratch_sidecar.hpp`; `__fldbak` is KEPT. |
| 21 | Field rules (today) | `SCHEMAS/tables/<TABLE>.rules`, shared `SCHEMAS/rules.meta` | SCHEMAS (walked up from the DBF) | rule binding | Keyed by table NAME. |
| 22 | Field rules (ruled) | rows in `SYSRULEBIND` (and the rules they cite in `SYSRULE`) | per-database catalog | row-member | New. |
| 23 | Key declarations (R139) | rows in `SYSKEY` + `SYSKEYFLD` (UNIQUE keys); the PRIMARY key stays in the x64 header | per-database catalog | row-member | Built 2026-12-23 PT, DQ-0149 K1 (`src/cli/key_catalog.cpp`). |
| 24 | Workspace references | `AREA` lines in saved postures; MINIDB payloads | workspace catalog | row-member / copy | A saved posture names the table by path. |
| 25 | DDICT rows | rows keyed `DDICT:<family>:<table>:<id>` | DDICT catalog | row-member | Documentary. |
| 26 | Relations | `.relations/relations.json` entries naming the table | cwd | row-member | `relations_boot.cpp` |
| 27 | RAM CDX stale mark | `<stem>.cdx.stale` | INDEXES (RAM disk only) | index state | Added 2026-12-17 PT, ruling D2 A (AIF-202). One byte, written by the first edit after a build of a native CDX on the RAM disk, read on open, removed by REINDEX CDX; `src/xindex/cdx_native_backend.cpp`. Listed in `table_companions.hpp`. |
| 28 | Key indexes | `<stem>.kix/<KEY_NAME>/` (one LMDB env per key, plus `stamp.txt`) | LMDB root | index state (derived) | Added 2026-12-23 PT, DQ-0149 K2 (owner card "Key index of its own"). One per multi-field PRIMARY key (`PK_<TABLE>`) and per UNIQUE key in SYSKEY; built and rebuilt by `VALIDATE UNIQUE KEY` when the stamp is stale; `src/cli/key_index.cpp`. Listed in `table_companions.hpp`, so ERASE removes it. |
| 29 | Foreign keys | rows in `SYSFKEY` + `SYSFKEYFLD` naming the table as child or parent | per-database catalog | row-member | Added 2026-12-27, DQ-0279 FK2 (`src/cli/fkey_catalog.cpp`). ERASE drops the rows where the table is the child, and is refused while a live child names it. |

Not members (checked and excluded): `.erz` ersatz profiles, `.dtschema(s)`
postures (they reference tables, row 24), `X64MemoStore`'s `.lob`/`.meta`
(dead code per AIF-079: `make_x64_memo_store` has no caller).

**Two shapes, not one.** Rows 1-20 are FILES addressed by name from the
table's path. Rows 21-26 and 29 are ROWS (or text lines) in some other store that
NAME the table. A design that only lists files will have the same blind spot
the rules ruling just created.

---

## 3. Every manipulator, and what it misses

Legend: Y handles it, **-** misses it, n/a does not apply, (src) source-read,
(M#) measured in section 4. Columns are the member numbers above, grouped.

| Manipulator | Where | dbf | memo dtx/fpt/dbt | cdx+meta | lmdb env | cnx/inx/idx | tag family | dti/schema | DDL receipts | tbj | locks | rules / rows |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| ERASE | `cmd_erase.cpp` -> companions | Y | Y | Y | Y | Y | **over-matches (M1)** | Y (deletes authored schema) | **- (M6)** | Y | - | - |
| DDL CREATE ... OVERWRITE | `cmd_ddl.cpp:1112` -> companions | rewrite | Y | Y | Y | Y | **over-matches (M1, src)** | keeps schema | rewrites | Y | - | - |
| COPY TO | `cmd_copy.cpp` | Y | **- data loss (M2)** | - | - | - | - | - | - | n/a | - | - |
| COPY TO ... WITH SIDECARS | `copy_sidecars()` | Y | dtx only (M3) | **- (looks beside the DBF)** | - | **- (looks beside the DBF)** | - | dti only | - | n/a | - | - |
| COPY TO ... AS <flavor> | `logical_copy_to_as` | Y | **- data loss (M4)** | - | - | - | - | - | - | n/a | - | - |
| COPY TO AS cleanup on failure | `remove_conversion_artifacts()` | Y | Y | Y (beside DBF only) | **- (looks for `.cdx.d` beside DBF)** | partial | - | dti | - | - | - | - |
| COPY TABLE [WITH INDEXES] | `kTableCompanions` / `kIndexContainers` | Y | dbt/fpt Y; **dtx looked for under IDXROOT (R151)** | Y | **- (looks under IDXROOT; env lives under LMDB, census above)** | Y | - | - | - | n/a | - | - |
| SORT TO | `cmd_sort.cpp` | Y but **wrong root (M5)** | **- data loss (M5)** | n/a | n/a | n/a | n/a | - | - | n/a | - | - |
| PACK | `cmd_pack.cpp` | rewrite | dtx rebuilt; fpt/dbt refused | leaves stale, fingerprint refuses (R136) | stale | stale | stale | - | - | (src) | - | n/a |
| ZAP / TURBOPACK | `cmd_zap.cpp`, `cmd_turbo_pack.cpp` | rewrite | refuse memo tables | marks dirty | - | marks dirty | - | - | - | - | - | n/a |
| FIELDMGR restructure | `fields_mgr.cpp` | rewrite + `__fldbak` | token kept, store untouched (R136) | detaches (self-announcing) | - | - | - | - | - | - | - | - |
| IMPORT / IMPORTSQL | `cmd_import*.cpp` | append | n/a | maintained since `60be24363` | - | Y | - | - | - | n/a | - | - |
| BUILDLMDB | `cmd_buildlmdb.cpp` | n/a | n/a | reads | rebuilds | n/a | n/a | n/a | n/a | n/a | - | n/a |
| WORKSPACE SAVE ... MINIDB | `build_minidb_container()` ~3301 | Y | dtx via memo backend (src) | controlling order file only; **no `.cdx.meta`** | **-** | controlling order only | - | - | - | - | n/a | posture only |
| BBS store rewrite | `src/bbs/bbs_store.cpp:97` | Y | dbt/fpt only, **no dtx** | - | - | - | - | - | - | - | - | n/a |
| Identity store rewrite | `src/identity/identity_dbf_store.cpp:96` | Y | dbt/fpt only, **no dtx** | - | - | - | - | - | - | - | - | n/a |
| ODBC driver (locator only) | `bindings/odbc/src/session.cpp` `bound_index` ~86 | reads | dtx beside table | own probe order | n/a | own probe order | - | n/a | n/a | n/a | n/a | n/a |
| DDICT catalog locator | `src/datadict/ddict_catalog_paths.cpp:137` | reads | dtx probe | own hard-coded roots | n/a | - | - | n/a | n/a | n/a | n/a | n/a |
| promote_data_fixtures.ps1 | `tools/staging/` | Y | **- (filter names no memo extension)** | **cdx only, no `.cdx.meta`** | excluded on purpose | Y | Y | - | - | - | n/a | - |
| rebuild-staging.ps1 | `tools/staging/` | deny-regex only | - | - | excluded | - | - | - | - | - | - | - |
| database_ecology.py | `tools/database_ecology/` | scans | - | - | finds orphans | - | - | - | **Y (only list that has them)** | - | - | - |
| Other Python / PS tools | 42 files under `tools/` hard-code a table extension (count measured) | varies | varies | varies | varies | varies | | | | | | |

There is **no RENAME, MOVE or BACKUP verb** today (checked: no
`command: RENAME|MOVE|BACKUP|RESTORE` usage block in `src/cli`). When one is
built it should be the file set's first consumer from day one (P-12).

---

## 4. Measurements (Windows, 2026-12-08, sandbox, cleaned up)

Fixture: `CREATE X64 BOMA (ID N(4), MARK C(10), BODY M)`, two rows with
memos, `CDX CREATE`, `CDX ADDTAG ID`, `BUILDLMDB YES`; `CREATE BOMAB (ID N(4))`
with `INDEX ON ID TAG BOMAB_ID`; three hand-made empty files
`BOMA.ddl.json`, `BOMA.indexes.json`, `BOMA.load.json` standing in for DDL
receipts. File set before the probe:

    [dbf]      BOMA.dbf BOMA.dtx BOMA.ddl.json BOMA.indexes.json BOMA.load.json BOMAB.dbf
    [indexes]  BOMA.cdx BOMA.cdx.meta BOMAB_ID.inx
    [lmdb]     BOMA.cdx.d

- **M1. ERASE deletes another table's index.** `ERASE BOMA` dry run listed,
  and `ERASE BOMA CONFIRM` deleted, six files including `BOMAB_ID.inx`.
  `BOMAB.dbf` survived without its index. Cause: `istarts_with(stem, "BOMA")`
  in `table_companions.hpp`. DDL CREATE ... OVERWRITE iterates the same list
  (source-read, not run).
- **M2. COPY TO loses memos silently.** `COPY TO BOMC` printed
  "Copied DBF to ...BOMC.dbf". `USE BOMC` then `? BODY` printed an empty
  value. `BOMC.dtx` existed afterwards, empty of BOMA's objects (OI-062: USE
  created it).
- **M3. COPY TO ... WITH SIDECARS keeps memos.** "COPY SIDECARS: found 1,
  copied 1"; `BOMD` memo read `memo one`. The CDX, its meta and env did not
  travel (they are under the INDEXES / LMDB roots; the spec list looks beside
  the DBF).
- **M4. COPY TO ... AS X64 loses memos silently.** "Copied table to
  ...BOME.dbf [X64]"; `BOME` memo read empty.
- **M5. SORT TO writes outside the DBF root and loses memos.**
  `SORT TO BOMS ON ID` reported "wrote 2 -> BOMS.dbf", but the file landed in
  the data root (`dottalkpp/data/BOMS.dbf`), not the DBF slot, so `USE BOMS`
  failed. Opened by full path, its memo read empty. (The wrong-root part is a
  separate defect, noted here and not scoped.)
- **M6. ERASE leaves the DDL receipts.** After `ERASE BOMA CONFIRM` the three
  `.json` receipts remained; they would be read as belonging to the next
  `BOMA`.

Residue: none. The probe tables were erased with ERASE, the hand-made `.json`
files, `data/BOMS.dbf`, `data/BOMS.dtx` and the three `bomprobe` directories
were removed by hand. `git status -uall` shows nothing from the probe.

---

## 5. Why a list is not enough

The twelve lists in section 3 exist because each verb needed a list and
writing one was cheaper than finding the others. A thirteenth list, however
good, repeats that. What is missing is:

1. **One enumerator** that every consumer calls, so a new member kind reaches
   all of them at once.
2. **Per-operation intent declared with the kind**, because "belongs to the
   table" is not one answer: ERASE deletes a `.cdx.d`, COPY should not carry
   53 GB of derived env, promotion must exclude it, OVERWRITE retires it,
   PACK makes it stale.
3. **Exact ownership** instead of name guessing (M1).
4. **Row members**, because rules, keys and workspace postures name tables in
   other stores.
5. **A gate**, because OI-037 measured ungated obligations in this tree at 33
   percent compliance against 83-94 for gated ones.

---

## 6. Proposed design

### 6.1 Where the file set lives: code is the authority, a table is its projection

- **Authority: a header-only C++ registry**, successor to
  `table_companions.hpp`, e.g. `include/xbase/table_fileset.hpp`
  (namespace `dottalk::fileset`). It must be code because the engine needs it
  before any table can be opened (ERASE, USE's journal replay, OVERWRITE), and
  it stays header-only for the reason `table_companions.hpp` gives.
- **Projection: generated, never hand-edited.**
  - a JSON export (`dottalkpp --fileset-json`, or written by metacollect) that
    Python and PowerShell tools read instead of hard-coding extensions;
  - an x64 catalog table `SYSFILEKIND` in the system catalog, so DDICT,
    ODBC and the user can query it;
  - a gate (6.4) fails when either projection is out of date.

  The reverse (a table as authority, code reading it) is rejected: it makes
  ERASE depend on a table that ERASE could be erasing, and it is the
  bootstrapping shape R139 already avoided.

### 6.2 What one registry entry declares

```text
kind        DTX_MEMO
pattern     STEM + ".dtx"          (or FILENAME + ".tbj", STEM + "_" + TAG + ".inx", ...)
root        DBF                    (DBF | INDEXES | LMDB | SCHEMAS | CATALOG)
shape       FILE                   (FILE | DIR | ROWS)
role        TABLE_DATA             (PRIMARY | TABLE_DATA | INDEX | DERIVED | AUTHORED | RECEIPT | JOURNAL | LOCK | SCRATCH | BINDING)
on_erase    DELETE                 (DELETE | KEEP | REFUSE_IF_LIVE)
on_copy     CARRY                  (CARRY | REBUILD_AT_DEST | DROP | REFUSE)
on_rename   RENAME
on_overwrite RETIRE
on_pack     REWRITE                (REWRITE | INVALIDATE | REFUSE)
on_bundle   CARRY                  (MINIDB, backup)
on_promote  INCLUDE                (INCLUDE | EXCLUDE | DERIVE)
```

Every `on_*` is mandatory: the entry type has no defaults, so a new kind that
forgets an operation does not compile. That is the registration rule, in the
same words `scratch_sidecar.hpp` uses: **add a new member kind HERE, not
beside its writer.**

API, deliberately small:

```text
fileset::enumerate(dbf_path, roots) -> vector<Member{kind, path, exists, shape}>
fileset::for_op(members, Op)        -> the members and the disposition for that op
fileset::row_members(table_ident)   -> rule bindings, key rows, posture refs, DDICT rows
```

Row members are resolved through small provider hooks registered by the
subsystem that owns the store (rules registers `SYSRULEBIND`; workspace
registers posture references), so `src/xbase` does not learn about rules.

### 6.3 Ownership of tag families (fixes M1)

A file `<X>_<T>.inx` belongs to table `<S>` only when `<X>` equals `<S>`
exactly, with `_` as the separator, AND no table named `<X>_<T>` (or any
longer stem that is a prefix of the file) exists in the DBF root. Longest
existing stem wins. Better still where available: the container or catalog
records which table built the tag, and that record wins over the name.

### 6.4 The gate

`tools/staging/check_table_fileset_callers.py`, run by `prepush_gate.py`,
modelled on `check_field_write_callers.py`:

- scans `src/`, `include/`, `bindings/` and `tools/` for table-member
  extension literals (`".dtx"`, `".fpt"`, `".dbt"`, `".cdx"`, `".cdx.meta"`,
  `".cdx.d"`, `".cnx"`, `".inx"`, `".idx"`, `".tbj"`, `".dti.json"`, the DDL
  receipts) and for `replace_extension(".` on a table path;
- every hit outside the registry is a site, keyed like the existing gates;
- a committed baseline lists today's sites; the count may only go DOWN; a new
  site fails the gate with a message naming `fileset::enumerate`;
- second check: the generated JSON and `SYSFILEKIND` match the registry;
- advisory for one cycle, then hard.

Plus one graded REGRESSION spec, `FILESET`, that builds every FILE kind in a
sandbox and asserts per operation: ERASE leaves nothing, COPY carries the
memo, OVERWRITE retires the derived set and keeps the authored schema, a
neighbouring table's family survives. M1-M6 above are its negative controls.

### 6.5 User surface

`TABLE FILES <table>` (or `FILES <table>`; P-13) prints the set: kind, root,
path, exists, size, and what ERASE / COPY would do with each. ERASE's dry run
becomes a call to the same printer.

### 6.6 Migration order (no code until ruled)

1. Fix M1 inside `table_companions.hpp` (small, both consumers benefit).
2. Introduce the registry with today's `table_companions` behaviour, add the
   DDL receipts (M6), move ERASE and OVERWRITE onto it.
3. Gate in advisory mode with the baseline.
4. COPY family onto it; this is where M2-M4 get fixed and P-07 is applied.
5. MINIDB, BBS / identity stores, ODBC and DDICT locators.
6. Python and PowerShell tools onto the JSON.
7. Row members: SYSRULEBIND first (it is new and can be born registered), then
   posture references.
8. Gate goes hard.

---

## 7. Open questions, as proposed rulings

| # | Question | Proposed ruling |
|---|---|---|
| P-01 | What is it called? | **"Table file set"**, members, member kinds. Not "sidecar", which already names the age-out folder and its retention contract. |
| P-02 | Code, table, or both? | **Code is the authority; `SYSFILEKIND` and a JSON export are generated projections**, gated for drift (6.1). |
| P-03 | Fix M1 now or with the lane? | **Now**, as its own small change: it deletes another table's index and shipped into DDL OVERWRITE today. Needs the owner's go (engine). |
| P-04 | How is tag-family ownership decided? | Exact stem + `_` separator, longest existing stem wins; a builder record in the container overrides the name (6.3). |
| P-05 | Are the DDL receipts members? | **Yes.** ERASE deletes them; OVERWRITE rewrites them; COPY drops them (they describe how THAT table was built). |
| P-06 | Does ERASE delete the authored `<stem>.schema.json`? | **No by default** (today it does). It is input a person wrote; `ERASE ... ALL` (or similar) removes it. Matches OVERWRITE, which already keeps it. |
| P-07 | Should COPY TO carry the memo store by default? | **Yes.** A memo table copied without its store is data loss (M2, M4). WITH SIDECARS keeps its meaning for indexes. If the copy cannot carry the store, refuse with nothing written. |
| P-08 | Do derived LMDB envs travel on COPY / bundle? | **No: REBUILD_AT_DEST.** Carry the CDX and meta, mark the destination for BUILDLMDB, never ship 53 GB. Promotion keeps excluding them. |
| P-09 | What happens to locks on ERASE / OVERWRITE / RENAME? | **Refuse while a live lock is held** (pid-stamped owner alive); delete stale lock files with the table. |
| P-10 | What happens to rule bindings? | ERASE deletes the table's `SYSRULEBIND` rows and leaves `SYSRULE` definitions alone. COPY into another database carries the bindings and refuses if a cited rule is missing there (no silent loss of a constraint). |
| P-11 | Where does `.dtx` live, for good? | **Beside the DBF, role TABLE_DATA.** COPY TABLE's IDXROOT lookup (R151) is corrected by moving it onto the registry. |
| P-12 | RENAME / MOVE / BACKUP verbs? | Not in this scope. When built, they are registry consumers from the first commit and the gate enforces it. |
| P-13 | User command name? | `TABLE FILES <t>`; ERASE's dry run reuses its printer. |
| P-14 | Lane number? | Claim one AIF for this lane (registry, gate, migration). M1 stays a standalone fix so it does not wait for the lane. |

Out of scope, noted so they are not lost: SORT TO writing to the data root
instead of the DBF slot (M5); the multi-file atomicity journal itself (R136,
AIF-160 owns it).

---

## 8. What a next session needs

- Nothing here is time-boxed and nothing lives in an environment variable.
- The probe left no files. Re-run it from section 4's fixture to reproduce.
- Engine code was not touched; `include/cli/table_companions.hpp` is still
  the M1 site.
- Nested BOMs (table, database, workspace) and a workspace rule overlay as a
  workspace-BOM member are sketched, UNOFFICIAL, in
  `FIELD_RULES_PER_DATABASE_SCOPING_V1.md` section 10 (2026-12-09). Its R-x
  (a declared-but-missing member is an error at USE / WORKSPACE OPEN) and R-y
  (a BOM records only exceptions to folder conventions) bear on this lane's
  registry; read them before building `fileset::enumerate`.
