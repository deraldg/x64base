# Message Locale Phase 17 -- Promotion-Readiness Review

Phase 17 is a review gate, not active promotion.

It accepts the x64 candidate DBF/CDX/LMDB proof as technically green and records
that active promotion is held pending a locale-spine candidate extension.

## Why promotion is held

The current candidate proves:

- `SYSTEM_MESSAGES`
- `SYSTEM_MESSAGE_TEXT`

But scalable Messaging, HELP, lessons, and manual localization should share a
locale spine. The next recommended candidate extension is:

- `SYSTEM_LOCALES`
- `SYSTEM_LOCALE_FALLBACK`

Manualgen/manuals are future consumers of this spine, not the owner of it.

## Next gate

`HOLD_OR_AUTHORIZE_PHASE18_LOCALE_SPINE_CANDIDATE_EXTENSION`
