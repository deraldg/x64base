# Message Locale Phase 22AE.6.4.3 -- Fully Isolated Sandbox Write Proof

22AE.6.4.3 creates a fresh sandbox with:

```text
sandbox DBF copies
sandbox-local index/LMDB copies
co-located CDX files beside the sandbox DBFs
selected active/default messaging fingerprints before and after runtime
```

It is still sandbox-only. No active promotion is authorized.

Acceptable savepoint outcomes:

```text
GREEN_TWO_TABLE_VARIANT_PROVEN
GREEN_ISOLATED_PARTIAL_ONLY
```

Any protected fingerprint change blocks the savepoint.
