# DEV-43 CNX: the Keyless Permutation Index Container

```yaml
page_id: DEV-43
title: "CNX: the Keyless Permutation Index Container"
status: DRAFT
review: PENDING
anchor: ANCHOR-X64-INDEXING
last_verified: 2026-12-08
evidence_classes: [SOURCE, MEASURED]
lane: XIDX-TXN-02
related_lanes: [AIF-043, AIF-079, AIF-080, AIF-099, AIF-157, AIF-169, AIF-177]
parent_chapter: DEV-09
```

How the CNX index container is built, what it stores, how it is kept in order
while the table is edited, how it is saved, which commands reach it, and where
it stops. DEV-09 places CNX among the index families; this chapter is CNX
itself.

**This chapter was written from the source and from fresh measurements, not
from memory, and not from the outside summary that prompted it.** Every `:line`
cite was read at HEAD `2179d6054` (development, 2026-12-08). The measurements
were taken the same day on the Windows host (Windows 11, MSVC Release,
`build\src\Release\dottalkpp.exe`, banner `d998a7f0`, run through
`./datarun.ps1`). No CNX-relevant source file differs between `d998a7f07` and
`2179d6054`, and none had uncommitted edits when the runs were made, so the
binary measured is the source cited. The probe scripts and their transcripts
are in `docs/manuals/developer/evidence/dev-43/`.

## 0. Evidence key

Each claim carries one tier, in the house vocabulary:

    [P]  planned           -- intended or declared, not built or not wired
    [S]  source-evidenced  -- read in the code at the cited line, not run
    [R]  runtime-proven    -- measured on the named platform; transcript cited

A claim marked [S] is not a weaker claim about the same thing as [R]; it is a
claim nobody has yet run. Section 11 lists what the outside summary got wrong,
and section 12 lists what is broken or unproven.

## 1. What CNX is, in one paragraph

A `.cnx` file is a **container of tags, where each tag is one field of the
table and its payload is a list of record numbers in sorted order -- and
nothing else.** No key bytes are stored. The order is derived from the live
table every time it has to be computed, so the table, not the index, is the
ordering authority. That one decision is what makes CNX small, what lets it be
maintained in realtime without a key format, and what makes it portable across
the v32/v64 table generations. It is also what bounds it: 32-bit record
numbers, one field per tag, and a lookup that has no keys to search.

The tree describes CNX as the "legacy compound index" (`src/cli/cmd_rebuild.cpp:13`).
It never expands the three letters; "Compound iNdeX" is not a name the source
uses. [S]

## 2. Where CNX sits among the index families

| Family | Container | Payload | Record numbers | Maintains on edit | Backend class |
| --- | --- | --- | --- | --- | --- |
| INX | `.inx` (1INX/2INX) | single index, keyed | 32-bit | no (rebuild) | IndexManager JSON / INX path |
| **CNX** | **`.cnx`** | **RUN1: recno permutation, no keys** | **32-bit** | **yes (M1)** | **`xindex::CnxBackend`** |
| CDX over LMDB | `.cdx` + `<name>.cdx.d` env | typed keys in LMDB | 64-bit | yes | `xindex::CdxBackend` |
| Native CDX-V64 | `.cdx` under a mounted ramfs root | RUN8: 8-byte recno permutation, no keys | 64-bit | **no** (marks stale) | `xindex::CdxNativeBackend` |

Sources: `include/cnx/cnx_backend.hpp:58,72`; `include/xindex/cdx_native_backend.hpp:12-21,64`;
`src/xindex/cdx_native_backend.cpp:523-537`; `src/xindex/index_manager.cpp:112-125`. [S]

Native CDX-V64 is CNX's 64-bit twin -- its header calls it "Twin of
CnxBackend" and its blocks "the 8-byte-recno twin of CNX RUN1"
(`src/xindex/cdx_native_backend.cpp:458`) -- but it does **not** maintain on
mutation. That difference is the whole reason CNX's realtime maintenance
matters. [S]

### 2.1 How a table reaches a CNX

- **Auto-attach at USE.** `IndexManager::load_for_table`
  (`src/xindex/index_manager.cpp:1075-1131`) looks for `<stem>.cdx` in the
  table's directory and its `indexes/` subdirectory first, and only then for
  `<stem>.cnx`. A `.cdx` that exists always wins. [S]
- **Explicit attach.** `SET INDEX TO <name>.cnx`, `SET CNX [<name>]` and
  `SET ORDER` with a `.cnx` container, plus `WORKSPACE OPEN DBF CNX`. The source
  names SET INDEX, SET CNX, SET ORDER and the auto-attach above as the four
  entry points that converge on `IndexManager::openCnx`
  (`src/xindex/index_manager.cpp:282-353`, comment at `:318-322`). [S]
- **Profiles.** `SET CNX` exists in both the LEGACY and LMDB index builds;
  `SET CDX` and `SET LMDB` exist only in the LMDB build
  (`src/cli/cmd_set.cpp:2173-2214`; build switch `DOTTALK_INDEX_MODE`,
  `CMakeLists.txt:220-245`). [S]

