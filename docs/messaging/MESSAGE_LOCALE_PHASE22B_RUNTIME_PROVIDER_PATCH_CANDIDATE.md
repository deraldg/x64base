# Message Locale Phase 22B -- Runtime Provider Patch Candidate Staging

Phase 22B is the authorized next step after Phase 22A, but it still avoids blind
source mutation.

It corrects the source-surface model, stages candidate runtime provider source
files, and prepares an explicit Phase 22C apply gate.

## Important correction

Phase 22A scanned for `src/help/helpdata_messages.h`. The current source surface
may use:

```text
src/help/helpdata_messages.hpp
```

Phase 22B detects this and stages the provider candidate accordingly.

## Candidate provider files

Staged under:

```text
docs/messaging/patches/phase22b_runtime_provider_candidate/src/help
```

Files:

```text
message_catalog.hpp
message_catalog.cpp
```

## Boundary

No `src/` files are edited by Phase 22B.
