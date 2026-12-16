---
title: The index object -- container types and engine types
status: rulings decided 2026-12-14 PT (owner: "Agree with all rulings", I-b "I STRONGLY AGREE - Orthogonal"); outcome in section 8
owner: member.derald
author: member.ai.claude (thread "Scope reusing the B+tree for IDX and minidb")
date: 2026-12-14 PT
measured_on: development 07b15809 plus PR 181 (claude/cnx-tree-walk), Linux cloud clone
---

# The index object: container types and engine types

Derald asked: "dbarea is an object, memo is an object, are we developing an
index object with index types?" Yes. It already exists in the code, but no
document names it. This note names it, states its contract, lists which
container and engine pairs are allowed, and compares it with DbArea and the
memo object. AUTO (section 7) builds on it, so it should be made official
first.

Every claim below was checked against the code on the date above. File
references are given so a reader can check them again.

## 1. What the object is

**The index object** is one per work area. It has three parts:

| Part | Where | Role |
|---|---|---|
| `xindex::IndexManager` | include/xindex/index_manager.hpp | The object a work area holds. It opens one container, selects a tag, and answers for the area (`backend()`, `activeTag()`, `containerPath()`, `orderGeneration()`, `pinCnxEngine()`). |
| `xindex::IIndexBackend` | include/xindex/index_backend.hpp | The contract that every index type answers (section 3). |
| A concrete backend | `CdxBackend`, `CdxNativeBackend`, `CnxBackend` | One container type. A backend may hold more than one engine. |

An area gets its manager from `xindex::ensure_manager(area)` and
`manager_if_attached(area)` (include/xindex/attach.hpp).

## 2. Two axes: container type and engine type

The coordinator's answer named two axes: container type and engine type.
The code agrees, with three corrections, marked **[corr]**.

**Container type** is the file format and where the index lives. It is
detected from the file extension by `xindex::fmt::IndexFormat`
(include/xindex/index_format_detect.hpp), which has the values INX, CNX,
CDX, SIX, SCX and Unknown.

**Engine type** is the in-memory structure that keeps the order during a
session. It is set by `xindex::engine::IndexEngine { Sorted, Bptree }`
(include/xindex/index_engine.hpp) and changed with SET INDEXENGINE. It is
read when an order is attached, not on every call. A WORKSPACE LOAD can pin
an area to one engine (`engine=` on the CNX AREA line, ruling B-j).

### Corrections

- **[corr] LMDB is not a separate container type.** On disk, a `.cdx` is an
  LMDB environment (`<container>.cdx.d`, one named DB per tag), served by
  `CdxBackend`. In RAM (ramfs), the same `.cdx` is served by
  `CdxNativeBackend`, the native CDX-V64 format with no LMDB
  (index_manager.cpp `openCdx`). So "CDX" is one container type with two
  storage forms. LIST LMDB, BUILDLMDB and SET PATH LMDB are tools over CDX's
  disk form.
- **[corr] INX is not behind the object.** `IndexManager` opens only CDX and
  CNX (`openCdx`, `openCnx`). INX orders are read directly by
  include/cli/order_nav.hpp (`InxMeta`, `read_first_last`) and never reach
  `IIndexBackend`.
- **[corr] SIX and SCX are recognized, not served.** order_nav returns
  "not implemented" for SIX, and SCX is a placeholder. `SnxBackend` exists as
  a header only, with no .cpp.

### Backend classes that exist but are not attached

These compile, or exist in tests, but `IndexManager` never creates them:

- `BptMemBackend` (bpt_backend.cpp)
- `BPlusTreeBackend` (bptree_backend.cpp, used by the xidx bytes test)
- `LmdbBackend` (excluded from libxindex, test only)

## 3. The contract (IIndexBackend)

Some calls every backend must answer. The rest are optional, and each
optional call has a safe default, so a backend that does not override it
changes nothing.

### Required calls

Every backend answers these:
- `open`, `close`
- `setFingerprint`, `wasStale`
- `rebuild`
- `upsert`, `erase`
- `seek(key)`, `scan(low, high)` (both return a `Cursor` with
  first / next / last / prev)

Tag selection (`setTag`, `activeTag`) comes from `ITagBackend`
(cdx_backend.hpp), which both CDX backends and `CnxBackend` derive from.

