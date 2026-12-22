# x64base + Snowflake integration plan (AIF-211, lane snowflake) -- V1

Status: PLANNED. Rulings SF-a..SF-i APPROVED by the owner 2026-12-19 PT (card,
"Approve all as recommended"). No code in this PR. Phase 1 is the only live
phase; Phases 2-4 are parked (section "Phases" below).

| Field | Value |
| --- | --- |
| AIF | AIF-211 (claim `coordination/aif/AIF-211.claim`, lane `snowflake-pull-pdlc`; number first claimed by Grok on its unpushed branch `grok/snowflake-pull-pdlc`) |
| Name | **Sleet** (Snowflake Link for Extract, Export and Transfer): the owner's name for the x64base-to-Snowflake interface, public and internal, 2026-12-22 PT. Commands stay `ODBC ...`; files, folders and AIF-211 keep their names. Web search only, no trademark check. Known overlap: Sleet, a small open-source tool that hosts .NET packages (github.com/emgarten/Sleet). |
| Parent project | project.x64base.odbc (Phase 1 rides AIF-205, the ODBC client) |
| owner | member.derald |
| planned_by | Grok (member.ai.grok.xai), hosted_proposal, 2026-12-19 PT |
| reviewed_by / authored_by (this doc) | Claude (member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm) |
| committer | member.derald (merge) |
| Phase 1 runbook | `SNOWFLAKE_TRIAL_RUNBOOK_V1.md` (this folder): rehearsal before the trial, then the live run; kit in `tools/odbc/snowflake/` |
| Dev queue | DQ-0227 P1a, DQ-0228 P1b, DQ-0229 P2 scoping, DQ-0230 P3/P4, DQ-0231 sqld J4 |

## Decisions already made (do not re-derive)

| # | Ruling (APPROVED 2026-12-19 PT) |
| --- | --- |
| SF-a | "Server version" = x64base_sqld over XWP, but no phase needs it before Phase 3. Phases 1-2 run from dottalkpp (ODBC client + EXPORT). |
| SF-b | Test on a Snowflake 30-day trial in the owner's name (free/personal account rule). Programmatic access token first, key-pair second, never a password. |
| SF-c | One AIF, lane under project.x64base.odbc. As landed: AIF-211, first claimed by Grok via AIFgen, landed by this PR (AIF-210 went to the planning-tools lane). |
| SF-d | Pull: NULL lands as native x64 NULL (as OC-d). Push: blank N/F -> NULL (D1), blank C -> empty string, blank D/L -> NULL; deleted rows left out of the push and removed by MERGE. |
| SF-e | No standalone prototype. Engine commands (ODBC CONNECT/QUERY/SCHEMA/IMPORT) + a check script + spec cases (ODBC_CLIENT live part, skipped with no DSN). |
| SF-f | Local-doc check done (owner review below). |
| SF-g | Phases 3 and 4 PARKED: they need an HTTP front, sqld J4 (TLS + remote bind) and the AIF-183-style security review, and SPCS compute costs money ("platinum": pros/cons talk with the owner before any work). |
| SF-h | Snowpipe Streaming is out of Phase 2. Phase 2 = batch push (EXPORT CSV/NDJSON -> PUT -> COPY INTO -> MERGE). Streaming only after a separate change-capture scoping, if ever. |
| SF-i | Grok drafts the Phase 2 write-back scoping (no code, no deadline, hosted_proposal); Claude does Phase 1 on Grimwood. |

## Phases (Grok's plan, as ruled)

| Phase | Direction | As ruled | Dev queue |
| --- | --- | --- | --- |
| 1 | Snowflake -> x64base, pull/cache | LIVE. Snowflake ODBC driver + existing ODBC client; fix type gaps G1/G2 | DQ-0227, DQ-0228 |
| 2 | x64base -> Snowflake, push/sync | PARKED until Phase 1 is done; scoping doc first (ODBC client write-back, section 6 of the client doc) | DQ-0229 |
| 3 | x64base_sqld in Snowpark Container Services | PARKED (SF-g) | DQ-0230 |
| 4 | Snowflake calls x64base live (external access) | PARKED (SF-g) | DQ-0230 |

