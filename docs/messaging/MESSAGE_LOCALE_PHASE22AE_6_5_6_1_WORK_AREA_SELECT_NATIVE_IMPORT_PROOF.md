# Message Locale Phase 22AE.6.5.6.1 -- Work-Area SELECT Native IMPORT Proof

6.5.6 proved that native `IMPORT` changed the fresh sandbox DBFs to 14/70,
but the generated DTS did not use work-area discipline correctly and triggered
`already open in current area` warnings when trying to re-USE an open table.

6.5.6.1 creates a fresh sandbox and uses:

```text
SELECT 1
USE <absolute message dbf>
IMPORT <absolute message csv>
SELECT MSG6561_MESSAGES_NATIVE_IMPORT
COUNT

SELECT 2
USE <absolute text dbf>
IMPORT <absolute text csv>
SELECT MSG6561_TEXT_NATIVE_IMPORT
COUNT
```

Rules preserved:

- Use DotTalk++/x64base native IMPORT for actual writes.
- Use explicit work areas before opening tables.
- Use SELECT table-name proof instead of re-USE proof.
- Use absolute DBF and CSV paths in the authoritative proof.
- Keep active messaging catalog, HELP DATA, CMDHELPCHK, source, active CDX, and active LMDB untouched.
