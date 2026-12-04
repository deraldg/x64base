# Message Locale Phase 22AE.6.4.1 -- Single-Variant Forensic Sandbox Proof

22AE.6.4.1 isolates one variant:

```text
V1_GO_BOTTOM_WITH_DOUBLE_QUOTES
```

It creates one fresh sandbox, captures active/default root fingerprints, runs one
runtime script, then validates whether both DBFs contain exact key rows.

Acceptable outcomes:

```text
GREEN_TWO_TABLE_VARIANT_PROVEN
GREEN_PARTIAL_ONLY
```

Only the first outcome can justify a future active-promotion candidate. Both
outcomes are safe if active fingerprints remain unchanged.
