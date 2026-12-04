# Message Locale Phase 22E.1 -- Status Hook Anchor Repair

The original Phase 22E patch failed before source mutation because it used an
overly exact box-drawing comment anchor for the `SET TABLE BUFFER` section.

Phase 22E.1 repairs the patcher to anchor on the semantic C++ branch instead:

```text
if (opt == "TABLE") {
```

It also uses the safer include path:

```text
#include "help/message_catalog.hpp"
```

because `cmd_set.cpp` already includes headers using the `cli/...` path style.

## Boundary

Allowed:

- update `src/cli/cmd_set.cpp` only

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
