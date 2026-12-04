# Message Locale Phase 18.2 -- DTX Memo-Sidecar Repair

The Windows Explorer screenshot of the x64 candidate DBF directory shows:

```text
SYSTEM_MESSAGE_TEXT.dbf
SYSTEM_MESSAGE_TEXT.dtx
SYSTEM_MESSAGES.dbf
```

So the x64 memo sidecar for `SYSTEM_MESSAGE_TEXT` is `.dtx`.

Phase 18.1 repaired the general idea by discovering sidecars, but its extension
allow-list still omitted `.dtx`. Phase 18.2 adds `.dtx` to the sidecar allow-list.

## Critical correction

```text
DBF_SIDE_EXTENSIONS = [".dbt", ".dtx", ".fpt", ".memo", ".mnt"]
```

## Use

Run the Phase 18.2 wrapper. It invokes the patched promotion engine and writes
the same Phase 18.1 promotion reports, then append `MSG-018.2`.

## Boundary

Allowed after explicit operator authorization:

- active Messaging DBF replacement
- active Messaging `.dtx` memo sidecar replacement
- active Messaging CDX replacement
- active Messaging LMDB environment replacement

Forbidden:

- HELP DATA mutation
- CMDHELPCHK mutation
- source-mining mutation
- source-code mutation
- manualgen mutation
- Data Dictionary / SelfDoc mutation
- unrelated active catalog mutation
