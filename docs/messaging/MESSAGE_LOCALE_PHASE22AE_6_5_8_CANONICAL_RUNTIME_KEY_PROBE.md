# Message Locale Phase 22AE.6.5.8 -- Canonical Runtime Key Probe

22AE.6.5.8 is a read-only runtime visibility probe.

It exists because 6.5.7 proved:

```text
6.5.6 full-state CSVs contain exact keys: message 2/2, text 10/10
Python/raw DBF parser did not find exact keys after import
Runtime may still see the keys correctly in v64 LIST output
```

This package writes a read-only DTS script:

```text
USE <6.5.6 sandbox SYSTEM_MESSAGES>
TOP
LIST ALL

USE <6.5.6 sandbox SYSTEM_MESSAGE_TEXT>
TOP
LIST ALL
```

Do not add SET INDEX, CDX INFO, SET ORDER, ZAP, IMPORT, REPLACE, PACK, DELETE ALL, or other exploratory commands to this proof run.
