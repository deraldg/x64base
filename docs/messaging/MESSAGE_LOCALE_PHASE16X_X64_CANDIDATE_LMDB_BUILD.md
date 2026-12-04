# Message Locale Phase 16X -- x64 Candidate LMDB Build

Phase 16X is the authorized LMDB pass/fail test over the corrected x64 candidate
substrate.

The candidate DBF/CDX substrate is:

```text
docs/messaging/candidates/phase15x_x64_candidate_rebuild
```

## Scope

Allowed:

- Clean the inactive x64 candidate LMDB directory during prepare
- Run `BUILDLMDB CLEAN YES` inside DotTalk++ against x64 candidate tables/CDX
- Create candidate-only LMDB/MDB artifacts
- Validate MDB artifacts exist
- Append MSG-016X if green

Forbidden:

- Active DBF/catalog mutation
- Active CDX/index mutation
- Active LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- Source-mining mutation
- Source-code mutation
- Active catalog promotion

## Runtime command

After prepare, run DotTalk++ and execute:

```text
DO D:\code\ccode\docs\messaging\candidates\phase15x_x64_candidate_rebuild\scripts\MESSAGE_CATALOG_PHASE16X_BUILD_X64_CANDIDATE_LMDB
QUIT
```

Capture relevant output into:

```text
docs\messaging\runlog\MSG-016X_X64_LMDB_RUNTIME_PROOF.md
```
