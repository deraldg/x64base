# Message Locale Phase 22AE.6.5.4 -- Sandbox Path Binding Proof

This package tests the runtime path-binding problem discovered after 6.5.3.

Facts entering 6.5.4:

```text
sandbox rebuilt DBFs are 14/70 by direct header readback
active DBFs remain 12/60
runtime USE of absolute sandbox paths with active basenames still opened 12/60
```

6.5.4 creates unique-basename copies:

```text
MSG653_MESSAGES_REBUILT.dbf
MSG653_TEXT_REBUILT.dbf
```

Then DotTalk++ opens those unique DBFs by absolute path. A green result proves:
- runtime can bind to unique sandbox DBF paths,
- 14/70 runtime readback works,
- exact candidate keys are present,
- active catalog fingerprints remain clean,
- memo payload review remains a separate gate.
