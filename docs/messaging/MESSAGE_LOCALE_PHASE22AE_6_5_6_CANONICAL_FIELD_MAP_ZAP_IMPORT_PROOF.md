# Message Locale Phase 22AE.6.5.6 -- Canonical Field-Map ZAP/IMPORT Proof

22AE.6.5.6 uses canonical Phase22AD candidate rows directly.

It generates full-state CSVs:

```text
SYSTEM_MESSAGES: 14 rows
SYSTEM_MESSAGE_TEXT: 70 rows
```

Runtime shape:

```text
USE <sandbox SYSTEM_MESSAGES>
ZAP
USE <sandbox SYSTEM_MESSAGES>
IMPORT <canonical full-state message csv>

USE <sandbox SYSTEM_MESSAGE_TEXT>
ZAP
USE <sandbox SYSTEM_MESSAGE_TEXT>
IMPORT <canonical full-state text csv>
```

No active promotion is authorized by this package.
