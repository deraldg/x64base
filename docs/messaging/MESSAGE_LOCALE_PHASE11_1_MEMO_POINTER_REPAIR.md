# Message Locale Phase 11.1 -- Memo Pointer Repair

Phase 12 exposed a candidate DBF writer defect from Phase 11: memo-backed
fields were written with DBF memo pointers of 0, causing readback parity to fail
for localized message text rows.

Phase 11.1 fixes the inactive candidate DBF writer so precomputed DBT block
pointers are written into DBF memo fields.

## Scope

Allowed:

- Replace `tools/messaging/execute_message_catalog_phase11_inactive_candidate_dbf.py`
- Re-run inactive candidate DBF/DBT creation under the Phase 11 candidate path
- Re-run Phase 12 parity readback

Forbidden:

- Active DBF catalog mutation or promotion
- CDX/index creation
- LMDB creation
- HELP DATA mutation
- CMDHELPCHK mutation
- Source-mining mutation
- Source-code mutation outside the messaging tool script
- Required DotTalk++ runtime execution
