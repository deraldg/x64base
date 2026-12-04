# Message Locale Phase 22G -- SET MESSAGE CATALOG GET Locale Lookup

Phase 22G is the first runtime-visible active catalog lookup proof.

It adds:

```text
SET MESSAGE CATALOG GET <symbol> [locale]
```

The command calls the Messaging provider and resolves text from the active DBF
catalog when loaded, with fallback to `en-US`.

## Smoke script

```text
docs/messaging/scripts/MESSAGE_CATALOG_PHASE22G_SET_MESSAGE_CATALOG_GET_SMOKE.dts
```

It checks:

```text
SET MESSAGE CATALOG CHECK
SET MESSAGE CATALOG GET HELP_HINT_COMMAND en-US
SET MESSAGE CATALOG GET HELP_HINT_COMMAND es
SET MESSAGE CATALOG GET HELP_HINT_COMMAND fr
SET MESSAGE CATALOG GET HELP_HINT_COMMAND de
SET MESSAGE CATALOG GET HELP_HINT_COMMAND it
SET MESSAGE CATALOG GET HELP_HINT_COMMAND xx-XX
```

## Boundary

Allowed source mutation:

- `src/cli/cmd_set.cpp` only

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
