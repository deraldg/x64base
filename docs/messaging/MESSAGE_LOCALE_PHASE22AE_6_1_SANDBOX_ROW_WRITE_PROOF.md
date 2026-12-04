# Message Locale Phase 22AE.6.1 -- Sandbox Row Write Proof

22AE.6.1 creates a disposable sandbox copy of the active 12/60 messaging catalog
and tests row-write behavior there only.

It does not mutate:

```text
active messaging DBF
active messaging CDX/indexes
active messaging LMDB
source files
HELP DATA
CMDHELPCHK
```

Runtime script:

```text
docs/messaging/scripts/MESSAGE_CATALOG_PHASE22AE_6_1_SANDBOX_ROW_WRITE_PROOF.dts
```

Expected if the previous path works in sandbox:

```text
sandbox messages: 13
sandbox text rows: 61
test symbol found in both tables
```

If counts move but test keys are absent, that is still useful: the failed path is
confirmed safely in sandbox and the next lane should plan an alternative syntax.