Grok's cross-phase contract is kept as the Phase 2 design input: exact numerics
never through double, RECNO64 above 2^53 as text, secrets never in tree/logs,
read-only by default, network gates, MOODLE-style snapshot pulls, oracle
comparison. Its SDLC/PDLC rule table restated tree documents; read those at
their source (`labtalk/ai_portal/AI_TIER1_SEED_V1.md`, AI_PORTAL.md,
DOTTALKPP_SDLC_CHARTER_v0.md) rather than a copy here.

Phase 1 exit: runtime_observed ODBC IMPORT of a representative slice (TPC-H
from Snowflake's shared SNOWFLAKE_SAMPLE_DATA, compared with the house TPC-H
bundle at the same scale) with parity on counts and values; type map frozen
for Phase 2.

## Owner review (Claude, checked against development 55258bccd)

Grok wrote the plan from the public site and development at 7fe37441e while
Grimwood was offline. This review checks it against the local tree.

### 1. Headline

Phase 1 is already mostly built. dottalkpp is an ODBC client (AIF-205, C0/C1 +
catalog, PRs 285/328/334, Grimwood PASS 2026-12-16): `ODBC CONNECT`, `ODBC QUERY`,
`ODBC SCHEMA` (schema_json_v1), `ODBC IMPORT ... TO` (= SCHEMA + DDL SEED ODBC
through the IMPORTSQL gate path), `CONNECT ... SAVE` with SYSODBCSRC/SYSODBCIMP,
secrets in Windows Credential Manager, host + network gates, read-only enforced
twice. Snowflake ships its own ODBC driver (Windows and Linux), and that driver
already does key-pair JWT, OAuth and programmatic access tokens. So Phase 1 is
"point the existing ODBC client at Snowflake, prove it, fix the type gaps", not
a new SQL API v2 + JWT + pydottalk prototype. That is the dogfood road and it
skips writing our own JWT signer (the tree has no RSA/RS256 code today).

### 2. What the plan gets right

- Order and gates: read-only pull first, push second, hosted/federated last,
  each behind runtime proof. Phase 3/4 behind a security review (J-g, J-h,
  AIF-183 note). Correct.
- sqld facts: x64base_sqld alpha 1.a (1.0.0), 127.0.0.1:8766, read_only default,
  Linux build, loopback only until J4, TLS before non-loopback. Correct
  (docs/contracts/X64BASE_SQLD_SERVER_V1.md sections 1, 6.2, 9a, 9g).
- Numbers never through double; NUMBER(p,s) <-> N at declared scale (matches
  the 2026-12-08 numeric fix). RECNO64 above 2^53 caution. Correct.
- Secrets never in repo/logs; read-only first; network gates; snapshot
  semantics like MOODLE PULL; oracle comparison. Correct and house-shaped.
- Risks listed (Blank/NULL, precision, credential leak, VARIANT truncation,
  duplicate rows on rerun, deleted rows reappearing). Good list.
- DQ-0050 (Cascade index upkeep skipping short CDX tag names) named as a risk.
  Still a real open item.

### 3. Stale or wrong

