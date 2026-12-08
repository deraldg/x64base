<!-- CANDIDATE ONLY: report-only command-reference page; no publication authority. -->
# DEFFN

- Catalog/topic: `DOT` / `DEFFN`
- Status: `supported`
- Implemented/supported: `T` / `T`
- Primary/confidence: `DOTREF` / `CATALOG`

## Summary

Define an ephemeral, session-only expression function through the runtime custom-function seam.

## Syntax

- `DEFFN USAGE`
- `DEFFN LIST`
- `DEFFN <NAME> = <body-text>`
- `DEFFN <NAME> <body-text>`

## Example

- `DEFFN GREET = hello`
- `? GREET()` returns `hello`

## Note

- Custom functions vanish on EXIT and are never written to disk.
- The current body returns stored text; arguments are accepted but ignored.
- DEFFN cannot shadow a compiled built-in function.
- Remove a custom function with UNDEFFN.

## Related

- UNDEFFN
- DEFCMD

## Provenance

- Topic key: `DOT|DEFFN`
- Included HELP rows: `20`
- HELP reference run: `DOCFLUSH-20260722-001/help_meta_export_v5`
- Disposition run: `POSTBASELINE_SUPPORTED_COVERAGE_REPAIR`

