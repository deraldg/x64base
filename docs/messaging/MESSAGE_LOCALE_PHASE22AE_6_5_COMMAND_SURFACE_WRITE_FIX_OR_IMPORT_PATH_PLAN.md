# Message Locale Phase 22AE.6.5 -- Command-Surface Write Fix or Import Path Plan

22AE.6.5 is report-only.

It accepts the 6.4.3 reality:

```text
isolation worked
row append still happens
exact keys still do not land
active promotion remains closed
```

The plan compares:

```text
REPAIR_REPLACE_COMMAND_SEMANTICS
CSV_IMPORT_OR_APPEND_FROM_SANDBOX
FULL_CANDIDATE_CATALOG_REBUILD_SANDBOX
```

Next gate:

```text
HOLD_OR_AUTHORIZE_PHASE22AE_6_5_1_IMPORT_OR_REBUILD_SANDBOX_PROOF_PACKAGE
```
