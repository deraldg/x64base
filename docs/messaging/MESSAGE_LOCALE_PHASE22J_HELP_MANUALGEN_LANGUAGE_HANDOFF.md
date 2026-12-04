# Message Locale Phase 22J -- HELP / Manualgen Language Handoff

Status: `MESSAGE_CATALOG_PHASE22J_HELP_MANUALGEN_LANGUAGE_HANDOFF_GREEN_REPORT_ONLY`

Phase 22J is a report-only handoff. It gives HELP, CMDHELPCHK, manualgen,
SelfDoc, and Data Dictionary enough requirements data to support the runtime
language work without taking ownership of localized runtime text.

## Proven runtime language substrate

- Active Messaging DBF provider loads runtime rows.
- Current message rows: 12
- Current localized text rows: 60
- Current locales: de;en-US;es;fr;it
- SET MESSAGE CATALOG GET resolves active catalog text.
- SET LANGUAGE CHECK emits provider-backed message text.
- Argument substitution is proven for `{command}` via `command=USE`.
- Missing locale fallback to `en-US` is proven.
- Runtime use is read-only: no DBF/CDX/LMDB mutation or runtime writeback.

## Source-of-truth rule

Messaging is the source of truth for runtime messages and localized runtime
message text.

HELP and manuals may describe, reference, audit, and explain Messaging symbols,
but they should not own or rewrite runtime-localized text.

## HELP requirements

See:

```text
docs/messaging/reports/message_catalog_phase22j_help_requirements_v1.csv
```

## Manualgen requirements

See:

```text
docs/messaging/reports/message_catalog_phase22j_manualgen_requirements_v1.csv
```

## SelfDoc / Data Dictionary requirements

See:

```text
docs/messaging/reports/message_catalog_phase22j_selfdoc_datadict_requirements_v1.csv
```

## Boundary

Phase 22J performs no HELP DATA mutation, no CMDHELPCHK mutation, no manualgen
publication/catalog mutation, no Data Dictionary/SelfDoc mutation, no source
mutation, and no active Messaging catalog mutation.
