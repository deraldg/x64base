# Message Locale Phase 22H -- SET LANGUAGE Active Message Emission

Phase 22H connects the active DBF-backed Messaging provider to one real runtime
message-emission path:

```text
SET LANGUAGE CHECK
```

This is intentionally narrow. It does not convert all command output. It adds a
single provider-backed emission block after the existing message-catalog status
output.

## Smoke script

```text
docs/messaging/scripts/MESSAGE_CATALOG_PHASE22H_SET_LANGUAGE_ACTIVE_EMISSION_SMOKE.dts
```

It checks:

```text
SET LANGUAGE CHECK
SET LANGUAGE TO es
SET LANGUAGE CHECK
SET LANGUAGE TO DEFAULT
SET LANGUAGE CHECK
```

Expected:

```text
SET LANGUAGE active message emission:
  current locale: es
  provider mode: active_dbf
  active catalog loaded: yes
  symbol: HELP_HINT_COMMAND
  text: Escriba HELP {command} para obtener mas informacion.
```

The `{command}` placeholder is intentionally not substituted in this phase.
Argument/placeholder contracts belong to a later phase.

## Boundary

Allowed source mutation:

- `src/cli/cmd_set.cpp` only

Forbidden:

- broad command-output conversion
- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
