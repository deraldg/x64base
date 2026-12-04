# DotTalk++ Message Catalog Schema v1

Status: accepted design / phase-two compiled implementation bridge.

Boundary:
- DotScript and xBase-style command verbs remain English and canonical.
- Runtime messages, HELP prose, instructions, lessons, reports, and UI/status text may be localized.
- Localized command aliases are out of scope for this phase.

## SYSTEM_MESSAGES

Stable message identity and metadata.

| Field | Meaning |
|---|---|
| MESSAGE_ID | Stable numeric or symbolic id |
| SYMBOL | Stable symbolic key, e.g. UNKNOWN_COMMAND |
| ENUM_NAME | C++ enum name, e.g. UnknownCommand |
| FACILITY | CLI, HELP, DBAREA, INDEX, MEMO, MANUALGEN, DATADICT, etc. |
| OWNER_SUBSYSTEM | GLOBAL, COMMAND:<name>, SUBSYSTEM:<name> |
| CATEGORY | ERROR, WARNING, HINT, STATUS, DEPRECATION, TRACE |
| SEVERITY | INFO, WARNING, ERROR, FATAL |
| DEFAULT_LOCALE | Usually en-US |
| STATUS | active, draft, deprecated, retired |
| HELP_TOPIC | Optional HELP linkage |
| CMDHELPCHK_RULE | Optional validation rule linkage |

## SYSTEM_MESSAGE_TEXT

Localized templates selected at presentation time.

| Field | Meaning |
|---|---|
| MESSAGE_ID | Foreign key to SYSTEM_MESSAGES |
| LOCALE | en-US, it, es, fr, de, etc. |
| TEXT_TEMPLATE | Whole-message template with named placeholders |
| TRANSLATION_STATUS | draft, machine_seed, reviewed, accepted |
| REVIEWED_BY | Optional reviewer/operator |
| REVIEW_DATE | Optional review date |
| SOURCE | manual, AI_seed, operator_patch, imported, etc. |

## Validation rules

- Every SYSTEM_MESSAGES row must have an en-US SYSTEM_MESSAGE_TEXT row.
- Message symbol keys must be unique.
- MessageId + locale rows must be unique.
- Localized templates must preserve the placeholder set from en-US.
- Locale fallback is requested locale -> base language -> en-US -> diagnostic fallback.
- Runtime code emits MessageId + variables, not finished English prose.