### 2.2 Flavor policy (owner ruling 2026-08-09, AIF-099)

Verified in `docs/maintenance/TICKET_CNX_ON_X64_WARN_NOT_REFUSE_AND_WORKSPACE_OPEN_INDEX_SOURCE_V1.md`
("Decision (owner)") and `SESSION_CLOSEOUT_CNX_ON_X64_2026-08-09.md`, commit
`7011cba6a` (2026-08-09). The ruling is **warn, do not refuse**:

- On an x64 table, CDX over LMDB stays the preferred and default index.
- An explicit `.cnx` on an x64 table attaches with an advisory
  (`src/cli/cmd_setindex.cpp:278-290`, `src/cli/cmd_setorder.cpp:505-510`). [R]
- A bare `SET ORDER TO TAG` on an x64 table with no `.cdx` uses an existing
  `.cnx`, with an advisory (`src/cli/cmd_setorder.cpp:469`). [R]
- Bare `REINDEX` and `REINDEX ALL` route to the CNX engine when the active
  order is CNX (`src/cli/cmd_reindex.cpp:232-238,582-586,618-621`). [R]
- `USE` reports `Valid Index/Indices : CDX, CNX` on x64 and `CNX, INX` on
  classic tables (`src/cli/cmd_use.cpp:719-736`). [R]

[R] for the bullets marked so: regression `INDEX_X64_CNX` ran on 2026-12-08 and
printed all three advisories and the banner
(`evidence/dev-43/cnx_regressions_2026-12-08.transcript.txt`). That spec has no
grader configured, so the harness reports it "not graded"; the evidence is the
printed lines, not a PASS.

**INDEX ON is not part of this.** On a true x64 table `INDEX ON` builds a CDX
tag (owner ruling 2026-12-06, `src/cli/cmd_index.cpp:67-70`); it never creates
a CNX. [S]

### 2.3 CNX and RAM (vdisk) tables -- what is true today

The 2026-08-09 ticket records the owner's intent: CNX was "upgraded ... to x64
standards so internal x64base RAM tables could have in-RAM index support." The
pieces, as built:

- The CNX file layer serves a path under a mounted ramfs root from RAM through
  the same handle seam as disk (`src/cnx/cnx_file.cpp:15-20,215-227`). [S]
- Shadow-paged saving was chosen precisely because ramfs has no rename and no
  truncate (`src/xindex/cnx_backend.cpp:847-850`). [S]
- A RAM table must be X64: `CREATE` on the vdisk refuses a classic table with
  "in-memory (mem) tables require X64 in M1" (`src/xbase/dbf_create.cpp:827`;
  `evidence/dev-43/cnx_vdisk_classic_probe.transcript.txt`). [R]
- A `.cdx` on the vdisk routes to native CDX-V64, which does not maintain on
  edit (`src/xindex/index_manager.cpp:112-125`). There is **no automatic
  fallback from CDX to CNX**; the knowledge fact
  `FACT_CDX_FALLS_BACK_TO_CNX_MODE_IN_A_VDISK` describes the CNX-shaped native
  backend, not a switch to CNX. [S]
- **The CNX command surface builds and maintains a container on the vdisk**
  (since the F7 fix, 2026-12-08). Before it, `CNX CREATE` made the container
  in RAM and then `CNX ADDTAG`, `REBUILD` and `SET CNX` reported it missing,
  because they tested existence with a plain `fs::exists`
  (`evidence/dev-43/cnx_vdisk_probe.transcript.txt`: `CNX: created:` then
  `CNX: file not found` on the same path). Each now asks the RAM registry first
  for a virtual path, as `CDX` and `SET ORDER` already did
  (`src/cli/cmd_cnx.cpp:134-140`, `src/cli/cmd_rebuild.cpp:97-101`,
  `src/cli/cmd_setcnx.cpp:139-143`; compare `src/cli/cmd_cdx.cpp:126-136`,
  `src/cli/cmd_setorder.cpp:124-131`). [R] Graded by regression `CNX_VDISK`
  (`cnx_vdisk_regression.dts`, 6/6 true on Windows 2026-12-08): REBUILD on the
  vdisk, a REPLACE re-placed without a rebuild, a REBUILD agreeing with the
  maintained order, and an edit surviving CLOSE and a reopen in RAM
  (`evidence/dev-43/cnx_vdisk_probe.after_fix.transcript.txt` reruns the
  original probe). Finding F7, section 12.
- **Not changed by that fix:** the index manager's own attach path
  (`load_for_table`, `src/xindex/index_manager.cpp:1075-1131`) still tests a
  sidecar with plain `fs::exists`. Nothing measured here goes through it for a
  vdisk `.cnx`, so it is recorded, not fixed. [S]

So realtime CNX maintenance is runtime-proven on **disk** containers and, since
2026-12-08, on **vdisk** containers, which is the RAM case the lane was opened
for.

## 3. The container format

