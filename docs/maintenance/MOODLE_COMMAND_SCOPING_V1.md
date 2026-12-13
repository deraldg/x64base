# MOODLE Command Scoping V1

    status            : building (rulings M-a..M-l approved 2026-12-12 PT; lane AIF-197)
    date (PT)         : 2026-12-09
    owner             : member.derald
    author            : member.ai.claude (thread "Design a MOODLE command on WEB")
    lane              : LabTalk LMS lane (labtalk/lms) -> first live adapter
    project           : project.x64base.runtime (command) + project.labtalk.campus (LMS lane)
    sibling design    : M365 command (thread "Design the M365 command on WEB"); shares src/cli/net/http_client
    owner ruling      : 2026-12-09 "Read-only first, writes later" (decision card)
    evidence          : source-read on Grimwood at 7b0817911; Moodle docs read 2026-12-09

## 1. What this is

A new DotTalk++ command family, `MOODLE`, that talks to a Moodle site through
Moodle's Web Services REST protocol and lands what it reads as x64 tables.
Phase 1 reads only. Writes are designed here (section 9) but need a separate
owner OK and a sandbox site before any code.

Moodle LMS is free and open source (GPL v3), so it fits the house rule that
every tool in the teaching path is free for students. A student can stand up
their own Moodle (section 8) and reproduce every proof.

## 2. Prior art (measured, not from memory)

| Piece | Where | State |
| --- | --- | --- |
| LMS lane README | `labtalk/lms/README.md` | reserved / local-only; Moodle = candidate provider |
| LMS registry | `labtalk/registries/lms.yaml` | `lms.moodle.transport` status `future`, `live_delivery: false` |
| Message envelope | `labtalk/lms/contracts/lms_message_v1.schema.json` | `labtalk.lms.message.v1` |
| Pipe + outbox | `src/labtalk/lms/pipe.py` | `FileOutbox` (atomic JSON), `LmsTransport` protocol, `ReservedTransport` refuses to send |
| CLI | `src/labtalk/lms/cli.py` | status / list / enqueue |
| Proof | `labtalk/proofs/runs/20260710_180641_lms_pipe_status.txt` | local status only |
| Site page | x64base-site `content/docs/labtalk/lms-integration-lane.mdx` | lists 7 gates before live delivery |
| Copilot LMS package | `docs/maintenance/external_ai_intake/specialty_lms_ecosystem_2026-08-09/` | accepted as prior art, rejected as description |

**Decision built into this design:** MOODLE is the adapter that lane was
reserved for, not a second Moodle path. Reads go direct (they change nothing
on the provider). Writes, when they come, go through the existing outbox and
`LmsTransport` contract, and a message is "delivered" only with a provider
receipt, exactly as the lane already promises. The site page's 7 gates are
adopted as the write-phase gates (section 9).

## 3. What WEB gives us today (measured in `src/cli/cmd_web.cpp`)

- `http_request_bytes()` is WinHTTP only. On Linux/WSL, GET/HEAD/FETCH print
  "not implemented on this platform". (Matters for the mainframe lane, AIF-186.)
- Methods GET and HEAD only. No request headers, no request body, so no POST.
- Any status >= 400 becomes a bare `HTTP error N`; the response body (where
  servers explain the error) is dropped.
- **WEB never calls `cli::security::authorize_external_process`.** SMTP, SFTP
  and NET do. So `WEB GET` runs with `DOTTALK_ALLOW_NETWORK` unset. This is a
  gap in its own right (finding F1 below).
- `nlohmann-json` is already a vcpkg dependency (used by cmd_ddl, schema_loader).
- No DPAPI (`CryptProtectData`) use anywhere in `src` yet.

## 4. Shared HTTP helper (agreed with the M365 thread)

Names fixed so both designs match:

- File `src/cli/net/http_client.{hpp,cpp}`, namespace `cli::net`.
- `bool http_request(const HttpRequest&, HttpResponse&, std::string& err)`
- `HttpRequest{method, url, headers, body, content_type, timeout_ms}`
- `HttpResponse{status, content_type, body}` (body kept for 4xx/5xx too).
- Never prints or logs the `Authorization` header; redacts `token=`,
  `access_token=`, `wstoken=`, `password=` values in any error or echo text.
