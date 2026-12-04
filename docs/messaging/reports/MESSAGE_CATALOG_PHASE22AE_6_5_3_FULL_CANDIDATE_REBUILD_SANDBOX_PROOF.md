# Message Catalog Phase 22AE.6.5.3 Full Candidate Rebuild Sandbox Proof

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_3_FULL_CANDIDATE_REBUILD_SANDBOX_PROOF_STAGED_SOURCE_HELD`

This stage rebuilds the isolated sandbox DBF copies to 14/70 rows by appending
canonical candidate rows directly into sandbox DBFs only. It does not mutate
active catalog roots.

Runtime script:

```text
docs/messaging/scripts/MESSAGE_CATALOG_PHASE22AE_6_5_3_FULL_CANDIDATE_REBUILD_SANDBOX_PROOF.dts
```

Next gate:

```text
RUN_PHASE22AE_6_5_3_FULL_CANDIDATE_REBUILD_RUNTIME_THEN_VALIDATE
```