All integers are little-endian. Sizes are those the MSVC and GCC builds
produce for the structs in `include/cnx/cnx.hpp`; the 56-byte header size is
measured (`VDISK STATUS` reported `RAM bytes = 56` for a freshly created empty
container, `evidence/dev-43/cnx_vdisk_classic_probe.transcript.txt`). [R]

### 3.1 Header -- offset 0, 56 bytes (`include/cnx/cnx.hpp:28-41`)

    0   u32  magic          0x31584E43, "CNX1"
    4   u32  version        1
    8   u32  page_size      4096
    12  u32  flags          bit 0x0001 = CNX_HDRF_DIRTY
    16  u64  tagdir_offset  align_up(56, page_size) = 4096 for a new file
    24  u32  tag_count
    28  u32  reserved0
    32  u64  reserved1..3

`load_header` refuses a file whose magic or version differs or whose page size
is zero (`src/cnx/cnx_file.cpp:95`). [S]

### 3.2 Tag directory -- at tagdir_offset, 96 bytes per tag (`include/cnx/cnx.hpp:43-55`)

    0   char[32] name          upper-cased; 31 usable characters
    32  u32      tag_id        1-based; renumbered on DROPTAG
    36  u32      flags         bit 0x0001 read as UNIQUE by order_hooks.cpp:29
    40  u32      collation_id  written 0, read by nothing
    (4 bytes padding)
    48  u64      expr_hash64   written 0, read by nothing
    56  u64      for_hash64    written 0, read by nothing
    64  u64      root_page_off offset of this tag's RUN1 block; 0 = never built
    72  u32      key_type      written 0
    76  u32      key_len       written 0
    80  u64      stats_rec     record count at the last build or save
    88  u64      updated_ts    unix seconds

The 96-byte stride is measured: with one tag, the first RUN1 block lands at
4192 = 4096 + 96 (`[VERIFY WRITE] tag=LNAME root=4192`); with two tags declared
before the first build it lands at 4288 (regression `INDEX_X64_CNX`). [R]

The directory is written at `tagdir_offset`, one entry after the other, and
has no reserved room; data blocks are appended at end of file. When the
directory **grows** and its new end would run into bytes already in the file,
it is first **moved to end of file** (`tagdir_offset` repointed), then written
there, and the header -- still written last -- is the commit point, so a
failure before the header write leaves the old directory in force
(`src/cnx/cnx_file.cpp:167-225`). A directory that does not grow, or sits at
end of file already, is rewritten in place as before. The old copy is left
behind as dead space, like any superseded RUN1 block. Before 2026-12-08 the
directory always grew in place and overwrote the first data block: finding F8,
section 12. [R]

### 3.3 RUN1 block -- at a tag's root_page_off (`src/xindex/cnx_backend.cpp:548-572`, `src/cnx/cnx_document.cpp:34-88`)

    0   char[4] "RUN1"
    4   u32     version     1
    8   u32     tag_id
    12  u32     flags       0
    16  u32     reserved0
    20  u32     rec_count   n
    24  u32     reserved1
    28  u32     run_bytes   32 + 4n
    32  u32[n]  record numbers, in tag order

That is the whole payload: **4 bytes per record, no keys**
(`cnx_document.cpp:81` builds every entry as `InxEntry{"", rn}`). The reader
refuses a block whose magic is not `RUN1` or whose `run_bytes` cannot hold
`rec_count` entries. [S]

One serializer, `build_run1_block_`, is shared by REBUILD and by save, so a
rebuilt block and a maintained-then-saved block for the same order are the same
bytes. [S]

### 3.4 Declared but not built

- **TableBind** (`include/cnx/cnx.hpp:71-96`): a binding of the container to
  its table's identity, schema hash and record length, with STRICT/WARN/LOOSE
  policies. `read_table_bind` returns zeros, `write_table_bind` does nothing,
  and `validate_table_bind` always answers ok (`src/cnx/cnx_file.cpp:295-308,362-373`).
  Nothing ties a `.cnx` to the table it was built from. [P]
- `CnxDocument::save` is a stub that returns "not implemented"
  (`src/cnx/cnx_document.cpp:239-244`); persistence goes through
  `CnxBackend::save` instead, deliberately (`cnx_backend.cpp:859-863`). [S]
- `write_at` exists for "future B-tree pages" (`include/cnx/cnx.hpp:124-127`).
  No page structure uses it. [P]

The missing TableBind is why a CNX built for one table orders another table of
the same shape: the "orthogonality discovery" of 2026-08-09
(`labtalk/registries/proofs.d/proof.cnx_orthogonality_recno_permutation.yaml`).
It works by construction when the rows match and orders silently wrong when
they do not. [S]

## 4. A tag is a field, and how the order is derived

A tag name is resolved to a field through the one standard resolver,
`xfg::resolve_field_index_std` (`src/xindex/cnx_backend.cpp:68-89`, AIF-157).
`CNX ADDTAG` refuses a name that is not a field of the open table
(`src/cli/cmd_cnx.cpp:57-63`). There are no expressions, no FOR clauses and no
composite keys: the "compound" in the old name means **several single-field
tags in one container**, not compound keys. [S]

