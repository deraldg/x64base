# Active Message Catalog Seed Gap

Date: 2026-06-25

## Purpose

Record the current gap between:

1. the compiled DotTalk++ message registry in `src/help/helpdata_messages.*`
2. the active DBF-backed messaging catalog under `dottalkpp/data/messaging`

This note is scoped to runtime/user-visible messaging, especially localization coverage for the command surfaces recently routed through the shared message layer.

## Current Active DBF State

Live runtime inspection was performed against:

- `D:\code\ccode\dottalkpp\data\messaging\SYSTEM_MESSAGES.dbf`
- `D:\code\ccode\dottalkpp\data\messaging\SYSTEM_MESSAGE_TEXT.dbf`

Observed runtime/provider counts:

- messages: `14`
- text rows: `70`
- locales present: `en-US`, `es`, `fr`, `de`, `it`

Observed schema expectation in
`D:\code\ccode\dottalkpp\data\schemas\messaging\message_catalog.dtschema`:

- `MESSAGE_COUNT: 12`
- `TEXT_ROW_COUNT: 60`

Conclusion:

- the active catalog has moved beyond the schema note
- the schema expectation block is stale and should be updated later

## Symbols Currently Seeded In Active DBF

The active DBF currently carries these user-facing symbols across the five locales above:

1. `HELP_HINT_COMMAND`
2. `MESSAGE_LOCALE_SET`
3. `UNSUPPORTED_MESSAGE_LOCALE`
4. `UNKNOWN_COMMAND`
5. `MISSING_ARGUMENT`
6. `TOO_MANY_ARGUMENTS`
7. `INVALID_SYNTAX`
8. `INVALID_OPTION`
9. `COMMAND_NOT_IMPLEMENTED`
10. `COMMAND_DEPRECATED`
11. `NO_OPEN_TABLE`
12. `NO_SELECTED_AREA`

The active table also contains two proof/candidate lanes:

13. `MESSAGE_PROOF_MODE_STATUS`
14. `MESSAGE_PROOF_BOUNDARY_NOTE`

Notes:

- Rows `1..60` are the twelve core symbols above, multiplied across five locales.
- Rows `61..70` are the two proof symbols, also multiplied across five locales.
- The proof symbols are marked `CANDIDATE`, while the core rows are `ACTIVE`.

## Compiled Registry Coverage Relevant To Current Messaging Work

The compiled registry already defines additional symbols that are now wired into live command surfaces or command-adjacent diagnostics.

### Set / Messaging Lane

1. `SET_MESSAGE_PROOF_USAGE_TEXT`
2. `SET_MESSAGE_EMIT_USAGE_TEXT`
3. `MSGMGR_USAGE_TEXT`
4. `MSGMGR_STATUS_TITLE`
5. `MSGMGR_STATUS_BODY_TEXT`

### Navigation / Table Surface

1. `DISPLAY_USAGE_TEXT`
2. `USE_USAGE_TEXT`
3. `GO_USAGE_TEXT`
4. `GOTO_USAGE_TEXT`
5. `SKIP_USAGE_TEXT`
6. `TOP_USAGE_TEXT`
7. `BOTTOM_USAGE_TEXT`
8. `FIRST_USAGE_TEXT`
9. `LAST_USAGE_TEXT`
10. `NEXT_USAGE_TEXT`
11. `PRIOR_USAGE_TEXT`

### Subsystem / Maintenance Surface

1. `BUILDLMDB_USAGE_TEXT`
2. `BBOX_USAGE_TEXT`
3. `MAINT_USAGE_TEXT`
4. `DDICT_USAGE_TEXT`
5. `DDICT_STATUS_TITLE`
6. `HELP_USAGE_TEXT`
7. `MANUAL_CATALOG_STATUS_TITLE`

## Main Gap

The runtime plumbing is working, but the active DBF is still a narrow seed catalog.

That means:

