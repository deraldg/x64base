# Message Locale Phase 22S1.5 -- Header Standalone Escape Repair

Phase 22S1.4 repaired escaped-newline sequences embedded before source tokens,
but the build still fails at `src/help/message_catalog.hpp` line 47 with:

```text
error C2017: illegal escape sequence
```

That points to a remaining physical source line containing a standalone escaped
newline artifact such as:

```text
\n
```

Phase 22S1.5 removes standalone or leading escaped-newline artifacts from files
touched by Phase 22S1. It does not perform any catalog/runtime mutation.