| Plan says | Tree says |
| --- | --- |
| Baseline 7fe37441e | development is 55258bccd: record locks R1+R2 merged since (PRs 579-583). |
| Grimwood offline, local docs unchecked | Checked now (this review). |
| sqld is read-only, plaintext, XWP 1.4 | Read-only is the default, but writes by primary key exist since J5 (XWP 1.2, per-db `read_write`, `data.sql.write`), XWP 1.3 returns minted keys, 1.4 adds index/FK META kinds; statement timeout + CANCEL (57014) built. |
| Phase 1 spike: SQL API v2 + JWT + pydottalk writing a DBF | Use the ODBC client (section 1). pydottalk is the wrong landing path anyway: no block read, `set_field` cannot write memo text; Derald's "block reading" rule (2026-12-15) points at engine IMPORTSQL / DDL SEED, which ODBC IMPORT already uses. |
| "Decide Blank-to-NULL mapping" as open | Largely ruled: ODBC client lands source NULL as native x64 NULL, never blank, and declares the field nullable (OC-d, R1-R5); our driver sends blank N/F as SQL NULL, blank D/L unchanged (D1, 0.3.2). Only the push direction for C/D/L blanks is still open. |
| VARIANT -> memo JSON text | Already falls out: Snowflake ODBC reports VARIANT/OBJECT/ARRAY as long VARCHAR, which the client lands as M (UTF-8). Needs a proof, not a design. |
| Phase 2 "CSV or Parquet export" | CSV and NDJSON export exist (`EXPORT ... CSV MEMO TEXT`, `EXPORT JSON|NDJSON`, tools/xfmt equivalence rules, AIF-206). Parquet does not exist; it is columnar lane step C4, not scheduled. Snowflake COPY INTO takes CSV and NDJSON, so Parquet is not needed. |
| Phase 2 "Snowpipe Streaming from x64base_sqld" | sqld has no change feed and the house has no CDC (the ETL charter says so on purpose). Table-buffer journals (.tbj/.tbj2..64) are transient. Streaming needs its own change-capture design first; that is a new engine-adjacent lane, not a Phase 2 detail. |
| Phase 3: Snowflake SQL calls sqld "as a service" | SPCS service functions call an HTTP endpoint. XWP is a binary TCP protocol, so a service function cannot call sqld as is; an HTTP(S) front is needed (the same question as Phase 4). |
| "DEV-47 updated by maintainer" | dev-47 is the manual page docs/manuals/developer/dev/dev-47-sqld-and-xwp.md, fine; but there is no dev-queue row for J4 at all yet. Phase 3/4 wait on a lane that does not exist. |
| Snowflake auth includes password as an option to avoid | Snowflake is blocking single-factor password sign-ins (rollout through 2025-2026). Key-pair or PAT is required anyway, so the rule is enforced by Snowflake too. |

### 4. Missing prior art

1. ODBC client lane AIF-205 (above). Doc: docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md sections 4-6, 14-16.
2. ODBC client write-back: section 6 already says "Writing back gets its own scoping doc later". Phase 2 push is that doc.
3. Data-formats lane AIF-206: EXPORT CSV/JSON/NDJSON/SQLite, DDL SEED with source_sha256/load.json provenance, tools/xfmt equivalence rules (the Phase 2 "parity" oracle).
4. DDL schema_json_v1 + `ODBC SCHEMA`: the Phase 1 "type-mapping table" is the client's map (OC-d) plus a Snowflake column.
5. http_client (src/cli/net, PR 108) and the CANVAS OAuth2 code (canvas_oauth.cpp) if we ever need the SQL API instead of ODBC.
6. Record locks R1-R2 (DOTTALK_ROW_WRITE_LOCKS, default not yet decided; R3 pending): matters if a push reads tables that apps are writing.
7. Columnar C4 Parquet (white paper) if Parquet is ever wanted.
8. Benchmark recipe book / TPC-H bundle: a ready "representative slice" for the Phase-0 measurement (TPC-H is also in Snowflake's shared SNOWFLAKE_SAMPLE_DATA, so the same data exists on both sides: a free oracle).

### 5. Real gaps to fill (named, small)

- G1 NUMBER(38,0): Snowflake's default integer type is NUMBER(38,0); the client
  refuses DECIMAL wider than N's maximum. Fix options: the driver's
  `ODBC_TREAT_DECIMAL_AS_INT` setting (reports it as BIGINT -> N(20,0)), a
  CAST in the query, or a client rule "DECIMAL(p,0) with p > 20 -> N(20,0),
  refuse on a value that does not fit". Recommend the client rule (gold: no
  reliance on a driver flag, overflow still refused at the write gate).
  Changed 2026-12-22 PT (owner yes): land it as N(p,0), up to N(38,0), so no
  value is refused. N(38,0) stores and compares 38 digits exactly; SUM is exact
  to about 16. The cost is 18 more bytes a row for each such column.
- G2 TIMESTAMP_TZ/LTZ: the client stores T as whole seconds UTC (OC-f). The
  offset and fractions are lost. Recommend: TZ lands as T (UTC) plus a C
  companion holding the original text when the schema asks; default T only.
