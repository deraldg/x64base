# Message Locale Phase 22AE.6.5.10 -- Guarded Active Promotion Execution Package

22AE.6.5.10 is the first active-promotion execution package in this lane.

It requires explicit authorization and prepares a DotTalk++ runtime script that uses:

```text
USE active SYSTEM_MESSAGES
ZAP
USE active SYSTEM_MESSAGES
IMPORT canonical 14-row full-state CSV

USE active SYSTEM_MESSAGE_TEXT
ZAP
USE active SYSTEM_MESSAGE_TEXT
IMPORT canonical 70-row full-state CSV
```

The generated DTS intentionally does not include QUIT. Quit manually when running
interactively.

This phase is not the final validation gate. After execution, 6.5.11 must perform
active catalog provider readback and runtime message/locale validation.
