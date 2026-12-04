# Message Locale Phase 22AC -- Active Catalog Replacement with Backup Plan

Phase 22AC plans active messaging catalog replacement with mandatory backup.

It does not apply the replacement.

Planned later active target:

```text
messages: 14
text rows: 70
```

Allowed later active scope, only after separate authorization:

```text
active messaging DBF/CDX/LMDB only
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

Next gate:

```text
HOLD_OR_AUTHORIZE_PHASE22AD_ACTIVE_CATALOG_REPLACEMENT_APPLY_PACKAGE
```
