# Message Locale Phase 22F -- Active DBF Row-Load Provider

Phase 22F is the next authorized Messaging gate after the provider status smoke.

It changes the provider from:

```text
active catalog present: yes
active catalog loaded: no
```

to a read-only row-load provider that opens the active x64 catalog DBFs through
the existing xbase `DbArea`/memo auto-attach path.

## Intended runtime proof

```text
SET MESSAGE CATALOG CHECK
```

Expected:

```text
mode: active_dbf
active catalog present: yes
active catalog loaded: yes
message count: 12
text row count: 60
detail: active Messaging DBF rows loaded; compiled fallback available
```

## Boundary

Allowed source mutation:

- `src/help/message_catalog.cpp`
- `src/cli/cmd_set.cpp` status output only

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