- G3 Key-pair secret: `CRED SET` stores a password. For key-pair the driver needs
  a private-key file path + passphrase; for PAT the token goes in the password
  slot. Recommend PAT first (fits CRED SET as is), key-pair as step two.
- G4 Network gate: Snowflake is non-local, so `DOTTALK_ALLOW_NETWORK=1` is
  needed. Already designed; just a proof.

### 6. Proposed answers to the plan's open decisions

| # | Decision | Recommendation |
| --- | --- | --- |
| SF-a | Does "server version" mean x64base_sqld over XWP? | Yes, but no Snowflake phase needs it until Phase 3. Phase 1 and 2 run from dottalkpp (ODBC client + EXPORT). |
| SF-b | Account and auth | Snowflake 30-day trial in Derald's name; PAT first, key-pair second; never password (Snowflake blocks it anyway). |
| SF-c | AIF number and parent | One intake row (proposed AIF-210; landed as AIF-211, see the table at the top), lane `snowflake` under project.x64base.odbc, since Phase 1 rides AIF-205. |
| SF-d | Blank/NULL and soft deletes | Pull: as ruled (NULL -> native NULL, OC-d). Push: blank N/F -> NULL (D1), blank C -> empty string, blank D/L -> NULL; deleted rows left out of the push, MERGE then deletes them (one rule, tested twice). |
| SF-e | Where the Phase 1 prototype lives | No prototype: engine commands + a check script and a spec (REGRESSION RUN ODBC_CLIENT extended with a Snowflake live part, skipped when no DSN). |
| SF-f | Local doc check | Done by this review. |
| SF-g (new) | Phase 3/4 | Park both. They need an HTTP front, J4 TLS + remote bind, and the AIF-183 security review; SPCS compute costs money. By Derald's rule this is "platinum": hold a pros/cons talk before any work. |
| SF-h (new) | Snowpipe Streaming | Out of Phase 2. Phase 2 = batch push (EXPORT CSV/NDJSON -> PUT -> COPY INTO -> MERGE). Streaming only after a separate CDC scoping, if ever. |
| SF-i (new) | Grok's role | Grok writes the Phase 2 write-back scoping draft (no code, no deadline, hosted_proposal); Claude does Phase 1 (needs Grimwood). |

### 7. How to file it

- AIF intake row + claim (AIF-211, this PR), lane doc
  docs/maintenance/lanes/snowflake/SNOWFLAKE_INTEGRATION_PLAN_V1.md = Grok's plan
  ASCII-normalized, with this review as section "Owner review" and
  planned_by Grok / reviewed_by Claude.
- Dev-queue rows, one PR-sized step each (DQ-b):
  - SF-P1a Snowflake ODBC driver on Grimwood + trial + PAT; live ODBC QUERY/IMPORT of TPC-H SF1 slice vs local TPC-H (proof only).
  - SF-P1b client type gaps G1 (NUMBER(38,0)) and G2 (TIMESTAMP_TZ) + spec cases.
  - SF-P2 write-back scoping doc (Grok draft, parked until P1 done).
  - SF-P3/P4 one parked row, NEEDS_RULING yes, depends on a new J4 row.
- Plus a new parked DQ row for sqld J4 (TLS + remote bind + security review),
  which nothing tracks today.

### Sources

- Snowflake: ODBC parameters https://docs.snowflake.com/en/developer-guide/odbc/odbc-parameters ;
  password deprecation https://docs.snowflake.com/en/user-guide/security-mfa-rollout ;
  Snowpipe Streaming high-performance REST API https://docs.snowflake.com/en/user-guide/snowpipe-streaming/snowpipe-streaming-high-performance-rest-api
- Tree (read-only, 55258bccd): docs/contracts/X64BASE_SQLD_SERVER_V1.md;
  docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md; coordination/DEV_QUEUE.csv;
  docs/maintenance/lanes/data_formats/DATA_FORMAT_SUPPORT_SCOPING_V1.md;
  docs/maintenance/lanes/columnar_storage/X64BASE_COLUMNAR_STORAGE_WHITE_PAPER_V1.md;
  docs/maintenance/ETL_SUBJECT_LANE_CHARTER_V1.md; src/cli/net/http_client.hpp.
