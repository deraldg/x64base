# Message Locale Phase 14.1 -- Pathed Candidate CDX Runtime Script Repair

Phase 14 failed because the runtime script did not follow the normal DotTalk
schema/work path pattern.

This repair generates a script that explicitly sets:

```text
SET PATH DBF <candidate dbf dir>
SET PATH INDEXES <candidate indexes dir>
SET PATH LMDB <candidate lmdb dir>
```

Then it opens each candidate table in its own area and creates candidate-only
CDX tags.

## Runtime shape

```text
CLOSE ALL
SET PATH DBF docs/messaging/candidates/phase14_inactive_candidate_cdx_execution/dbf
SET PATH INDEXES docs/messaging/candidates/phase14_inactive_candidate_cdx_execution/indexes
SET PATH LMDB docs/messaging/candidates/phase14_inactive_candidate_cdx_execution/lmdb

SELECT 0
USE SYSTEM_MESSAGES
CDX CREATE
CDX ADDTAG ...

SELECT 1
USE SYSTEM_MESSAGE_TEXT
CDX CREATE
CDX ADDTAG ...

SELECT 2
```

## Boundary

Candidate workspace only. No active catalog promotion.
