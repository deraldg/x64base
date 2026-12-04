# Message Locale Phase 22E -- Runtime Provider Status Command Smoke

Phase 22E adds a minimal runtime-visible status hook:

```text
SET MESSAGE CATALOG CHECK
```

It proves the provider boundary is callable from the DotTalk++ runtime and reports:

- compiled fallback mode
- active catalog artifact presence
- active catalog loaded = no
- active DBF/index/LMDB paths
- read-only/no-writeback boundary

It does not load active DBF rows into live message emission. That is Phase 22F.
