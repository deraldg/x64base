# Message Locale Phase 6 -- Source Export Reports

Phase 6 creates source-side review artifacts for the DotTalk++ compiled message catalog.

It previews the approved catalog split:

- `SYSTEM_MESSAGES`: stable message identity, owner, category, severity, and default text.
- `SYSTEM_MESSAGE_TEXT`: message identity plus locale-specific text templates.

Boundary:

- No DBF writes.
- No HELP DATA rebuild.
- No CMDHELPCHK mutation.
- No source-mining mutation.
- No source edits.
- No runtime execution required.
- No catalog promotion.

Generated reports are written to:

```text
docs/messaging/reports
```

Expected green status:

```text
MESSAGE_CATALOG_PHASE6_SOURCE_EXPORT_GREEN
```
