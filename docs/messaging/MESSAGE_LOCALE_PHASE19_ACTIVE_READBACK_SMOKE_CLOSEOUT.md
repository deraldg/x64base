# Message Locale Phase 19 -- Active Readback Smoke Closeout

Phase 19 closes the active readback smoke after MSG-018.2 promotion.

It validates that active promoted tables under `dottalkpp/data/messaging` open
as x64/v64 with expected counts and fields.

## Scope

Proves:

- `SYSTEM_MESSAGES` active table opens as v64 with 12 records.
- `SYSTEM_MESSAGE_TEXT` active table opens as v64 with 60 records.
- `TEXT M`, `MSGLOCALE`, and `SYMBOLLOC` are present.

Does not claim:

- active CDX tag/order query proof
- active LMDB lookup/query proof

Those can be Phase 20 if needed.