### Optional calls and their safe defaults

The walk calls answer `Walked`, `Absent` or `Unsupported`. When a backend
answers `Unsupported`, the caller discards anything it saw and uses its own
fallback.

| Call | Meaning | Default | Caller's fallback |
|---|---|---|---|
| `walkValue(value, backward, visit)` | SEEK / INDEXSEEK from where a typed value would sit | Unsupported | linear walk of `scan()` (cmd_seek `seek_via_active_order`) |
| `walkAll(backward, visit)` | the whole order | Unsupported | its own walk (order_iterator CDX cursor arm) |
| `walkAfter(from, backward, visit)` | the records after `from` in order | Unsupported | stream from the top and skip until `from` (`order_stream_after`) |
| `engineName()`, `enginePinned()` | which engine serves the index, and whether it was pinned | "" / false | shown only where more than one engine exists (B-j) |
| `maxRecordNumber()` | widest record number the index can hold | UINT64_MAX | an x64 table bound to a narrower index is refused |
| `maintainsIncrementally()` | stays correct across one edit without a rebuild | false | full rebuild (slow but correct) |
| `save(err)` | persist maintained state | no-op success | treat as needing a rebuild on false |

### Which backend answers what (measured)

| Backend | walkValue | walkAll | walkAfter | engines | maintains | maxRec | save |
|---|---|---|---|---|---|---|---|
| `CdxBackend` (disk, LMDB) | yes (exact lookup, can say Absent) | default | default | 1 | true | 64-bit | default |
| `CdxNativeBackend` (RAM, CDX-V64) | default | default | default | 1 | false | 64-bit | default |
| `CnxBackend` | yes (`walkFrom`) | yes | BPTREE only | SORTED, BPTREE | true | 32-bit | yes |

### The rule for callers

Ask the object what it can do. Do not ask which concrete backend it is.
The interface header already says this in its comment on
`maintainsIncrementally()`.

Where this rule is not yet met today:
- One cast remains in the order pipeline. order_iterator.cpp line ~472
  casts to `CdxBackend` for `stepOrdered`, the CDX O(log n) SKIP.
- `isCdx()` / `isCnx()` appear in about 18 files. Most are open-or-reopen
  checks, but sqlsel_statement, cmd_find and table_commit_core branch on
  them.
- These CNX-specific spots are declared exceptions:
  - `pinCnxEngine` (B-j)
  - cmd_indexbench (a CNX engine benchmark)
  - IndexManager's own internal casts (13 in index_manager.cpp)

## 4. Allowed container and engine pairs

