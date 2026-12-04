# Message Locale Phase 22M -- Low-Risk SET LANGUAGE Runtime Routing Patch

Phase 22M applies the Phase 22L selected low-risk runtime routing seam.

Selected seam:

```text
SET LANGUAGE / SET LOCALE status output
symbol: MESSAGE_LOCALE_SET
source: src/cli/cmd_set.cpp
```

The patch inserts an active-provider route after `S.message_locale` is updated.
If the active provider does not return text, existing compiled/static fallback
below the inserted block remains in place.

This phase intentionally includes a temporary proof line:

```text
Message routing proof: active_dbf MESSAGE_LOCALE_SET
```

That proof line lets the runtime smoke distinguish active-provider routing from
compiled fallback, since the user-facing text may be identical.

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
- central command-output routing
