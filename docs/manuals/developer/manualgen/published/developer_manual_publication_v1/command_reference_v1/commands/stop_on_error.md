<!-- CANDIDATE ONLY: report-only command-reference page; no publication authority. -->
# STOP_ON_ERROR

- Catalog/topic: `DOT` / `STOP_ON_ERROR`
- Status: `supported`
- Implemented/supported: `T` / `T`
- Primary/confidence: `DOTREF` / `CATALOG`

## Summary

Set or report the severity threshold at which a running DotScript aborts.

## Syntax

- `STOP_ON_ERROR`
- `STOP_ON_ERROR OFF | WARNING | ERROR`
- `STOP_ON_ERROR USAGE`

## Note

- With no argument, the command reports the current threshold.
- OFF never aborts; WARNING aborts on warning-or-worse; ERROR aborts on errors.
- `DOTTALK_ERRORSTOP` supplies the startup default.
- `SET ERRORSTOP TO <severity>` is the compatibility form.
- The threshold is evaluated against canonical errors recorded through the messaging path.

## Related

- ERROR_STATUS
- SET ERRORSTOP

## Provenance

- Topic key: `DOT|STOP_ON_ERROR`
- Included HELP rows: `20`
- HELP reference run: `DOCFLUSH-20260722-001/help_meta_export_v5`
- Disposition run: `POSTBASELINE_SUPPORTED_COVERAGE_REPAIR`

