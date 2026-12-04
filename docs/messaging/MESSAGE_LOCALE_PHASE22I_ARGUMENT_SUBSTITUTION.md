# Message Locale Phase 22I -- Argument Substitution

Phase 22I proves runtime placeholder substitution over active catalog text.

It extends:

```text
SET MESSAGE CATALOG GET <symbol> [locale]
```

to accept:

```text
SET MESSAGE CATALOG GET <symbol> [locale] [name=value ...]
```

The narrow smoke uses:

```text
SET MESSAGE CATALOG GET HELP_HINT_COMMAND en-US command=USE
SET MESSAGE CATALOG GET HELP_HINT_COMMAND es command=USE
SET MESSAGE CATALOG GET HELP_HINT_COMMAND xx-XX command=USE
```

Expected:

```text
Type HELP USE for more information.
Escriba HELP USE para obtener mas informacion.
Type HELP USE for more information.
```

This proves runtime substitution. It does not yet create formal
`SYSTEM_MESSAGE_ARGS`; that remains a later contract/schema phase.

## Boundary

Allowed source mutation:

- `src/cli/cmd_set.cpp` only

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
