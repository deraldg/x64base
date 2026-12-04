# Message Locale Phase 22H.1 -- f-string Literal Repair

Phase 22H failed in the report writer, not in the Messaging runtime evidence.

The failure was:

```text
NameError: name 'command' is not defined
```

Cause: the Phase 22H Python review script writes Markdown using an f-string and
included the literal placeholder token `{command}`. In an f-string, that must be
escaped as `{{command}}`.

Boundary: this repair mutates only the Phase 22H review tooling script. It does
not mutate runtime source, active DBF/CDX/LMDB artifacts, HELP DATA,
CMDHELPCHK, manualgen, or Data Dictionary/SelfDoc artifacts.
