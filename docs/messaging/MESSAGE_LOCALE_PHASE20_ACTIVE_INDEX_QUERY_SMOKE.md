# Message Locale Phase 20 -- Active CDX Attach/Order Smoke

This phase corrects the interpretation of Phase 19's caveat.

After creating or promoting a CDX, DotTalk++ still requires:

```text
USE <tablename>
SET INDEX TO <tablename>
SET ORDER TO <tagname>
```

So Phase 19's `Index file: (none)` under natural order was expected. Phase 20
stages a read-only script that explicitly attaches the promoted active CDX files
and sets known tags.

## Scope

Proves:

- active `SYSTEM_MESSAGES.cdx` can be attached
- active `SYSTEM_MESSAGE_TEXT.cdx` can be attached
- tags `MSGID`, `SYMBOL`, `MSGLOCALE`, and `SYMBOLLOC` can be selected

Does not mutate:

- active DBF
- active CDX
- active LMDB
- HELP DATA
- CMDHELPCHK
- source code