- The gate is in the calling command, not the helper (same as SMTP/NET):
  identity `agent_permitted(...)` then `authorize_external_process(...)`.
- WEB adopts the helper, which closes F1.
- Windows: WinHTTP. Linux: a libcurl or plain-socket+OpenSSL backend is a
  follow-up; until then MOODLE on Linux prints the same honest
  "not implemented on this platform".

Moodle needs: POST, `application/x-www-form-urlencoded` body, TLS, status +
body back. Nothing more.

## 5. Moodle facts the design relies on

- Endpoint: `POST https://<site>/webservice/rest/server.php` with form fields
  `wstoken`, `wsfunction`, `moodlewsrestformat=json`, then the function's
  parameters. Arrays use bracket keys: `courseids[0]=2`,
  `options[ids][0]=5`.
- **Token goes in the POST body, never the URL**, so it stays out of proxy
  and server access logs.
- Errors come back as **HTTP 200** with a JSON object
  `{"exception":..., "errorcode":..., "message":...}`. The client must check
  for that shape, not just the status code. (`invalidtoken`,
  `accessexception`, `servicenotavailable` are the common ones.)
- Token sources (any one):
  1. **Security keys page** (user menu > Preferences > Security keys): shows
     the user's token for the Moodle mobile app service when mobile web
     services are on. Works with SSO sites too. Preferred.
  2. `login/token.php?service=moodle_mobile_app` with username/password.
     Does not work on SSO-only sites. Never offered as the default (it would
     mean typing a password into DotTalk++).
  3. Admin-issued token for a custom external service (own sandbox only).
- Mobile web services are on by default on HTTPS sites, and the
  `moodle_mobile_app` service already includes every read function in
  section 6. So a student on a normal school site usually needs no admin
  help. **But many schools turn web services or the mobile service off.**
  Then MOODLE cannot work against that site, and the honest answer is the
  local sandbox (section 8). MOODLE STATUS/PROBE must say this plainly.
- Moodle 5.3 docs describe a new, separate REST API (personal access tokens
  with scopes, OpenAPI). It covers only a few areas so far. Not used in phase
  1; recorded as a later option (ruling M-j).

## 6. Phase 1 functions (read-only, all in `moodle_mobile_app`)

| MOODLE verb | wsfunction | Lands as |
| --- | --- | --- |
| PROBE / WHOAMI | `core_webservice_get_site_info` | MDLSITE (1 row: site name, release, user id, user name, function list size) |
| COURSES | `core_enrol_get_users_courses` (userid from site info) | MDLCOURSE |
| CONTENTS `<courseid>` | `core_course_get_contents` | MDLSECTION + MDLMODULE |
| ASSIGNMENTS [`<courseid>`] | `mod_assign_get_assignments` | MDLASSIGN |
| SUBMISSION `<assignid>` | `mod_assign_get_submission_status` | MDLSUBMIT |
| GRADES [`<courseid>`] | `gradereport_user_get_grade_items` | MDLGRADE |
| CALENDAR [DAYS n] | `core_calendar_get_action_events_by_timesort` | MDLEVENT |
| CALL `<wsfunction>` [k=v ...] | any function the token allows whose name has `_get_` or `_search_` (phase 1); `*_view_*` is refused because it logs a view event on the site | raw JSON to screen or `TO <file>` |

`PULL` = PROBE + COURSES + ASSIGNMENTS + GRADES + CALENDAR in one go, the
"update" Derald asked for.

Each function's name and its x64 table are listed in a small registry
(`labtalk/registries/lms.yaml`, new `moodle_functions:` block), so the
allow-list is data, auditable, and the site matrix can read it.

## 7. Where results land

- x64 tables in a per-site folder:
  `<DATA>/lms/moodle/<site-slug>/MDLCOURSE.dbf ...` (site-slug from the host
  name), so two sites never mix.
- Every row carries `SITE` (slug), `PULLED_AT` (UTC timestamp), and the
  Moodle id. Timestamps from Moodle (Unix seconds) land as DateTime.
