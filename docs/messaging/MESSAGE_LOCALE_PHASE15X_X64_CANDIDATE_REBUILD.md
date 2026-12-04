# Message Locale Phase 15X -- x64 Candidate Table Rebuild

Phase 15X.1 corrects the earlier candidate substrate and repairs Phase 15X to use an X64 memo-backed TEXT field.

The prior inactive candidate DBFs were Python-created v32+memo files. This phase
rebuilds the two messaging candidate tables through DotTalk++ using:

```text
CREATE X64 ...
```

The runtime evidence for `CREATE X64` is that DotTalk++ creates `[X64]` tables
and later opens them as `v64`.

## Compound-key policy

Compound CDX keys are not supported yet. The workaround is to precompute
compound lookup values into single fields, then index those fields.

Phase 15X adds:

```text
MSGLOCALE = zero-padded MSGID + "|" + LOCALE
SYMBOLLOC = SYMBOL + "|" + LOCALE
```

to `SYSTEM_MESSAGE_TEXT`.

## Memo policy

This repair uses `TEXT M` because `CREATE X64` supports memo fields and auto-attaches
memo storage after opening. That is the correct substrate for localized message
text and future longer instructions/lessons.

## Runtime scripts

After prepare, run:

```text
DO D:\code\ccode\docs\messaging\candidates\phase15x_x64_candidate_rebuild\scripts\MESSAGE_CATALOG_PHASE15X_CREATE_X64_CANDIDATES
DO D:\code\ccode\docs\messaging\candidates\phase15x_x64_candidate_rebuild\scripts\MESSAGE_CATALOG_PHASE15X_CREATE_X64_CDX_TAGS
QUIT
```

Capture the relevant runtime output into:

```text
docs\messaging\runlog\MSG-015X_X64_RUNTIME_PROOF.md
```

Then run the validator and append MSG-015X if green.
