# Message Locale Phase 22AE.6.5.8 -- Active-Basename Candidate Staging

6.5.8 is candidate-only staging.

It copies the proven native-imported 14/70 sandbox artifacts from 6.5.6.1 into
a candidate root using the active catalog basenames:

```text
SYSTEM_MESSAGES.dbf
SYSTEM_MESSAGE_TEXT.dbf
SYSTEM_MESSAGE_TEXT.dtx
```

It does not rebuild CDX, does not rebuild LMDB, and does not mutate active
messaging catalogs. It generates a read-only DotTalk++ runtime readback script
using absolute candidate DBF paths.

Next planned gate after green readback:

```text
HOLD_OR_AUTHORIZE_PHASE22AE_6_5_9_CANDIDATE_CDX_REBUILD_PACKAGE
```
