# Message Locale Phase 22AE.6.5.7 -- Native Index/LMDB Rebuild and Promotion Plan

6.5.7 is a report-only plan after 6.5.6.2 proved the native IMPORT path.

It does not stage candidate files, rebuild CDX, rebuild LMDB, mutate active
messaging catalogs, mutate HELP DATA, mutate CMDHELPCHK, or edit source.

The plan sets the next safe step:

```text
HOLD_OR_AUTHORIZE_PHASE22AE_6_5_8_ACTIVE_BASENAME_CANDIDATE_STAGING_PACKAGE
```

Planned sequence:

1. Create active-basename candidate root.
2. Copy native-imported sandbox DBF/DTX artifacts to candidate `SYSTEM_*` basenames.
3. Prove candidate readback by absolute path.
4. Rebuild candidate CDX natively only after explicit authorization.
5. Rebuild candidate LMDB natively only after CDX proof is green.
6. Run candidate provider/readback proof.
7. Only later, with explicit authorization, perform active replacement with backup and rollback.
