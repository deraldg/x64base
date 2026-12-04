# Message Locale Phase 22AE.6.5.9.2 -- Candidate CDX + BUILDLMDB Work-Area Proof

This repair supersedes the incomplete 6.5.9.1 proof.

Doctrine captured:

```text
CDX is the meta index container.
BUILDLMDB is the command that materializes the LMDB `.mdb` files.
After CDX ADDTAG, run BUILDLMDB before SET INDEX / SET ORDER proof.
Use SELECT 1 and SELECT 2 for the two open tables, not SELECT 0.
WORKSPACE is part of the proof because open areas are the RDBMS/join surface.
Do not use SET CDX.
Do not use SET INDEXES TO.
```

DTS shape:

```text
SETPATH DBF <candidate dbf root>
SETPATH INDEXES <candidate indexes root>
SETPATH LMDB <candidate lmdb root>

SELECT 1
USE SYSTEM_MESSAGES
CDX CREATE
CDX ADDTAG SYMBOL
CDX ADDTAG STATUS
CDX ADDTAG SRC
BUILDLMDB
SET INDEX TO SYSTEM_MESSAGES
SET ORDER TO TAG SYMBOL
TOP
COUNT

SELECT 2
USE SYSTEM_MESSAGE_TEXT
CDX CREATE
CDX ADDTAG SYMBOL
CDX ADDTAG LOCALE
CDX ADDTAG STATUS
BUILDLMDB
SET INDEX TO SYSTEM_MESSAGE_TEXT
SET ORDER TO TAG SYMBOL
TOP
COUNT

WORKSPACE
```
