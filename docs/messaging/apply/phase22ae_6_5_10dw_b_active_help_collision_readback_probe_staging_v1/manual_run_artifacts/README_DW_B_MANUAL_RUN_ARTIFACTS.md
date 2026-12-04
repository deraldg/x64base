# DW-B manual-run artifacts

These artifacts are staged by DW-B for the next gate. They are intentionally read-only and apply-held.

Next gate: `HOLD_OR_RUN_PHASE22AE_6_5_10DX_B_ACTIVE_HELP_COLLISION_READBACK_PROBE_AND_CAPTURE_TRANSCRIPT`

The package run does not execute the probe. The next lane should run or review these staged contracts and capture a transcript/proof artifact.

Suggested operator notes:

1. Confirm DW-B status is green and savepointed.
2. Inspect `MESSAGE_LOCALE_PHASE22AE_6_5_10DW_B_ACTIVE_HELP_COLLISION_READBACK_PROBE_STAGING_PROPOSED_KEY_CANDIDATES.csv`.
3. Use the probe contract to read active HELP state for those keys only.
4. Capture a transcript/proof for the DX-B review lane.
5. Do not apply HELP DATA or CMDHELPCHK in this lane.
