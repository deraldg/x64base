# Message Locale Phase 14 -- Inactive Candidate CDX Tag Execution

Phase 14 is authorized for inactive-candidate CDX tag execution only.

## Two-step workflow

1. Prepare the candidate workspace and DotTalk++ `.dts` script.
2. Run the generated script inside DotTalk++.
3. Validate candidate CDX artifacts and tag-name evidence.
4. Append MSG-014 if green.

## Boundary

Allowed:

- Candidate DBF/DBT copies under `docs/messaging/candidates/phase14_inactive_candidate_cdx_execution`
- Candidate-only CDX creation under the same inactive candidate workspace

Forbidden:

- Active DBF/catalog mutation
- Active CDX/index mutation
- LMDB creation
- HELP DATA mutation
- CMDHELPCHK mutation
- Source-mining mutation
- Source-code mutation
- Active catalog promotion

## Generated DotTalk++ command

```text
DO docs/messaging/candidates/phase14_inactive_candidate_cdx_execution/scripts/MESSAGE_CATALOG_PHASE14_CREATE_CANDIDATE_CDX_TAGS
QUIT
```
