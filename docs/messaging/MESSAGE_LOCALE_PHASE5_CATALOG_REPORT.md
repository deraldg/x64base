# MESSAGE_LOCALE_PHASE5_CATALOG_REPORT

Status: implementation package

Purpose: expose a report-only runtime preview of the approved message catalog shape before DBF/catalog promotion.

Runtime commands:

```text
SET LANGUAGE REPORT
SET LANGUAGE REPORT <locale>
SET LOCALE REPORT
SET LOCALE REPORT <locale>
```

The report previews:

- `SYSTEM_MESSAGES` identity rows: message key, owner, category, severity.
- `SYSTEM_MESSAGE_TEXT` coverage rows: available locale rows per message.
- Catalog validation issue count.

Boundary:

- No DBF writes.
- No HELP DATA rebuild.
- No CMDHELPCHK mutation.
- No source-mining mutation.
- No file export from the runtime command.
- No catalog promotion.
- English DotScript/xBase command grammar remains canonical.