- PULL replaces each table whole (snapshot semantics). Keeping history is a
  later option (MDL*_HIST append) ruling M-f.
- These tables hold the user's own grades. They live under DATA, which is
  already outside git for user data; the design adds `lms/` to the data
  ignore rules and the nightly backup's exclude check so grades never reach
  a commit or Dropbox unencrypted (ruling M-g).
- Implementation: JSON via nlohmann-json, rows written through the same
  engine path IMPORT uses, so NULL / numeric / date rules already ruled apply.

## 8. Test site (free, local)

Official `moodlehq/moodle-docker` (GPL) under WSL Ubuntu on Grimwood, seeded
with a fake course, two fake students, one assignment and grades (Moodle's
own `admin/tool/generator` makes test courses). No real student data, ever,
in tests. A MOODLE regression spec (`MOODLERO`) runs only with
`DOTTALK_MOODLE_TEST_SITE` set, the same opt-in pattern as the ODBC
regression. This sandbox is also gate 1 for writes.

## 9. Writes (later; designed, not built)

Owner pick 2026-12-09: writes later. Candidate first write is
`core_calendar_create_calendar_events` (own user events only, harmless), then
`mod_assign_save_submission` (own submission). Grading others is out of
scope unless a teacher role ever needs it.

Path: `MOODLE QUEUE ...` writes a `labtalk.lms.message.v1` envelope to the
existing outbox; `MOODLE SEND` drains it through a new `MoodleTransport`
implementing `LmsTransport.send()`, which returns the Moodle response as the
receipt. Only a receipt moves a message to `lms/queue/sent/`. Before any of
that, the 7 site-page gates apply as written.

## 10. Usage contract (proposed, `@dottalk.usage v1`)

```
// @dottalk.usage v1
// owner: DOT|MOODLE
// command: MOODLE
// category: network
// status: proposed
// noargs: usage
// effect: network-and-table
// mutates: x64-tables-under-DATA/lms (PULL and table verbs only)
// usage-access: MOODLE USAGE
// summary:
//   Read your own Moodle courses, assignments, grades and calendar through
//   Moodle Web Services and land them as x64 tables. Read-only in phase 1.
//
// usage:
//   MOODLE USAGE
//   MOODLE STATUS
//   MOODLE SITE <url>
//   MOODLE TOKEN SET
//   MOODLE TOKEN CLEAR
//   MOODLE PROBE
//   MOODLE COURSES
//   MOODLE CONTENTS <courseid>
//   MOODLE ASSIGNMENTS [<courseid>]
//   MOODLE SUBMISSION <assignid>
//   MOODLE GRADES [<courseid>]
//   MOODLE CALENDAR [DAYS <n>]
//   MOODLE PULL
//   MOODLE CALL <wsfunction> [<name>=<value> ...] [TO <file>]
//   MOODLE OUTBOX
//
// examples:
//   MOODLE SITE https://moodle.example.edu
//   MOODLE TOKEN SET
//   MOODLE PROBE
//   MOODLE PULL
//   USE MDLGRADE
//   MOODLE CALL core_course_get_contents courseid=12 TO tmp\c12.json
//
// notes:
//   MOODLE USAGE and MOODLE STATUS make no network request and never print the token.
//   MOODLE TOKEN SET reads the token with a no-echo prompt (same prompt as USER login).
//   Get the token from Moodle: user menu > Preferences > Security keys.
//   The token is stored DPAPI-encrypted under %LOCALAPPDATA%\x64base\moodle\.
//   Only HTTPS sites are accepted, except plain http on a loopback host (the local sandbox).
//   If the site has web services or the mobile service turned off, PROBE says so;
//   use a local moodle-docker sandbox instead.
//   CALL refuses function names that are not read-only (get/search) in phase 1.
//   MOODLE OUTBOX shows the existing LabTalk LMS outbox status (local only).
//   Needs DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1.
//
// risk:
//   network_access: PROBE COURSES CONTENTS ASSIGNMENTS SUBMISSION GRADES CALENDAR PULL CALL
//   writes_filesystem: TOKEN SET, PULL and table verbs (DATA/lms), CALL ... TO
//   mutates_table_data: yes (own MDL* tables only)
//   mutates_remote: no (phase 1)
//   personal_data: yes (own grades; stays under DATA/lms, never committed)
//
// related:
//   WEB
//   SMTP
//   M365
```

