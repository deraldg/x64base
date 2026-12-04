# Message Locale Phase 22S1.3 -- Live-Source HELP_HINT_COMMAND Repair

Phase 22S1.2 blocked because its precondition looked at a report file rather than
accepting the live source evidence. The live source already contains the S1
helper and route, but the route is still after `show_fox_topic_local(opts.term)`.
The source also shows a literal `\n\n` artifact before
`inline bool show_reflected_command_topic`.

Phase 22S1.3 repairs both:

```text
1. Move the HELP_HINT_COMMAND route before show_fox_topic_local(opts.term).
2. Repair the literal escaped-newline source artifact.
```

Boundaries remain unchanged: no HELP DATA, CMDHELPCHK, command registry, active
DBF/CDX/LMDB, manualgen, or Data Dictionary/SelfDoc mutation.
