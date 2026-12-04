# Message Locale Phase 22G -- SET LANGUAGE Active Catalog Lookup

Phase 22G wires a minimal runtime-visible language lookup path on top of the Phase 22F active DBF row-load provider.

It adds:

```text
SET LANGUAGE <locale>
SET LANGUAGE CHECK
SET LOCALE <locale>
SET LOCALE CHECK
```

The smoke script uses:

```text
SET LANGUAGE es
SET LANGUAGE CHECK
```

Expected proof:

```text
current language: es
message catalog mode: active_dbf
active catalog loaded: yes
lookup symbol: MESSAGE_LOCALE_SET
lookup locale: es
runtime active catalog lookup proof: yes
```

Boundary: source mutation is limited to `src/cli/cmd_set.cpp`; no active DBF/CDX/LMDB, HELP DATA, CMDHELPCHK, manualgen, or Data Dictionary/SelfDoc mutation.
