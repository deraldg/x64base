# Message Locale Phase 22K -- Controlled Placeholder Substitution Pilot

Phase 22K applies the Phase 22J pilot contract for `HELP_HINT_COMMAND`.

It extends only the explicit diagnostic command:

```text
SET MESSAGE EMIT <symbol> [LOCALE <locale>] [ARG <name> <value>]
```

Smoke:

```text
SET LANGUAGE es
SET MESSAGE EMIT HELP_HINT_COMMAND ARG command HELP
SET MESSAGE EMIT HELP_HINT_COMMAND LOCALE es ARG command HELP
```

Expected diagnostic text:

```text
Escriba HELP HELP para obtener mas informacion.
```

This is intentionally narrow. It does not route broad runtime output, and it does
not mutate active DBF/CDX/LMDB artifacts, HELP DATA, CMDHELPCHK, manualgen, or
Data Dictionary/SelfDoc artifacts.
