# MSG-022B Candidate Runtime Provider Patch

This is a candidate source patch workspace, not an applied source mutation.

## Corrected source surface

Phase 22A looked for `src/help/helpdata_messages.h`, but the actual project
source may use `src/help/helpdata_messages.hpp`.

Observed locally:

- `src/help/helpdata_messages.cpp`: present
- `src/help/helpdata_messages.hpp`: present
- `src/help/helpdata_messages.h`: missing

## Candidate files staged

- `src/help/message_catalog.hpp`
- `src/help/message_catalog.cpp`

## Intended Phase 22C application

Phase 22C may copy these candidate files into `src/help`, then update the build
surface if the project does not already glob `src/help/*.cpp`.

The candidate provider does **not** yet read DBF rows. It provides a compile-safe
runtime provider boundary and active-artifact status check while preserving
compiled/static fallback.

## Why DBF loading is not patched blindly

The runtime DBF read API must be selected from existing x64base/DotTalk++ code.
Until that API is confirmed, the provider must not implement an ad hoc DBF parser.

## Boundary

- No source mutation in Phase 22B.
- No active DBF/CDX/LMDB mutation.
- No HELP DATA/CMDHELPCHK/manualgen/datadict mutation.