1. core global diagnostics localize correctly today
2. many routed command surfaces still fall back to compiled messages
3. active DBF localization does not yet cover the usage/help/status surfaces that have already been normalized in code

This is why the messaging demo can prove locale switching through:

- `UNKNOWN_COMMAND`
- `MSGMGR STATUS`

but still shows English in areas where the active DBF has no seeded row for the symbol being requested.

## Normalization Analysis

Three implementation layers are now visible:

### Layer 1: Compiled Registry

The compiled registry in `src/help/helpdata_messages.*` is now the strongest normalization point.

It provides:

- stable message IDs
- stable symbol names
- default English text
- placeholder contracts
- locale fallback behavior

This layer is coherent and already broad enough to support staged rollout.

### Layer 2: Active DBF Overlay

The DBF-backed catalog is acting as a runtime override/source of truth for promoted locales.

This is the correct direction for:

- localized runtime messages
- staged promotions
- maintenance by Python/C++ tooling
- cross-platform data-driven updates

But it is still only partially seeded.

### Layer 3: Command Call Sites

Recent work moved several command surfaces off hard-coded console strings and onto shared message lookups.

This is also the correct direction, because it separates:

- command behavior
- user-facing text

The remaining work is not primarily command refactoring. It is catalog seeding and promotion.

## Recommended Seed Order

### Priority A: Finish The Current Messaging Demonstration Lane

Seed these first:

1. `SET_MESSAGE_PROOF_USAGE_TEXT`
2. `SET_MESSAGE_EMIT_USAGE_TEXT`
3. `MSGMGR_USAGE_TEXT`
4. `MSGMGR_STATUS_TITLE`
5. `MSGMGR_STATUS_BODY_TEXT`

Reason:

- they are already part of the messaging lane
- they make the demo materially stronger
- they prove status text, usage text, and body text behavior together

### Priority B: Cover The Routed Navigation/Table Surface

Seed these next:

1. `DISPLAY_USAGE_TEXT`
2. `USE_USAGE_TEXT`
3. `GO_USAGE_TEXT`
4. `GOTO_USAGE_TEXT`
5. `SKIP_USAGE_TEXT`
6. `TOP_USAGE_TEXT`
7. `BOTTOM_USAGE_TEXT`
8. `FIRST_USAGE_TEXT`
9. `LAST_USAGE_TEXT`
10. `NEXT_USAGE_TEXT`
11. `PRIOR_USAGE_TEXT`

Reason:

- these commands are basic shell literacy surfaces
- they are high-frequency educational/runtime touchpoints
- once seeded, the runtime looks substantially more language-aware without changing engine behavior

### Priority C: Seed Subsystem Status/Usage Titles

1. `DDICT_USAGE_TEXT`
2. `DDICT_STATUS_TITLE`
3. `BBOX_USAGE_TEXT`
4. `MAINT_USAGE_TEXT`
5. `BUILDLMDB_USAGE_TEXT`
6. `HELP_USAGE_TEXT`
7. `MANUAL_CATALOG_STATUS_TITLE`

Reason:

- these are important, but less foundational than the general runtime shell surfaces
- some are developer/operator lanes rather than broad-user surfaces

## Practical Next Actions

1. Update the schema expectation note from `12/60` to `14/70`.
2. Seed Priority A rows into active messaging DBF for `en-US`, `es`, `fr`, `de`, and `it`.
3. Seed Priority B rows after Priority A proves cleanly.
4. Keep compiled fallback in place; do not block behavior on DBF parity.
5. Continue replacing hard-coded `cout` text with symbol-based message lookup, but do it lane-by-lane.

## Bottom Line

The architecture is now good enough to continue systematically.

The real bottleneck is no longer message lookup plumbing. It is promotion discipline:

- decide which symbols belong in the active DBF
- seed them consistently across target locales
- keep schema expectations and runtime counts aligned
- promote by lane instead of trying to localize the entire engine at once
