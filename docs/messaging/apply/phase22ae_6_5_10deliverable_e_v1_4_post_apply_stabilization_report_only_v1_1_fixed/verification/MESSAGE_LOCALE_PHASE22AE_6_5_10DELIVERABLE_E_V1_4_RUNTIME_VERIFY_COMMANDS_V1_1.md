# Deliverable-E v1.4 Runtime Verification Commands

Run these in DotTalk++ after stabilization:

`	ext
DO CMDHELP
WORKSPACE OPEN DBF CDX
STRUCT ALL
SELECT 5
SMARTLIST ALL
SELECT 4
SMARTLIST ALL
SELECT 3
SMARTLIST ALL
`

Expected purpose:
- Confirm the HELP workspace still opens.
- Confirm six active HELP tables are visible.
- Confirm HELP_TOPIC / HELP_SECTION / HELP_LINE still read after the 11-row v1.4 append.
- If runtime readback fails, use the rollback script referenced in the stabilization report.
