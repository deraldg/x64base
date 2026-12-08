<!-- CANDIDATE ONLY: report-only command-reference page; no publication authority. -->
# USER

- Catalog/topic: `DOT` / `USER`
- Status: `supported`
- Implemented/supported: `T` / `T`
- Primary/confidence: `DOTREF` / `CATALOG`

## Summary

Inspect and administer identity, authentication, roles, permissions, authorization grants, and effective session state.

## Syntax

- `USER LIST | ROLES | PERMS | WHOAMI`
- `USER CAN <permission.key> [FOR <member.key>]`
- `USER STORE`
- `USER ADD <key> [HUMAN|AI|SERVICE] [role.key]`
- `USER REQUEST <permission.key> FOR <member.key> [reason]`
- `USER REQUESTS | GRANTS`
- `USER APPROVE <id> [HOURS n] | DENY <id> | REVOKE <id>`
- `USER GRANT <permission.key> TO <member.key> [HOURS n]`
- `USER UNGRANT <permission.key> FROM <member.key>`
- `USER DELETE <member.key>`
- `USER LOGIN <member.key> [secret] | LOGOUT`
- `USER PASSWD <member.key> <secret> | TOKEN <member.key>`
- `USER AS [member.key] | ENFORCE <permission.key>`
- `USER SAVE [dir] | LOAD [dir] | VERIFY [dir]`

## Security model

- A session has an authenticated principal and an effective acting member.
- The console boots as unauthenticated `member.public`; owner powers require login.
- Owner-only mutations are authentication-gated.
- AI and service members authenticate with owner-issued, rotatable tokens.
- Permission eligibility, explicit authorization, session state, and runtime security policy are evaluated separately.
- Deny takes precedence; host-shell execution also respects `DOTTALK_ALLOW_HOST_COMMANDS`.
- A degraded identity store remains read-only.

## Persistence and proof

- Identity metadata is persisted in the identity DBF family when the store is writable.
- `USER STORE` reports boot origin, writability, and active counts.
- `USER VERIFY` performs the APH-5 save, reload, and comparison proof.
- USER mutations affect identity metadata and authorization state, not application-table records.

## Legacy boundary

`SECURITY LOGIN` is a legacy diagnostic role selector. It is not authenticated USER identity and grants no RBAC access. Use USER LOGIN, LOGOUT, and WHOAMI for effective security state.

## Provenance

- Topic key: `DOT|USER`
- Included HELP rows: `68`
- HELP reference run: `DOCFLUSH-20260722-001/help_meta_export_v5`
- Disposition run: `POSTBASELINE_SUPPORTED_COVERAGE_REPAIR`

