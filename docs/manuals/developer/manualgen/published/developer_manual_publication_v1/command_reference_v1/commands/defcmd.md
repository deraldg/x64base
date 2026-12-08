<!-- CANDIDATE ONLY: report-only command-reference page; no publication authority. -->
# DEFCMD

- Catalog/topic: `DOT` / `DEFCMD`
- Status: `supported`
- Implemented/supported: `T` / `T`
- Primary/confidence: `DOTREF` / `CATALOG`

## Summary

Define an ephemeral, session-only scratch command without rebuilding or editing source.

## Syntax

- `DEFCMD USAGE`
- `DEFCMD LIST`
- `DEFCMD <NAME> = <body-text>`
- `DEFCMD <NAME> <body-text>`

## Example

- `DEFCMD PING = pong`
- `DEFCMD GREET = hello there`

## Note

- Scratch commands vanish on EXIT and are never written to disk.
- A scratch command prints its stored body plus trailing arguments.
- DEFCMD cannot shadow protected built-ins or overwrite non-scratch commands.
- Remove a scratch command with UNDEFCMD.

## Related

- UNDEFCMD
- EXAMPLE

## Provenance

- Topic key: `DOT|DEFCMD`
- Included HELP rows: `26`
- HELP reference run: `DOCFLUSH-20260722-001/help_meta_export_v5`
- Disposition run: `POSTBASELINE_SUPPORTED_COVERAGE_REPAIR`