`STATUS` prints: site URL, token present yes/no (never the value), token file
path, gates (host/network env, identity), last PULL time per table, outbox
count from the LMS lane.

## 11. Gates

1. Identity: `agent_permitted("host.shell")` (owner exempt; ai_partner denied),
   same as NET. AI members can run USAGE/STATUS/OUTBOX only. (ruling M-c)
2. `authorize_external_process("MOODLE", true)` -> `DOTTALK_ALLOW_HOST_COMMANDS=1`
   and `DOTTALK_ALLOW_NETWORK=1`.
3. HTTPS only; certificate errors are fatal (no "ignore cert" switch).
   One exception (owner "go" 2026-12-11 PT): plain `http://` is accepted
   when the host is loopback (`localhost`, `127.0.0.1`, `::1`), because the
   local sandbox (section 8, `labtalk/lti/sandbox`) serves
   `http://localhost:8000` and never leaves the machine. Any other http URL
   is refused.
4. Function allow-list from the registry; CALL limited to read names.
5. selfdoc event per network call: verb, wsfunction, site slug, HTTP status,
   row count. Never the token, never row contents.

## 12. Token storage

- `%LOCALAPPDATA%\x64base\moodle\<site-slug>.token`, DPAPI
  `CryptProtectData` (current-user scope). Linux fallback
  `$HOME/.local/share/x64base/moodle/`, file mode 0600 (no DPAPI there;
  documented as weaker). Same folder logic as `bbs_token_dir()`.
- Why encrypted when BBS tokens are not: a Moodle web-service token usually
  has no expiry and acts as the student on the school site.
- Never in the repo, the DATA tree, transcripts, selfdoc, or the backup set.
  The nightly backup already excludes tokens; add the `moodle` folder to its
  exclude test.

## 13. Findings from this scoping (co-development record)

- **F1** WEB GET/HEAD/FETCH skip the network gate (`authorize_external_process`
  never called). Fix rides on the shared helper. Severity: medium (policy hole).
- **F2** WEB drops the HTTP error body, so a server's explanation is lost.
- **F3** WEB is Windows-only for network verbs; the mainframe/Linux lane
  inherits that gap.
- (The WEB usage "Notes printed twice" bug is logged by the M365 thread.)

## 14. Rulings to decide (recommendations in brackets)

- **M-a** MOODLE as the live adapter of the existing LMS lane, not a separate
  path. [Adopt]
- **M-b** Token source: Security keys page + no-echo paste; `login/token.php`
  with password not offered. [Adopt]
- **M-c** AI members limited to USAGE/STATUS/OUTBOX; network verbs owner/human
  only. [Adopt]
- **M-d** Results as x64 tables per site folder under DATA/lms. [Adopt]
- **M-e** Table names MDL* (MDLSITE, MDLCOURSE, MDLSECTION, MDLMODULE,
  MDLASSIGN, MDLSUBMIT, MDLGRADE, MDLEVENT). [Adopt]
- **M-f** PULL = snapshot replace; history tables later. [Adopt]
- **M-g** DATA/lms ignored by git and excluded from Dropbox backup. [Adopt]
- **M-h** DPAPI-encrypted token file. [Adopt]
- **M-i** CALL passthrough limited to get/search names in phase 1. [Adopt]
- **M-j** Moodle 5.3 new REST API (scoped personal tokens): watch, not phase 1.
  [Later]
- **M-k** Sandbox = moodle-docker in WSL; spec MOODLERO opt-in. [Adopt]
  Built: `labtalk/lti/sandbox` (AIF-194 L0), and `moodle_sandbox.sh ws-token`
  sets up the read-only service `x64base_readonly` for `lti_student1`. The
  LabTalk read-only probe `src/labtalk/lms/moodle_probe.py` is the first
  client and the reference for the C++ command's function list and error
  handling. The sandbox is listed on the campus spine
  (`labtalk/registries/campus_services.yaml`).
