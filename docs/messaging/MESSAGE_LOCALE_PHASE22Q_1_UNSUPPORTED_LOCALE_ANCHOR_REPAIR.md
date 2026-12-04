# Message Locale Phase 22Q.1 -- Unsupported-Locale Anchor Repair

Phase 22Q.1 repairs the false prior-surface check in Phase 22Q.

Observed blocker:

```text
required prior surface missing: UNSUPPORTED_MESSAGE_LOCALE
```

Actual live source evidence shows the branch uses the compiled enum name:

```text
dottalk::helpdata::MessageId::UnsupportedMessageLocale
```

So the active-catalog symbol string `UNSUPPORTED_MESSAGE_LOCALE` should be introduced
by the routed active-provider block, not required as a pre-existing source string.

This repair is limited to `src/cli/cmd_set.cpp`, preserves compiled fallback, and
does not mutate active DBF/CDX/LMDB, HELP DATA, CMDHELPCHK, manualgen, or Data
Dictionary/SelfDoc artifacts.