Both REBUILD and realtime maintenance turn a field value into a sort entry
through the same two functions, `derive_sort_entry_` and `sort_entry_less_`
(`src/xindex/cnx_backend.cpp:149-242`). Neither path has its own copy of the
rules, so they cannot drift. [S] The rules:

| Field type | Kind | Valid key | Compared as |
| --- | --- | --- | --- |
| C | Character | trimmed value not empty | upper-cased ASCII string |
| N, F, B, I, Y | Numeric | trimmed value parses fully as a number | `long double` |
| D | Date | exactly 8 digits, YYYYMMDD | string (lexical = chronological) |
| anything else (L, T, M, ...) | Other | trimmed value not empty | upper-cased ASCII string |

`src/xindex/cnx_backend.cpp:98-110,120-147,160-208`. [S]

The ordering between classes (`sort_entry_less_`, `:210-242`):

1. **NULL first.** A NULL cell sorts below everything, NULLs tie by record
   number (AIF-169 P4, owner card 2026-11-29). [R]
2. **Then blank or unparseable** keys, tied by record number. A numeric field
   whose text will not parse sorts here, not as zero (owner card 2026-11-30,
   option A: every backend agrees on NULL, then blank, then values). [R]
3. **Then valid values**, ties broken by record number. [R]

Descending order walks the same permutation from the other end, so NULLs come
last. [R]

[R]: regression `NULL_INDEX`, 31/31 on 2026-12-08, of which 12 markers are CNX
(NX_C1..NX_C12): NULL first, the second NULL next, blank after the NULLs,
descending puts a NULL last, edits move rows across the classes, and a REBUILD
agrees. The disk probe adds case-insensitivity and blank-first for a Character
tag and numeric order for an N tag: `blank, anderson, MILLER, young, Zebra` and
`5, 10, 20, 30, 40, 50` (`evidence/dev-43/cnx_disk_probe.transcript.txt`, A1
and B4).

Deleted records: REBUILD walks the table with `top()`/`skip()`
(`cnx_backend.cpp:291-336`), which honors the deleted-visibility setting;
realtime maintenance does not consult the deleted flag. Parity is open item #32
in the lane. [S]

## 5. Realtime maintenance (XIDX-TXN-02 M1, 2026-07-31)

`CnxBackend::maintainsIncrementally()` returns true
(`include/cnx/cnx_backend.hpp:45-58`).

**`upsert(key, rec)`** (`src/xindex/cnx_backend.cpp:741-805`): reads the edited
record's live field value, then binary-searches the permutation for the first
position whose record does **not** sort before it, reading the live value of
the record at each probe position. That is about log2(n) record reads. It then
inserts the record number there. The key the seam passes in is ignored on
purpose: it is normalized by the capture path, not by `derive_sort_entry_`, and
ordering by one rule while rebuilding by another would let them disagree. [S]

**`erase(key, rec)`** (`:807-833`): finds the record number and removes it. A
record that is not present is not an error. [S]

The seam emits deletes before inserts, so the edited record is already out of
the permutation when the probe runs and is never its own comparand. [S]

**Cost.** Each edit copies the whole entry vector (`tag->payload().entries()`)
and rebuilds the payload from it, because CNX reaches `InxPayload` only through
its existing public surface and the INX side was not this lane's to change.
O(log n) reads plus O(n) copying per edit; fine at RAM/vdisk scale, not at a
million rows. [S]

**Staleness.** On success `stale_` stays false, so no "index update failed"
warning fires. It is set, and the warning fires, when maintenance is genuinely
impossible: no active tag, a tag that names no field, or a probe record that
cannot be read (`:745-758,804`). [S]

**Every tag, not only the active one.** `upsert`/`erase` work on whichever tag
is selected. Since WM-8a (AIF-177, owner ruling OW7 2026-12-04) the replace
snapshot switches to each tag in the container in turn, so a direct REPLACE and
a buffered COMMIT under `SET INDEXTXN ON` maintain all of them
(`src/xindex/index_manager.cpp:660-682`). Evidence:
`labtalk/proofs/runs/20261205_aif177_wm8a/`. [R]

[R] on 2026-12-08: regression `CNXLIVE` printed all eight markers true (the
moved record is first with no REBUILD, the second row is placed and not
appended, the bottom is intact, SEEK reaches the moved record, and a REBUILD
afterwards is a no-op). The harness has no grader for that spec and labels it
"not graded"; the markers are the evidence. The disk probe adds an APPEND with
the order attached: the new record `Mmm` was placed between `anderson` and
`young` and survived a close (`cnx_disk_probe.transcript.txt`, B2).

## 6. Persistence (XIDX-TXN-02 M2, 2026-08-01)

Maintenance changes the permutation in memory. `CnxBackend::save`
(`src/xindex/cnx_backend.cpp:835-960`) writes it out; it is called on close and
by COMMIT (`src/cli/table_commit_core.cpp:930-942`). Only tags edited since the
last load or save are written (`dirty_tags_`, `include/cnx/cnx_backend.hpp:103-108`);
an untouched tag keeps its block. With nothing owed, save returns success
without opening the file. [S]

