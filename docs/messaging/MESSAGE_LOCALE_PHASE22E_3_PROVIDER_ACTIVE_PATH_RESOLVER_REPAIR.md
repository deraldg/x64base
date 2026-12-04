# Message Locale Phase 22E.3 -- Provider Active Path Resolver Repair

The runtime status hook is callable, but it reported:

```text
active catalog present: no
active Messaging DBF artifacts not found
```

That means the provider boundary works, but the active catalog path resolver is
too naive. It checked `dottalkpp/data/messaging` relative to the process working
directory, while DotTalk++ may run from `dottalkpp/bin` or another runtime cwd.

Phase 22E.3 repairs `src/help/message_catalog.cpp` so provider status searches
current working directory and ancestor-relative layouts such as:

```text
<repo>/dottalkpp/data/messaging
<repo>/dottalkpp/data/indexes/messaging
<repo>/dottalkpp/data/lmdb/messaging
<repo>/dottalkpp/data/dbf/messaging   (defensive fallback)
```

## Boundary

Allowed:

- replace `src/help/message_catalog.cpp` provider path resolver

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
