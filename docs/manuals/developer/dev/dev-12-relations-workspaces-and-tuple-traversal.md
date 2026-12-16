# DEV-12 Relations, Workspaces, and Tuple Traversal

```yaml
page_id: DEV-12
title: Relations, Workspaces, and Tuple Traversal
status: DRAFT_WITH_TEMPORARY_EVIDENCE_LANES
last_verified: 2026-12-13
```

## Temporary evidence lane / future META feeder note

Where this chapter uses temporary evidence sources, those sources are not being treated as a replacement for META. They are the current available evidence until the relevant META tables are seeded, promoted, or crosswalked.

Temporary evidence rows should later reconcile into the named future META feeder tables.


## Current truth

```text
x32 MCC relation/workspace/ERSATZ path is proven
x64 workspace/ERSATZ load reporting is canary
tuple traversal is relation-aware and projection-oriented
FILEID is current reliable SelfDoc join spine
BLOCKID joins are deferred
REL ENUM is a meaningful metadata seed point
```

## Future/maturing META feeders

- `SYSCMD`
- `SYSSUBCMD`
- `SYSENTVAR`
- `SYSARGS`
- `SYSMSG`
- `SYSHELP`
- `SYSFLDDIC`

## Crosswalk targets

- `workspace-relation-crosswalk-v0.csv`
- `tuple-command-crosswalk-v0.csv`
- `relation-proof-ledger-v0.md`

## DTSCHEMA 4: the posture header (R154, 2026-12-13)

A saved workspace posture starts with a header line naming its format. Until
2026-12-13 that line was `DTSHEMA 1`, `2` or `3`, a misspelling of DTSCHEMA
("DotTalk schema"), and the number also carried the kind (2 = definition,
3 = session). Owner: "we do need dtschema 4 - dottalk schema is misspelled in
several places". Ruling R154 (`docs/ai-friendly/R_RULING_REGISTER_V1.md`,
rulings S-a to S-g, lane AIF-070) fixed both.

**The header now says the kind instead of numbering it** (S-a):

    DTSCHEMA 4
    KIND DEFINITION        <- WORKSPACE SAVE <file>  (or V2): AREA, RELATION, KEY; portable
    KIND SESSION           <- WORKSPACE SAVE <file> V3: adds roots and cursor; machine-specific

| Ruling | What it says |
|---|---|
| S-a | One version, `DTSCHEMA 4`; line two is `KIND DEFINITION` or `KIND SESSION`. |
| S-b | Readers accept `DTSHEMA 1/2/3`, `DTSCHEMA 1/2/3` and `DTSCHEMA 4`. `DTSHEMA 4`, `DTSCHEMA 5` or later, and a v4 with no known KIND are refused before anything opens. |
| S-c | Every save writes v4. `V2` and `V3` stay as the kind keywords on WORKSPACE SAVE. |
| S-d | v4 readers ignore AREA fields they do not know, by whole-key lookup, so an optional field with a safe default lands without a bump. The first one is B-j's `engine=` (DEV-45, 5.1). |
| S-e | Shipped postures migrate; the frozen `DTSHEMA 1-3` fixtures stay as they are, forever. |
| S-f | Catalog rows (append-only) and historical docs keep the old spelling. |
| S-g | MINIDB stays `MINIDB 1`. |

**Built in three PRs:**

| PR | Commit | What | Proof |
|---|---|---|---|
| 166 | `d8ed7066b` | Readers: the shared parser `include/dottalk/dtschema.hpp` accepts the old and new headers | spec DTSCHEMA_READ |
| 171, 172 | `011395b97` | Writer: every save writes `DTSCHEMA 4` + `KIND` | spec DTSCHEMA_WRITE |
| 173 | `bd0bc0a7b` | The 38 shipped postures in `dottalkpp/data/workspaces` migrated, header only (3 from `DTSHEMA 1`, 35 from `DTSHEMA 2`). Two misnamed `.dtshema` files renamed `.dtschema`. | LOAD ... PARTIAL + REGISTRY + CLOSE over all 38, before and after, byte-identical transcripts (Linux cloud) |

[R, Grimwood, MSVC Release, development `1bb0560cf`, 2026-12-13 PT]:
DTSCHEMA_READ, DTSCHEMA_WRITE and DTSCHEMA_ENGINE PASS (run for DEV-45,
section 11.1).

**Compatibility, both ways.** Every engine since 2026-12-13 loads the old
headers unchanged, so there is nothing to convert. A file written now opens
only in an engine of that date or later: an older engine refuses it with
"bad or unsupported file header" and changes nothing. In `WORKSPACE CATALOG`
the `FMT` column reads `DTSCHEMA 4` for a posture saved since then and
`DTSHEMA 2`/`3` for older rows (S-f). The reader-facing account is in the user
manual, "Workspaces and MiniDBs", Part 3.