The sequence, which is the design:

    1. set CNX_HDRF_DIRTY in the header and flush it   -- container is suspect
    2. append a fresh RUN1 block for each edited tag   -- old blocks untouched
    3. write the tag directory                         -- the single commit point:
                                                          repoints every changed
                                                          tag and clears the flag

Interrupted before step 3, the directory still points at the previous blocks,
which were never touched. That is shadow paging. It needs no temporary file
and no rename, which matters because ramfs has neither and does not truncate.
REBUILD uses the same append-then-directory sequence. [S]

**Recovery at open** (`:444-509`): if the header's dirty flag is set,
`CnxBackend::open` prints `[CNX DIRTY]` and rebuilds from the table rather than
trust the directory. PACK, ZAP and USE's journal recovery set the same flag on
purpose to say "a rebuild is owed" (`src/cli/cmd_pack.cpp:265-285`,
`src/cli/cmd_zap.cpp:222`, `src/cli/cmd_use.cpp:1155-1168`). [S] The
interrupted-save path itself has never been run (lane open item #44).

**Durability boundary, as the source states it** (`:852-857`): this protects
against process death, not power loss. `cnxfile` has no fsync. Power-loss
safety is lane milestone M3, not started. [S]

**Growth.** Every save and every rebuild appends; nothing is reclaimed. Free
space reclamation is M3 item 3. [S] Measured: four builds of a three-row
container moved the LNAME root from 4192 to 4288 to 4344
(`cnx_disk_probe.transcript.txt`). [R]

[R] for persistence: `DO cnx_persist_proof` (CNXPERSIST, not registered) on
2026-12-08 printed P1..P9 true: the maintained order survives a close with no
rebuild, a rebuild agrees with the persisted permutation, and a second close
writes nothing (`cnx_regressions_2026-12-08.transcript.txt`).

## 7. The commands

| Command | What it does to CNX | Source |
| --- | --- | --- |
| `CNX CREATE [<path>]` | new empty container; refuses an existing file | `src/cli/cmd_cnx.cpp:439-468` |
| `CNX INFO`, `CNX TAGS` | read header / tag directory | `cmd_cnx.cpp:469-539` |
| `CNX ADDTAG <field>` | append a directory entry; table must be open and `<field>` must be a field | `cmd_cnx.cpp:57-63,566-650` |
| `CNX DROPTAG <name>` | remove an entry, renumber tag ids; deliberately NOT field-checked | `cmd_cnx.cpp:64-65,651-698` |
| `CNX WALK <tag>`, `CNX TRACE <tag>` | read-only diagnostic of a tag's RUN1 block | `cmd_cnx.cpp:21-26,540-565` |
| `REBUILD [<path>]` | rebuild every tag from the table, through the attached backend | `src/cli/cmd_rebuild.cpp:11-66` |
| `REINDEX CNX` | delegates to REBUILD | `src/cli/cmd_reindex.cpp:17,78,494` |
| `SET CNX [<name>]` | attach; default `<table>.cnx` via the INDEXES slot | `src/cli/cmd_setcnx.cpp` |
| `SET INDEX TO <x>.cnx`, `SET ORDER TO TAG <t>` | attach / select a tag | `cmd_setindex.cpp`, `cmd_setorder.cpp` |

`CNX` with no path uses the active CNX from order state, else
`<current table>.cnx` through the INDEXES slot. With no table open it falls
back to the stem `table`: measured, `CNX CREATE` with no table created
`...\ram\indexes\table.cnx` (`cnx_vdisk_classic_probe.transcript.txt`). [R]

REBUILD prints OK for every tag in the directory and counts them, so a tag
whose field has gone is reported OK. That is why ADDTAG checks the field
(`cmd_cnx.cpp:57-63`). [S]

## 8. The 32-bit ceiling

RUN1 stores record numbers in four bytes. `CnxBackend::maxRecordNumber()`
returns `UINT32_MAX` (`include/cnx/cnx_backend.hpp:71-72`; the interface default
is `UINT64_MAX`, `include/xindex/index_backend.hpp:61`). `IndexManager::openCnx`
**refuses** to attach a CNX to a table whose `recCount64()` exceeds that,
naming CDX as the alternative, rather than truncating (AIF-080 M1,
`src/xindex/index_manager.cpp:306-347`). Every attach path goes through that
one check. [S] No fixture is near 2^32 rows, so the refusal has not been run.

## 9. SEEK under a CNX order

**Keyed since 2026-12-08** (owner go-ahead the same day; commit 5100e5477).

CNX stores no keys, so there is nothing stored to binary-search. Until this
change `CnxBackend::seek` handed the value to `InxPayload::seekFirstGe`, which
compares against the stored keys -- all empty -- and so located nothing. The
SEEK command never called it: its keyed path was for `CdxBackend` only, and a
CNX order fell back to `seek_via_sequential_scan`, which walks records 1..n in
**physical** order (`src/cli/cmd_seek.cpp:466`). That was O(n), it never
produced a SET NEAR candidate, and `INDEXSEEK` fell through to a legacy `.inx`
lookup and printed 0. No lane record or ticket ruled that SEEK should scan;
it was a gap. [R]

The fix is the move `upsert` already makes (section 5):

- `CnxBackend::lowerBoundLive` (`src/xindex/cnx_backend.cpp:971`) runs a
  lower-bound binary search over the active tag's permutation. At each probe
  it reads the LIVE field value of that record and compares it with the needle
  through `derive_sort_entry_` / `sort_entry_less_`, the rules the order itself
  was built by, so a lookup cannot disagree with the order. The needle carries
  recno 0, so among equal values the bound is the lowest record number -- the
  record the scan used to find. About log2(n) record reads; the record pointer
  is put back. It refuses (the caller scans) when there is no active tag, the
  tag names no field, the index is stale, the needle does not derive under the
  field's type (blank, text for a numeric field, a date that is not YYYYMMDD),
  or a probe cannot be read. [S]
- `CnxBackend::seek` (`:1032`) now returns a cursor from that bound to the
  bottom, so the Open Index API gets the same answer. [S]
- `SEEK` (`seek_via_cnx_active_order`, `src/cli/cmd_seek.cpp:400`) uses it when
  SEEK names the active tag's field; it confirms every landing with
  `compare_field_value`, skips a deleted record, takes the first greater value
  for SET NEAR ascending and the last smaller value for SET NEAR descending, and
  hands back to the scan if a candidate ever sorts below the needle. SEEK on a
  field that is not the tag still scans. [S]
- `INDEXSEEK` (`indexseek_via_cnx`, `src/cli/cmd_indexseek.cpp:597`) does the
  same for the active tag, with SOFT returning the first record at or after the
  value. [S]

A realtime DELETE takes the record out of the permutation (measured: 6 entries
to 5 after `DELETE`), so the deleted-record skip is a guard for a record
deleted before the last build. [R]

Graded by regression `CNX_SEEK` (`cnx_seek_regression.dts`,
RegressionValidator::CnxSeekV1, Windows 2026-12-08): 12 exact markers on a
table whose physical and LNAME orders differ -- duplicate lands on the lowest
recno, case-blind, first in order, a miss parks at EOF (until 2026-12-09 it
left the cursor; see EOF_SEMANTICS), SET NEAR both
directions, a deleted duplicate skipped, a realtime edit found with no
rebuild, a numeric tag by number and by value `40.00`, and a non-tag field
still answering -- plus three exact INDEXSEEK lines (`ZEBRA` 4, `NOBODY` 0,
`MZZ SOFT` 2), and by CTest `dottalkpp_cnx_dev43_test`. Before the change the
two SET NEAR markers read `.F.` and INDEXSEEK printed 0 for all three
lookups (negative control, same day); the rest held
through the scan, which is the point: the keyed route gives the same answers.
The older landing markers L_T5 (CNXLIVE), P5 (CNXPERSIST) and C3 (probe) stay
true. [R]

## 10. Why the design holds up

- **No key format to get wrong.** The payload is a permutation; the rules live
  in one pair of functions that both writers share.
- **Realtime without a key store.** Comparing live field values at probe
  positions maintains an index that holds no keys.
- **One serializer, one commit point.** REBUILD and save write the same bytes
  and commit through the same directory write.
- **Explicit limits.** The 32-bit ceiling is a refusal, not a truncation.
- **Teachable.** Container, backend, ordering authority and persistence are
  separate pieces with separate proofs, which is the point of the open index
  API (`include/xindex/index_backend.hpp`, three capability axes:
  maxRecordNumber, maintainsIncrementally, save).

The same choices are its limits: every comparison reads the table, so a lookup
by value scans; a container is not bound to its table; and each edit copies
the permutation.

## 11. Corrections to the outside summary of 2026-12-08

An outside write-up, built from the public main branch and x64base.com, was the
prompt for this chapter. What it got right is folded into the sections above.
What it got wrong or overstated:

| # | The summary said | What is true | Tier |
| --- | --- | --- | --- |
| 1 | "Compound iNdeX" is the name | The tree never expands CNX; it calls it the "legacy compound index" (`cmd_rebuild.cpp:13`). "Compound" means several single-field tags, not compound keys. | S |
| 2 | CNX is the default for V32 areas | Auto-attach prefers an existing `.cdx` on every table, then `.cnx` (`index_manager.cpp:1099-1126`). Classic tables accept CNX and INX; on them CNX is the multi-tag choice, not an automatic default. | S |
| 3 | "When LMDB is unavailable, the system can fall back to CNX behavior" for in-RAM databases | There is no automatic switch. A vdisk `.cdx` goes to native CDX-V64, which does not maintain on edit. CNX must be asked for explicitly; the CNX commands could not build a container on the vdisk until F7 was fixed on 2026-12-08. | R |
| 4 | Each tag is "typically" one field | Always exactly one field; the tag name IS the field name, checked at ADDTAG. No expressions, no FOR. | S |
| 5 | Layout includes "optional table-bind metadata" | Declared only: read returns zeros, write is a no-op, validate always passes. Nothing binds a `.cnx` to its table. | S |
| 6 | Persistence is for "pure RAM sessions where durability is not required" | Disk persistence landed in M2 (2026-08-01): save on close and COMMIT, shadow-paged, measured to survive a close. | R |
| 7 | Upsert/erase maintain "the tag" | They maintain the selected tag; since 2026-12-04 the seam switches through every tag, so all tags are maintained. | R |
| 8 | Header has a "tag count, dirty flags, etc." and a "page-aligned tag directory" | Correct for a new file, but the directory has no reserved room. Until F8 was fixed on 2026-12-08, ADDTAG on a built container overwrote the first data block; it now moves the directory to end of file, so `tagdir_offset` is page-aligned only until the first such move. | R |
| 9 | Interrupted writes trigger a rebuild on the next open | True in source; the interrupted-save path has never been run (lane #44). PACK/ZAP/USE also raise the flag on purpose. | S |
| 10 | Open Index API surfaces "seek" for CNX | It did not work until 2026-12-08: `CnxBackend::seek` could not locate a value and SEEK on a CNX order was a physical-order scan. Since that day it is a binary search over the permutation on live values, used by SEEK, INDEXSEEK and the Open Index API (section 9). | R |
| 11 | CDX "primarily fronts LMDB for disk-resident V64 tables" and native CDX-V64 "does not incrementally maintain" | Correct. Added: native CDX-V64 is the RUN8 twin of CNX, and it is what a vdisk `.cdx` uses. | S |
| 12 | Explicit `.cnx` on V64 is allowed "(owner ruling ~2026-08-09)" | Exact date confirmed: owner decision in the AIF-099 ticket, commit `7011cba6a`, 2026-08-09. Warn, do not refuse; CDX/LMDB stays default. | R |
| 13 | CNX "sits alongside" a 64-bit path and reports its ceiling via `maxRecordNumber()` | Correct, and stronger: the ceiling is enforced by a refusal at the single attach seam (`index_manager.cpp:306-347`). | S |

## 12. Known gaps and defects

New on 2026-12-08, recorded in the lane's findings register
(`docs/maintenance/XIDX_TXN_02_PDLC_LANE_V1.md`, section 4):

- **F7 -- the CNX command surface was not ramfs-aware. FIXED 2026-12-08 in 5100e5477.**
  `CNX` (all subcommands that need an existing file), `REBUILD` and `SET CNX`
  tested existence with `fs::exists`, so a container on the vdisk was "not
  found" immediately after `CNX CREATE` made it
  (`cnx_vdisk_probe.transcript.txt`). Fix: the `container_exists` pattern of
  `cmd_setorder.cpp:124-131` in all three (section 2.3 has the cites). Graded
  by regression `CNX_VDISK` (RegressionValidator::CnxVdiskV1, 6 exact markers)
  and CTest `dottalkpp_cnx_dev43_test`. Negative control, same day: the
  tree built with the fix files at HEAD reads CV_T1/T3/T4/T6 `.F.` (T2 and T5
  hold by coincidence of physical order). [R]
- **F8 -- ADDTAG after a build corrupted the first tag. FIXED 2026-12-08 in 5100e5477.**
  The tag directory was rewritten in place at offset 4096 and the first RUN1
  block was appended directly after it, so adding a second tag wrote its
  96-byte entry over that block: `[CNX READ FAILED] tag=LNAME root=4192`, LIST
  fell back to physical order, and a REBUILD healed it
  (`cnx_addtag_after_rebuild_probe.transcript.txt`). It stayed hidden when the
  first tag was edited since its build, because the save on the next close
  appended a fresh block and repointed the tag (`cnx_disk_probe.transcript.txt`,
  B1-B2). Fix: the directory moves to end of file when growth would overwrite
  data (section 3.2). The rerun of the same probe now reads
  `[CNX READ RUN1] tag=LNAME entries=3` and lists in order
  (`cnx_addtag_after_rebuild_probe.after_fix.transcript.txt`). Graded by
  regression `CNX_ADDTAG` (RegressionValidator::CnxAddtagV1, 7 exact markers,
  including a second growth after the directory has already moved) and the
  same CTest (`dottalkpp_cnx_dev43_test`), which also fails on any `CNX READ FAILED` line. Negative control:
  CA_T1 `.F.` and five `[CNX READ FAILED]` lines; the later markers hold only
  because the order falls back, so CA_T1 is the arm that grades F8. [R]
- **F6 is NOT F8 (corrected 2026-12-08).** This chapter first said F6 ("CNX
  WALK cannot read a RUN1 block it just wrote", `off=4192`) was probably F8.
  It is not: after the F8 fix the backend reads the block at 4192 and the order
  is right, but `CNX WALK LNAME` still prints `READ FAILED off=4192`
  (`cnx_addtag_after_rebuild_probe.after_fix.transcript.txt`). `walk_run1_node`
  reads a fixed 256 bytes (`src/cli/cmd_cnx.cpp`, `READ FAILED off=`), and a
  RUN1 block for a small table is far shorter, so the read runs past end of
  file. A diagnostic-only defect; the data is sound. Not fixed. [R]
- **Contradictory SET ORDER output.** When the attach fails, SET ORDER prints
  `SET ORDER: failed.` and then `SET ORDER: CNX TAG 'LNAME' (ASC)` (both
  probes). The order is not active; LIST says so. Cosmetic, misleading. [R]

Carried from the lane (`XIDX_TXN_02_PDLC_LANE_V1.md`, section 5), unchanged:
deleted-record parity (#32), COMMIT rebinds instead of rebuilding (#38, F1),
SET ORDER reloads the container (#39, F3), crash-recovery proof (#44), BOTTOM
against a numeric CNX order (#45, F5), and registering CNXPERSIST, CNXBUF and
VUREPCNX (#43). Milestone M3 (fsync, recovery proof, space reclamation, meta
pages with a checksum) is not started.

## 13. Evidence index

    regressions   CNXLIVE        cnx_realtime_index_proof.dts       8/8 markers true, 2026-12-08 (ungraded spec)
                  NULL_INDEX     null_index_regression.dts          PASS 31/31 (CNX 12), 2026-12-08
                  INDEX_X64_CNX  index_x64_cnx_smoke.dts            ran, advisories printed (ungraded spec)
                  CNXPERSIST     cnx_persist_proof.dts              P1..P9 true, unregistered (11/11 true after the F7/F8 fixes)
                  CNXBUF         cnx_realtime_buffer_proof.dts      10 true + B1 .F. (B1 is OBSERVATIONAL by its own header), after the fixes, unregistered
                  CNX_VDISK      cnx_vdisk_regression.dts           PASS 6/6, graded (CnxVdiskV1), explicit-run, F7
                  CNX_ADDTAG     cnx_addtag_regression.dts          PASS 7/7, graded (CnxAddtagV1), explicit-run, F8
                  CNX_SEEK       cnx_seek_regression.dts            PASS 12/12 + 3 INDEXSEEK lines, graded (CnxSeekV1), explicit-run, section 9

    ctest         dottalkpp_cnx_dev43_test         src/tests/cnx_dev43_regressions_test.cmake  PASS 28/28 checks; fails on the pre-fix build
                  dottalkpp_cnx_every_tag_test     src/tests/cnx_every_tag_test.cmake     PASS after the fixes

    probes        evidence/dev-43/cnx_disk_probe.dts                + .transcript.txt
                  evidence/dev-43/cnx_vdisk_probe.dts               + .transcript.txt
                  evidence/dev-43/cnx_vdisk_classic_probe.dts       + .transcript.txt
                  evidence/dev-43/cnx_addtag_after_rebuild_probe.dts + .transcript.txt
                  evidence/dev-43/*.after_fix.transcript.txt        the vdisk and addtag probes rerun after F7/F8
                  evidence/dev-43/cnx_fixes_f7_f8_2026-12-08.transcript.txt  the graded runs and the negative control
                  evidence/dev-43/cnx_regressions_2026-12-08.transcript.txt

    source        include/cnx/cnx.hpp, include/cnx/cnx_backend.hpp, include/cnx/cnx_document.hpp
                  src/cnx/cnx_file.cpp, src/cnx/cnx_document.cpp
                  src/xindex/cnx_backend.cpp, src/xindex/index_manager.cpp
                  src/cli/cmd_cnx.cpp, cmd_setcnx.cpp, cmd_rebuild.cpp, cmd_reindex.cpp, cmd_regression.cpp, cmd_indexseek.cpp,
                  cmd_setindex.cpp, cmd_setorder.cpp, cmd_seek.cpp, cmd_use.cpp

    lane records  docs/maintenance/XIDX_TXN_02_PDLC_LANE_V1.md   (the lane's authority)
                  docs/maintenance/SESSION_CLOSEOUT_CNX_REALTIME_INDEX_MAINTENANCE_2026-07-31.md
                  docs/maintenance/OPEN_INDEX_API_XIDX_TXN_02_CAPABILITY_FINDINGS_V1_20260801.md
                  docs/maintenance/TICKET_CNX_ON_X64_WARN_NOT_REFUSE_AND_WORKSPACE_OPEN_INDEX_SOURCE_V1.md
                  docs/maintenance/SESSION_CLOSEOUT_CNX_ON_X64_2026-08-09.md
                  labtalk/registries/proofs.d/proof.cnx_orthogonality_recno_permutation.yaml

## 14. Maintenance rule for this chapter

This chapter describes the design and cites the evidence; the lane record
owns milestone state and open items. When a finding here is fixed, change its
tier and its line here, and close it in the lane record -- do not restate the
lane's status. Re-read every `:line` cite against HEAD before raising
`last_verified`.
