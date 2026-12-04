# Message Locale Phase 22AE.6.5.1 -- Import or Rebuild Sandbox Proof Package

22AE.6.5.1 is sandbox/readiness focused.

It does not execute an import yet. It stages:

```text
isolated sandbox DBF/index/LMDB copies
candidate-row discovery
read-only sandbox open readiness probe
IMPORT / APPEND FROM usage-surface probe
protected fingerprint validation
```

Acceptable green outcomes:

```text
GREEN_IMPORT_SURFACE_CANDIDATE_READY
GREEN_REBUILD_PATH_REQUIRED
GREEN_CANDIDATE_DISCOVERY_REQUIRED
```

No active promotion is authorized.
