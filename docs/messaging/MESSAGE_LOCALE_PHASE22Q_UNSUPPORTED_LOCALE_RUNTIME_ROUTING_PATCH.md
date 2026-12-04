# Message Locale Phase 22Q -- Unsupported-Locale Runtime Routing Patch

Phase 22Q applies the Phase 22P selected low-risk runtime routing seam.

Selected seam:

```text
SET LANGUAGE unsupported-locale rejection/status path
symbol: UNSUPPORTED_MESSAGE_LOCALE
source: src/cli/cmd_set.cpp
```

The patch inserts active-provider routing inside the unsupported-locale branch
before the existing compiled/static fallback. If active-provider lookup returns
empty, fallback remains.

Proof lane behavior remains gated:

```text
SET MESSAGE PROOF ON
SET LANGUAGE zz
```

should emit:

```text
Message routing proof: active_dbf UNSUPPORTED_MESSAGE_LOCALE
```

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
- central command-output routing