| Container | Storage | Backend | Engines allowed | Selected by |
|---|---|---|---|---|
| CDX | disk (LMDB env) | CdxBackend | one (LMDB's own B+tree) | -- |
| CDX | RAM (CDX-V64) | CdxNativeBackend | one (CdxDocument) | -- |
| CNX | disk or RAM | CnxBackend | SORTED (default), BPTREE; AUTO planned | SET INDEXENGINE, or the `engine=` pin |
| INX | disk | none (order_nav reads it) | one | -- |
| SIX, SCX | -- | none | not implemented | -- |

An engine never changes the file. A CNX file is the same RUN1 permutation
whichever engine maintained it, because the tree writes its leaves back as
that permutation. So engine is a session choice, and container is a storage
choice. AUTO (design doc A-a..A-k) is a third value on the engine axis, for
CNX only.

## 5. How it parallels DbArea and the memo object

| | Table | Memo | Index |
|---|---|---|---|
| Object | `xbase::DbArea` | `dottalk::memo::MemoManager` | `xindex::IndexManager` |
| Contract | (DbArea itself) | `IMemoBackend` | `IIndexBackend` |
| Implementations | DBF flavors (dBASE, VFP, x64) | `MemoStore` (x64 DTX); FPT/DBT read by `fpt_reader` | CdxBackend, CdxNativeBackend, CnxBackend |
| Engine axis | none | none | CNX: SORTED / BPTREE (/ AUTO) |
| Who owns it | the work area | **DbArea owns it** (`std::unique_ptr<MemoManager> _memo_mgr`, xbase.hpp) | **attached beside DbArea** (xindex side table, `ensure_manager`) |
| How the core reaches it | -- | direct member | `xbase::index_hooks` (capture / apply_replace / detach) |

The difference in ownership is deliberate. src/xbase, the protected core,
does not depend on xindex. It calls through `index_hooks`, which xindex
installs (`install_xbase_index_hooks`). The memo object sits inside DbArea;
the index object sits beside it.

The two managers are built the same way. A manager is a service object over
a backend contract (MemoManager's own comment: "similar to how CDX
abstracts LMDB"). The index object adds one thing the memo object has no
need for: an engine axis inside a container.

## 6. Rulings (decided 2026-12-14 PT: all as recommended; I-b strongly agreed, "Orthogonal")

- **I-a. Name and definition.** "The index object" means `IndexManager`
  plus the `IIndexBackend` contract. Container type and engine type are its
  two axes, as in section 2. *Recommend: yes.*
- **I-b. Ownership.** Keep the index object attached beside DbArea through
  `index_hooks`. The alternative, DbArea owning it the way it owns the memo
  object, would make src/xbase depend on xindex. *Recommend: keep beside.*
  This is a core-protection call, so it is the owner's to make.
- **I-c. Remove the last order-pipeline cast.** Let `CdxBackend` answer
  `walkAfter` with its existing `stepOrdered`, and drop the cast in
  order_iterator. This is small, needs no src/xbase change, and is covered
  by the CDXSEEK / SCOPE_NAV specs plus a new CDX walk spec.
  *Recommend: yes, as its own PR after PR 181.*
- **I-d. RAM CDX SEEK.** `CdxNativeBackend` answers no walkValue, so SEEK on
  a RAM CDX order is a linear walk. *Recommend: give it walkValue (and
  walkAll) in the same PR as I-c, or the next one.*
- **I-e. INX.** Leave INX outside the object as a read-only legacy
  container, and record it as the one documented exception. *Recommend:
  leave it; revisit only if INX gets real users.*
- **I-f. Unattached backend classes.** BptMemBackend, BPlusTreeBackend,
  SnxBackend and LmdbBackend: mark each header "lab / not attached by
  IndexManager". Do not delete them now; decide whether to retire them
  later. *Recommend: label now.*
- **I-g. isCdx / isCnx.** Leave the open-or-reopen checks alone. Replace a
  branch on type with a capability call whenever that code is next touched.
  Do not do a sweep. *Recommend: as described (no churn).*
- **I-h. AUTO's place.** AUTO is an engine value for CNX, chosen at attach
  time and recorded as `engine=AUTO`. It is not a container type, and it
  does not change the file. *Recommend: yes (matches design doc A-a..A-k).*

## 7. What this note does not do

It changes no code. Once the rulings are made, it goes into the tree as
docs/maintenance/INDEX_OBJECT_DESIGN_NOTE_V1.md, next to the B+tree
scoping doc, in the same PR as the first ruling that needs code (I-c), or
by itself if no code ruling is taken.

## 8. Outcome of the rulings (2026-12-14 PT)

- I-a, I-b, I-e, I-g, I-h: adopted as written; nothing to build.
- I-c DONE (PR after INDEX_CONTRACT): `IIndexBackend::walkAfter` takes the
  current record's stored key (`fromKey`); `CdxBackend::walkAfter` positions
  on (key, recno) on one LMDB cursor and walks the neighbours (read-only, no
  builder or maintainer change); `order_step_cdx` and its `CdxBackend` cast
  are removed; order_nav SKIP takes one neutral helper for CNX and CDX, and
  logical_nav (SET DELETED ON) reaches CDX through `order_stream_after`.
- I-d PARKED. Measured: a RAM CDX order fails SEEK's `im.isCdx()` check
  (isCdx() answers only the disk backend), so SEEK falls to a sequential scan
  with no SET NEAR (INDEX_CONTRACT marked cell ICR R3.4). Routing it through
  the order fixes NEAR but then misses records appended after the build,
  because RAM CDX does not maintain and a reopened backend forgets that it is
  stale. Fixing NEAR safely needs RAM CDX staleness to survive a reopen (or
  RAM CDX to maintain); that is a builder/maintainer question, which the
  owner reserves (curriculum), so it waits for him.
- I-f DONE: the four unattached backend headers carry a "lab / not attached"
  label.