- **M-l** Lane number: register as a new AIF when coded (claim file needed).
  [At code time]

## 15. Build order once OK'd

1. `cli::net::http_client` + WEB moves onto it (fixes F1, F2). Shared with M365;
   whichever lane codes first builds it.
2. MOODLE USAGE/STATUS/SITE/TOKEN (no network).
3. PROBE against the sandbox; then COURSES, ASSIGNMENTS, GRADES, CALENDAR,
   CONTENTS, SUBMISSION; then PULL and CALL.
4. Spec MOODLERO, registry block, user-manual page, site LMS page update
   ("reserved" -> "read adapter live; writes reserved").
5. Writes: separate scoping pass against section 9 and the 7 gates.

## 16. Build status (AIF-197, 2026-12-12 PT)

Owner "go" 2026-12-12 6:57 PM PT approved M-a..M-l as recommended.

- **S0 (PR 108):** `src/cli/net/http_client.{hpp,cpp}`; WEB GET/HEAD/FETCH
  moved onto it and gated (findings F1, F2 closed; F3 closed where libcurl
  is present). ctest `dottalkpp_http_client_test`.
- **S1 (this slice):** `src/cli/cmd_moodle.cpp` with every phase 1 verb in
  section 6 plus SITE, TOKEN SET/CLEAR, STATUS, OUTBOX.
  - Table shapes are schema_json_v1 files in `dottalkpp/data/schemas/moodle/`.
    PULL and the read verbs create the tables through `xbase::dbf_create`
    (X64) and write rows with the fenced append.
  - `labtalk/registries/lms.yaml` block `moodle_functions:` must match the
    compiled list. `labtalk/lms/tests/test_moodle_registry.py` checks that.
  - Token handling as section 12. One decision made while building: a
    plain-text token file (what `moodle_sandbox.sh ws-token` writes) is
    accepted only for a loopback site on Windows. A real site needs
    MOODLE TOKEN SET (DPAPI). TOKEN SET refuses a token typed on the command
    line and refuses to run without a console.
  - `/dottalkpp/data/lms/` is gitignored. The backup scripts exclude
    `data/lms` and `%LOCALAPPDATA%\x64base\moodle` (ruling M-g).
  - The sandbox read-only service gains `mod_assign_get_submission_status`.
- **Proven** in the cloud container against the moodle-docker sandbox
  (Moodle 5.3.2+). Proof file:
  `labtalk/proofs/runs/20261212_moodle_command_readonly_cloud.txt`.
- **Spec MOODLERO** (2026-12-12 PT): `REGRESSION RUN MOODLERO`, explicit-run,
  validator `MoodleReadOnlyV1`, script
  `dottalkpp/data/scripts/moodlero_regression.dts`. UNMEASURED (script not
  run) without `DOTTALK_MOODLE_TEST_SITE`, in a build without MOODLE, with the
  network switches off, or for a member that may not use the network verbs.
  The runner sets `X64BASE_MOODLE_SITE` (new: a per-process site override that
  writes nothing, so the operator's saved site is untouched), deletes the old
  MDL* tables and prints a sentinel, and points the DBF slot at the table
  directory. Graded: three no-network refusals, PROBE, PULL 5 of 5, and eleven
  markers read from the tables. Proof:
  `labtalk/proofs/runs/20261212_moodlero_regression_cloud.txt`.
- **Finding while writing it:** the `$` (contains) operator is not built.
  `? "ab" $ "xabx"` fails scalar evaluation and `LOCATE FOR "Lab 1" $ NAME`
  reads false on a matching row. The spec uses `AT()` instead.
- **Still open:** the manual page and the site page, at the next site review.
  The MSVC build is the owner's check.

## References

- Moodle web service client (REST endpoint, token.php):
  https://docs.moodle.org/dev/Creating_a_web_service_client
- Mobile web services (on by default for HTTPS):
  https://docs.moodle.org/500/en/Mobile_web_services
- Moodle 5.3 REST API tokens (new API): https://docs.moodle.org/503/en/REST_API_tokens
- Security keys: https://docs.moodle.org/503/en/Security_keys
- External services framework: https://moodledev.io/docs/5.0/apis/subsystems/external
