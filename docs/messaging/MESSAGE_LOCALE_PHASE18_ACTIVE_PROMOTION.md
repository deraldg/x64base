# Message Locale Phase 18 -- Active Messaging Catalog Promotion

Phase 18 promotes the proven x64 Messaging catalog candidate into the active
DotTalk++ data messaging layout.

## Default active layout

```text
DBF     dottalkpp/data/messaging
INDEXES dottalkpp/data/indexes/messaging
LMDB    dottalkpp/data/lmdb/messaging
```

## Source candidate

```text
docs/messaging/candidates/phase15x_x64_candidate_rebuild
```

## Promoted tables

```text
SYSTEM_MESSAGES
SYSTEM_MESSAGE_TEXT
```

## Boundary

Allowed after explicit operator authorization:

- active Messaging DBF/DBT replacement
- active Messaging CDX replacement
- active Messaging LMDB environment replacement

Forbidden:

- HELP DATA mutation
- CMDHELPCHK mutation
- source-mining mutation
- source-code mutation
- manualgen mutation
- Data Dictionary / SelfDoc mutation
- unrelated active catalog mutation

## Post-promotion smoke

The promotion script generates:

```text
docs/messaging/scripts/MESSAGE_CATALOG_PHASE18_ACTIVE_READBACK_SMOKE.dts
```

Run it in DotTalk++ to verify the active messaging path opens the promoted x64
tables.
