# DEV-09 Indexing: INX, CNX, CDX, LMDB

```yaml
page_id: DEV-09
title: Indexing: INX, CNX, CDX, LMDB
status: DRAFT_WITH_TEMPORARY_EVIDENCE_LANES
last_verified: 2026-05-24
```

## Temporary evidence lane / future META feeder note

Where this chapter uses temporary evidence sources, those sources are not being treated as a replacement for META. They are the current available evidence until the relevant META tables are seeded, promoted, or crosswalked.

Temporary evidence rows should later reconcile into the named future META feeder tables.


## Core doctrine

CDX is the logical/user-facing multi-tag abstraction. LMDB is the physical backend.

## Open index architecture

Indexing is not treated as a sealed black box.

The current architecture intentionally exposes:

- index attach/open behavior
- rebuild behavior
- order/tag selection
- verification and inspection paths
- educational index-lab experiments

That means the indexing chapter must account for both production-facing and
teaching-facing surfaces.

Current families to preserve clearly:

- `INX` for single-index educational and compatibility work
- `CNX` for x32/VFP-family structural indexing, and by explicit request on x64
  tables (owner ruling 2026-08-09). Design, format, maintenance and known gaps:
  DEV-43, `dev-43-cnx-container.md`.
- `CDX` as the multi-tag logical container
- `LMDB` as the x64 physical backend under CDX
- `SCX` / `SIX` as local or student index-lab seams that demonstrate open
  architecture rather than ordinary production indexing

## Index ownership rule

The index family owns:

- tag metadata
- order traversal behavior
- attach/detach semantics
- rebuild semantics
- verification semantics

Projection layers such as LIST, BROWSE, ERSATZ, GUI, and TUI may demonstrate
ordered traversal, but they do not own index truth.

## Mixed-surface rule

The runtime can teach multiple indexing families without pretending they are all
the same thing.

Manual rule:

- describe canonical runtime indexing honestly
- keep educational/index-lab surfaces visible
- do not flatten `SCX`/`SIX` into the ordinary CNX/CDX/LMDB abstraction
- do not let a browser or GUI description become the authority for index state

## What an index stores

- `CDX` over LMDB stores a key per row, built in one place
  (`include/xindex/lmdb_key.hpp`): text upper-cased and padded, numbers and
  datetimes as 8 bytes whose byte order is their value order. `2INX` files use
  the same number and datetime keys (`include/cli/inx_key.hpp`).
- `CNX` stores no keys. It compares the live field values
  (`include/xindex/sort_key.hpp`).

A datetime (`T`) key is the day number, then the milliseconds of the day, each
4 bytes, high byte first (`include/xindex/datetime_key.hpp`, DQ-0250,
2026-12-22). Before that a `T` key held the date alone: rows of one day came
back in record order and `SEEK` for a time missed. All zero bytes are a blank,
which sorts first. Text finer than a millisecond is kept as a lower bound and
equals nothing.

The field codec returns milliseconds since DQ-0250 step 3 (same day). A `T`
index or an `.xcol` copy built earlier over rows that already held milliseconds
(written by FoxPro, say) has them at the whole second. No version number tells
these apart, because the key format did not change: rebuild them once. Spec:
`DATETIME_MS`; unit test `dottalkpp_datetime_codec_test`.

The `.cdx.meta` file beside a container says which keys it holds:

| `KEY_FORMAT` | Meaning |
| --- | --- |
| 2 | numbers in number order |
| 3 | and equal keys in record order |
| 4 | and datetimes in time order; written only for a table with a `T` field |

A container older than its table needs is refused with "run BUILDLMDB". A
format-3 container of a table with a `T` field opens as long as no tag is on
that field. An older program refuses a format-4 container. `2INX` files carry
version 3, or 4 over a `T` field; an older one over a `T` field is refused with
"rebuild it with REINDEX or INDEX ON". An older program does not check for the
newer version: its `INDEXSEEK` misses in such a file. Specs: `DATETIME_INDEX`,
`INXNUMKEY`; unit tests `dottalkpp_datetime_key_test`,
`dottalkpp_lmdb_key_format_test`.

## Current practical direction

The intended practical direction is:

- x64 production work prefers CDX plus LMDB backend storage
- x32/VFP compatibility work keeps CNX/IDX-style historical paths visible
- INX remains useful for teaching and timing/sort experiments
- open index APIs and lab commands remain part of the architecture story
  because x64base is meant to be learnable and extendable
## Future/maturing META feeders

- `SYSCMD`: index command identity and handlers
- `SYSSUBCMD`: SET ORDER and related subcommands
- `SYSENTVAR`: aliases, shortcuts, reexpressions
- `SYSARGS`: tag/order/key argument metadata
- `SYSMSG`: index warnings/errors
- `SYSHELP`: index concept help

## SET ORDER canary

Reported active order must agree with actual traversal order before marking an order path PROVEN.

## Crosswalk target

`index-command-crosswalk-v0.csv`
