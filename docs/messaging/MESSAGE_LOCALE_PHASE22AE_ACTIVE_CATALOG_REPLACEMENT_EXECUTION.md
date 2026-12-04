# Message Locale Phase 22AE -- Active Catalog Replacement Execution

Phase 22AE is an active messaging catalog mutation phase.

It requires:

```text
-AllowActiveCatalogMutation
no running dottalkpp process
MSG-022AD savepoint present
```

It backs up active messaging roots before attempting to append the two
proof-status message symbols and ten locale text rows.

Allowed in 22AE:

```text
active messaging DBF row append
backup of active messaging DBF/CDX/LMDB roots
```

Still forbidden:

```text
source mutation
HELP DATA mutation
CMDHELPCHK mutation
command registry mutation
manualgen mutation
Data Dictionary/SelfDoc mutation
```

After 22AE, run Phase 22AF readback/runtime validation.
