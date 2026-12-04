# Messaging Boundary Model v2

The Messaging savepoint thread now distinguishes **allowed candidate mutations**
from **forbidden active/protected mutations**.

## Why

Earlier savepoints used a generic boundary phrase such as:

```text
no DBF writes; no CDX/index creation
```

That was correct for early planning phases, but wrong for later candidate phases:

- Phase 11 intentionally created inactive candidate DBF/DBT files.
- Phase 14 intentionally created inactive candidate CDX files.

The important boundary is not "no files anywhere." The important boundary is:

```text
candidate-only mutations are allowed when explicitly authorized;
active/protected catalog mutation remains forbidden unless separately authorized.
```

## New boundary fields

The upgraded `append_messaging_savepoint.py` supports:

```text
--allowed-candidate-mutations
--forbidden-active-mutations
--boundary-summary
--source-reports
--lane
```

It remains backward compatible with older calls that use:

```text
--source-report
```

## Current correction

`append_messaging_boundary_correction_MSG_014B.py` appends a corrective
savepoint without rewriting history.

MSG-014B records:

- inactive candidate CDX creation was allowed and observed
- active DBF/catalog mutation did not occur
- LMDB creation did not occur
- HELP DATA/CMDHELPCHK/source-mining/source edits did not occur
- active catalog promotion did not occur
