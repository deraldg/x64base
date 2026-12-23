# House catalog tables: field rules, workspace catalog, group log

Schema document for five house tables that had no field-level document until
DQ-0041 (2026-12-16 PT). The source code is the authority: each section names the
function that creates the table, and the layout below is copied from it. If the
two disagree, the code wins and this page is the thing to fix. The weekly schema
audit (PASS.SCHEMA.CHECK, `tools/passes/schema_audit.py`) checks that every
field the table has on disk is named here.

All five are x64 tables (x64base native DBF). Types: C = character, N = numeric,
M = memo (x64 DTX token, 16 characters).

## SYSRULE -- named field rules, one row per rule version

Where: `<database>/schemas/SYSRULE.dbf`, one per database (owner ruling
2026-12-08: rules are scoped per DATABASE). A nested database inherits rules
from its parent and may shadow one by name. Created by `sysrule_fields()` in
`src/cli/rule_catalog_write.cpp` (RULE IMPORT, RULE DEFINE). Lane AIF-184;
design `docs/maintenance/FIELD_RULES_PER_DATABASE_SCOPING_V1.md`.

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| RULE_ID | N | 10 | row id |
| RULE_NAME | C | 32 | the rule's name; bindings refer to it |
| REQUIRED | C | 1 | T = a value is required |
| MIN_VAL | C | 40 | lower bound, as text |
| MAX_VAL | C | 40 | upper bound, as text |
| ENUM_VALS | C | 254 | allowed values |
| PATTERN | C | 254 | pattern the value must match |
| DEF_VAL | C | 40 | default value |
| MESSAGE | C | 120 | text shown when the rule refuses a value |
| ACTIVE | C | 1 | T = current version; superseded rows are kept with F |
| VER_AT | C | 20 | when this version was written (UTC, ISO-8601 with Z) |
| BY_MEMBER | C | 48 | member who wrote it |
| DESCR | C | 120 | description |
| ORIGIN | C | 254 | provenance only: where a flattened (minidb) or copied rule came from |

## SYSRULEBIND -- table.field bindings to rules, one row per binding version

Where: `<database>/schemas/SYSRULEBIND.dbf`, beside SYSRULE. Created by
`sysrulebind_fields()` in `src/cli/rule_catalog_write.cpp` (RULE IMPORT, RULE
BIND, SET UNIQUE FIELD, COPY TO / SORT TO carrying rules). A blank override
inherits the rule's value; '-' clears it.

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| BIND_ID | N | 10 | row id |
| TABLE_NAME | C | 64 | bound table |
| FIELD_NAME | C | 32 | bound field |
| RULE_NAME | C | 32 | the SYSRULE rule it uses (blank for a flag-only binding) |
| MIN_VAL | C | 40 | override of the rule's lower bound |
| MAX_VAL | C | 40 | override of the upper bound |
| ENUM_VALS | C | 254 | override of the allowed values |
| PATTERN | C | 254 | override of the pattern |
| MESSAGE | C | 120 | override of the message |
| REQ_OVR | C | 1 | override of REQUIRED |
| UNIQUE_FLG | C | 1 | T = the field is UNIQUE (AIF-184 P4; not a value constraint) |
| ACTIVE | C | 1 | T = current version |
| VER_AT | C | 20 | when this version was written |
| BY_MEMBER | C | 48 | member who wrote it |
| DEF_VAL | C | 40 | this table's own DEFAULT; '-' means none (AIF-184 RD3, 2026-12-23). A catalog made earlier has no such column until its first DEFAULT is bound, which adds it |

## WORKSPACES -- the workspace catalog, one row per saved workspace version

Where: `dottalkpp/data/sys/WORKSPACES.dbf` (the WORKSPACES path slot). Created by
`ensure_catalog()` in `src/cli/cmd_workspace.cpp` (WORKSPACE NEW / SAVE). Lane
AIF-078; design `docs/maintenance/AIF078_DESIGN_CATALOG_SPLIT_LEDGER_AND_PAYLOAD_V1.md`
and `docs/maintenance/AIF078_D10_WORKSPACE_IDENTITY_LADDER_RULING_V1.md`. This is
the "table of databases": the SNAPSHOT memo carries a posture or a whole minidb.

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| WS_ID | N | 10 | durable unique id |
| WS_NAME | C | 32 | the human handle a workspace is loaded by |
| SCHEMA_NAME | C | 64 | schema it belongs to, e.g. "My Community College" |
| FLAVOR | C | 8 | X64 / X32 / VFP / REF |
| OS_COMPAT | C | 8 | ALL / WIN / POSIX / MAC (a claim, not a partition) |
| FMT | C | 12 | payload format: DTSCHEMA 4, MINIDB 1, BIRTH 1 |
| PAYLOAD_SHA | C | 64 | SHA-256 hex of the payload as written (since 2026-10-13) |
| SIZE_B | N | 12 | payload bytes |
| EST_HYD_B | N | 12 | estimated hydrated bytes (written for MINIDB payloads) |
| MAX_AREAS | N | 4 | work areas the posture opens |
| DEPTH | N | 2 | how deeply the payload nests below itself; 0 = leaf |
| SELF_REF | C | 1 | T = the payload references a workspace catalog |
| PREV_ID | N | 10 | WS_ID of the row this save superseded; 0 = first |
| SUPERSEDED | C | 1 | T = a later save replaced this row |
| SAVED_AT | C | 19 | when it was saved |
| AUTHOR | C | 48 | member who saved it |
| DBF_ROOT | C | 180 | table root at save time |
| IDX_ROOT | C | 180 | index root at save time |
| VERIFIED_AT | C | 19 | last re-verification (chartered; the verb is not built) |
| SNAPSHOT | M | 16 | the payload: posture, or posture plus every table and index |
| PARENT_ID | N | 10 | durable WS_ID of the containing workspace; 0 = root |
| TREE_DEPTH | N | 2 | stamped from the parent chain; derivable from PARENT_ID |

## GROUPS -- the multi-table commit group log, one row per committed group

Where: the SYS folder beside the workspace catalog
(`dottalkpp/data/sys/GROUPS.dbf`). Created by `ensure_catalog()` in
`src/cli/group_log.cpp`; lane AIF-160, design in `include/cli/group_log.hpp`.
One row is the durable decision that a multi-table transaction COMMITTED; only
committed groups are written (recovery is presumed abort, so an absent key means
"did not commit"). Deleting a row silently loses a committed transaction.

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| GRP_KEY | C | 64 | the group's key |
| DECIDED_AT | C | 19 | when the group was decided |
| MEMBERS | N | 4 | how many tables are in it |
| AUTHOR | C | 48 | member who made it |
| HOST | C | 48 | machine it was made on |

## GROUPMEM -- group members, one row per table in a group

Where: `dottalkpp/data/sys/GROUPMEM.dbf`, beside GROUPS. Created by
`ensure_members()` in `src/cli/group_log.cpp`.

| Field | Type | Width | Meaning |
| --- | --- | --- | --- |
| GRP_KEY | C | 64 | the GROUPS row it belongs to |
| MEMBER | C | 180 | the table, named by the path it was opened as (matches DBF_ROOT's width) |
