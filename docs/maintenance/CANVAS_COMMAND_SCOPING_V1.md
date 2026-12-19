# CANVAS Command Scoping V1

    status            : building (rulings CV-a..CV-o approved 2026-12-12 PT; slice C0 underway)
    date (PT)         : 2026-12-12
    owner             : member.derald
    author            : member.ai.claude.cowork (thread "Scope a CANVAS command for Canvas LMS")
    lane              : AIF-198, project.x64base.runtime lane canvas_command
    sibling lanes     : AIF-197 MOODLE (the model), AIF-194 LTI 1.3 (LabTalk layer)
    owner ask         : 2026-12-12 "yes" to scoping Canvas next; "we are looking at
                        moodle blackboard campus and lti"
    owner ruling      : 2026-12-12 7:58 PM PT "yes for canvas, i don't know if i want to
                        introduce a proprietary product, but interfaces are important in
                        a campus so yes let's do it" -> CV-a..CV-o approved as recommended
    evidence          : source-read of development at c58e57fe (PR 109 merged);
                        Canvas, Instructure and Blackboard pages read 2026-12-12 PT

## 1. What this is, in plain words

A second LMS adapter beside MOODLE. `CANVAS` reads your own courses,
modules, assignments, submissions, grades and calendar from a Canvas LMS
site through the Canvas REST API, and lands them as x64 tables. It is built
the same way as MOODLE: engine CLI command, read-only first, writes later,
same gates, same token store, same table landing.

Two things are different from Moodle, and they shape most of this doc:

1. **There is no free cloud Canvas to test against any more.** Instructure
   closed Free-for-Teacher after the May 2026 security incident. Its
   replacement, Canvas Lite, has no manual API tokens. So testing runs
   against a local Canvas in Docker plus an offline fixture server
   (section 8).
2. **Canvas tokens got shorter and rarer in 2026.** Every personal token
   now needs an expiry (at most 90 days for instructors, shorter for
   students), and many schools stop students from making tokens at all.
   Canvas's own policy also says an app used by many people must use
   OAuth2, not pasted tokens. That pushes the gold standard toward OAuth2
   (section 5, ruling CV-e, the one ruling that needs a real discussion).

Layer rule (owner, 2026-12-11) holds: LMS read commands live in the engine
CLI; LTI 1.3 launches and grade passback live above at the LabTalk level
(AIF-194, `labtalk/lti`). CANVAS does no grading, no launch, no LMS identity.

## 2. Prior art (measured on development c58e57fe)

| Piece | Where | Use here |
| --- | --- | --- |
| MOODLE scoping + rulings M-a..M-l | `docs/maintenance/MOODLE_COMMAND_SCOPING_V1.md` | the template; each M ruling has a CV twin |
| MOODLE command | `src/cli/cmd_moodle.cpp` (1,112 lines) | site/slug, token store, gates, table writer, selfdoc record: the shared core (section 10) |
| Shared HTTP client | `src/cli/net/http_client.{hpp,cpp}` (PR 108) | already has any method, request headers, response headers (`header("Link")`), body on 4xx/5xx, redaction of `Authorization` and `access_token=`, 30 s timeout, WinHTTP + libcurl |
| Table shapes | `dottalkpp/data/schemas/moodle/MDL*.schema.json` | schema_json_v1 pattern for `schemas/canvas/CNV*` |
| LMS lane | `labtalk/lms`, `labtalk/registries/lms.yaml`, `src/labtalk/lms/pipe.py` | writes later go through the same outbox + `LmsTransport` |
| Campus spine | `labtalk/registries/campus_services.yaml` | the Canvas sandbox becomes a campus service entry |
| LTI scoping | `docs/maintenance/X64BASE_LTI13_TOOL_SCOPING_V1.md` | already names Canvas and Blackboard as LTI platforms |
| Copilot specialty-LMS intake | `docs/maintenance/external_ai_intake/specialty_lms_ecosystem_2026-08-09/` | "not trying to be Moodle/Canvas" posture kept |

No Canvas code or registry entry exists anywhere in the tree (grep for
`canvas` finds only GUI drawing-canvas code).

## 3. Canvas facts the design relies on (checked 2026-12-12 PT)

- **REST base:** `https://<site>/api/v1/...`, JSON. Self-hosted and
  Instructure-hosted sites use the same API.
- **Auth header:** `Authorization: Bearer <token>`. Canvas also accepts an
  `access_token=` query parameter but discourages it because it leaks into
  logs. CANVAS never sends the token in a URL.
- **Pagination:** list calls return 10 items by default; `per_page` raises
  it to an unspecified server maximum. A `Link` header carries `current`,
  `next`, `prev`, `first`, `last`; `last` may be left out when counting is
  expensive. Link URLs are absolute and opaque: follow them, do not build
  page numbers. Parse the header name case-insensitively.
- **Throttling:** a cost-based quota per user token that refills over time.
  Responses carry `X-Request-Cost` and, when throttling applies,
  `X-Rate-Limit-Remaining`. Over the limit the server answers with a
  "Rate Limit Exceeded" error (documented as 429 now; older sites answered
  403 with the same text), so both are treated as throttling. Serial
  requests are rarely throttled; parallel ones pay a pre-flight penalty.
- **Errors:** 401 for a bad or expired token, 403 for no permission,
  404 for not found or hidden, body `{"errors":[{"message":...}]}`. Unlike
  Moodle, the HTTP status is meaningful.
- **Personal (manual) tokens, 2025-2026 changes:**
  - Sept/Oct 2025: admins can block non-admins or students from creating
    tokens; every token needs a purpose; student-only tokens capped at
    120 days.
  - May 2026: after the incident, Instructure expired existing personal
    tokens and schools paused token creation (Ohio State re-enabled
    instructor tokens on 2026-08-13 with a 90-day maximum; students still
    cannot make them there).
  - As of 2026-07-30 Instructure-wide: instructor tokens expire within 90
    days, student tokens within 30 days.
  - Canvas API policy: "Applications in use by multiple users MUST use
    OAuth to obtain tokens"; asking other users to generate a token and
    paste it into your app violates the policy.
- **OAuth2:** an institution admin issues a developer key (client id +
  secret). Authorization-code flow at `login/oauth2/auth` and
  `login/oauth2/token`; access tokens last 1 hour; a refresh token gets a
  new one. Scoped developer keys can limit which endpoints a token may call.
- **Free cloud test site: gone.** Instructure permanently discontinued
  Free-for-Teacher after the May 2026 incident (final export window
  2026-09-30..10-06). Canvas Lite (canvaslite.instructure.com, from
  2026-09-30) needs a government-ID + selfie check for teachers, caps
  5 courses / 50 learners / 500 MB, and has no manual API tokens. It is not
  a usable test target.
- **canvas-lms source:** AGPL-3.0, github.com/instructure/canvas-lms, with a
  documented Docker development setup (`script/docker_dev_setup.sh`,
  site at `http://canvas.docker/`). Instructure keeps some parts closed
  (New Quizzes, Canvas Data). The docs give no RAM/disk figure; we measure
  it on the first build.

## 4. Read verbs (phase 1)

Same verb names as MOODLE wherever the meaning matches, so a student who
knows one knows both.

| CANVAS verb | Canvas endpoint (GET) | Lands as |
| --- | --- | --- |
| PROBE / WHOAMI | `/api/v1/users/self` (+ `/users/self/profile`) | CNVSITE (1 row: site, user id, name, login id when visible, token expiry if known) |
| COURSES | `/api/v1/courses?enrollment_state=active&include[]=term&include[]=total_scores` | CNVCOURSE |
| CONTENTS `<courseid>` | `/api/v1/courses/:id/modules?include[]=items` (falls back to `/modules/:mid/items` when items are left out) | CNVMODULE + CNVITEM |
| ASSIGNMENTS [`<courseid>`] | `/api/v1/courses/:id/assignments` | CNVASSIGN |
| SUBMISSION `<courseid> <assignid>` | `/api/v1/courses/:cid/assignments/:aid/submissions/self` | CNVSUBMIT |
| GRADES [`<courseid>`] | course totals from `/api/v1/users/self/enrollments` (grades object); per assignment from `/api/v1/courses/:id/students/submissions?student_ids[]=self` | CNVGRADE |
| CALENDAR [DAYS n] | `/api/v1/calendar_events` (type event and assignment, `context_codes[]` batched per the API's per-call limit, checked at build) | CNVEVENT |
| PULL | PROBE + COURSES + ASSIGNMENTS + GRADES + CALENDAR | all of the above |
| CALL `<path>` [k=v ...] [TO file] | any GET under `/api/v1/` that matches the registry allow-list | raw JSON |

Plus the no-network verbs: USAGE, STATUS, SITE `<url>`, TOKEN SET,
TOKEN CLEAR, OUTBOX.

Notes:

- SUBMISSION needs the course id (Canvas nests assignments under courses;
  Moodle does not). The only verb whose arguments differ from MOODLE.
- GRADES respects what the school hides: if final grades are hidden from
  students, Canvas returns no score and the row says so (empty, not zero).
- Every API call shows in the user's Canvas page views as that user.
  STATUS and USAGE say this plainly. Read verbs change no data, but they
  are not invisible.
- Canvas also has a GraphQL API (`/api/graphql`, POST). Not used in phase
  1; recorded as a later option (CV-i).

## 5. Authentication (the one real decision)

| Option | What the user does | Fits | Cost |
| --- | --- | --- | --- |
| A. Personal token, pasted once (no-echo TOKEN SET) | Account > Settings > New access token, with a purpose and an expiry | owner's own account, the local sandbox, a school that allows it | low; already built for MOODLE |
| B. OAuth2 with a developer key | admin issues a key; user clicks through a browser consent once; CANVAS keeps a refresh token | anyone at a school that issues the key; the only policy-clean path for many users | medium: loopback redirect listener, browser launch, refresh logic, client-secret storage |
| C. Both: A now, B as a later slice proved on the sandbox | as A, then B | covers every case honestly | A now, B later |

Recommendation: **C.** A is what one person needs today and matches Canvas's
intent for manual tokens (testing and your own scripts). B is the gold
standard for a tool other students run, and the policy line above says so
directly. We can build and prove B without any school, because on the local
sandbox we are the admin and can mint our own developer key. Until B ships,
the manual and site do not tell other students to paste school tokens into
x64base; they say "your own sandbox, or your school's OK".

Why not B first: every real school requires an admin to issue the key, so B
alone gives a student nothing until an institution says yes. That is the
platinum cost. A first, B proved on the sandbox, is gold at a normal price.

Token handling for A (same as MOODLE M-b, M-h):

- TOKEN SET reads with the no-echo prompt, refuses a token typed on the
  command line, refuses to run without a console.
- TOKEN SET also asks for the token's expiry date (optional, Enter to skip)
  and stores it beside the token. STATUS warns 7 days before and refuses
  politely after ("token expired on ...; make a new one"), instead of a
  bare 401.
- Stored DPAPI-encrypted at `%LOCALAPPDATA%\x64base\canvas\<site-slug>.token`;
  Linux `$HOME/.local/share/x64base/canvas/`, mode 0600 (documented as
  weaker). A plain-text token file is accepted only for a loopback site,
  same as MOODLE.

## 6. Pagination and throttling (built into the shared core)

- Ask for `per_page=100`. Follow `rel="next"` only, until it is absent.
- **Same-origin rule:** before following a Link URL, check that its scheme,
  host and port equal the configured site. If not, stop with an error and do
  not send the token. (A Link header pointing elsewhere would otherwise hand
  the Bearer token to another host.)
- Page cap: 100 pages per verb call by default; at the cap, keep what was
  read, warn, and say how to narrow the call.
- One request at a time, never parallel.
- Record `X-Request-Cost` and `X-Rate-Limit-Remaining` in the selfdoc event.
- On 429, or 403 whose body says "Rate Limit Exceeded": wait `Retry-After`
  when given, else 1, 2, 4, 8 seconds; after 4 tries stop and say so.
- Any other 4xx/5xx: print Canvas's `errors[].message` (redacted), never a
  bare "HTTP error N" (finding F2 from MOODLE, already fixed in http_client).

## 7. Where results land

- `<DATA>/lms/canvas/<site-slug>/CNV*.dbf`. `/dottalkpp/data/lms/` is already
  gitignored and the backup already excludes `data/lms` (MOODLE M-g), so
  nothing new there. The token folder `%LOCALAPPDATA%\x64base\canvas` joins
  the backup exclude list and its test.
- Tables: CNVSITE, CNVCOURSE, CNVMODULE, CNVITEM, CNVASSIGN, CNVSUBMIT,
  CNVGRADE, CNVEVENT. Shapes are schema_json_v1 files in
  `dottalkpp/data/schemas/canvas/` (dogfooding the DDL, same as MOODLE).
- Every row carries SITE, PULLED_AT and the Canvas id. Canvas ids are
  64-bit-ish integers on shared cloud shards (for example
  `10000000012345`), so id fields are N(20,0), not N(10,0). Canvas times
  are ISO 8601 UTC and land as T.
- PULL replaces each table whole (snapshot), history later (as M-f).
- HTML fields (assignment descriptions, module item titles with markup) go
  through the same `plain()` reduction MOODLE uses, cut to field width.

## 8. Test environment

| Option | Real Canvas? | Free? | Offline/CI? | Notes |
| --- | --- | --- | --- | --- |
| Free-for-Teacher | yes | was | no | discontinued 2026 |
| Canvas Lite | yes | yes | no | no manual API tokens, ID + selfie check; not usable |
| Official canvas-lms Docker dev setup in WSL | yes | yes (AGPL) | no | heavy (Rails, Postgres, Redis, asset build); we are admin, so we can seed fake users and mint developer keys for OAuth2 (B) |
| Third-party prebuilt images (e.g. ubc/docker-canvas, built for LTI integration tests) | yes | yes | no | faster; unofficial, pin by digest if ever used |
| Local fixture server (Python, loopback, recorded JSON from our own sandbox) | no (replay) | yes | yes | deterministic; tests pagination, Link same-origin, throttling, 401/403/404 and expiry paths that a real site will not produce on demand |
| A real school Canvas | yes | n/a | no | owner only, never in specs, never committed |

Recommendation (CV-l): **fixture server for spec CANVASRO and CI, official
canvas-lms Docker for the live proof.** The fixture server is the only way to
test throttling and the same-origin guard honestly, and it lets a student
reproduce the spec on a 4 GB laptop. The official Docker sandbox lives at
`labtalk/canvas/sandbox/canvas_sandbox.sh up|seed|status|stop|down` (same
shape as `labtalk/lti/sandbox/moodle_sandbox.sh`), seeds course CNV101 with
fake teacher and students, and registers as `campus.svc.canvas_sandbox` on
the campus spine. It also becomes the LTI 1.3 test platform for AIF-194, so
one sandbox serves both lanes.

Spec CANVASRO runs only with `DOTTALK_CANVAS_TEST_SITE` set, same opt-in as
MOODLERO and the ODBC regression.

## 9. Gates (same as MOODLE section 11)

1. Identity: `agent_permitted("host.shell")`; AI members USAGE/STATUS/OUTBOX
   only.
2. `authorize_external_process("CANVAS", true)`: `DOTTALK_ALLOW_HOST_COMMANDS=1`
   and `DOTTALK_ALLOW_NETWORK=1`.
3. HTTPS only, certificate errors fatal; plain http only on loopback (the
   sandbox and fixture server). The official Docker site name
   `canvas.docker` is not loopback, so the sandbox script also maps a
   loopback port, or serves https with a local CA; decided at build.
4. CALL: GET only, path must start `/api/v1/`, path pattern on the registry
   allow-list (`labtalk/registries/lms.yaml`, new `canvas_endpoints:` block,
   checked against the compiled list by a test, as `moodle_functions:`).
5. selfdoc event per call: verb, endpoint pattern (ids masked), site slug,
   status, row count, request cost. Never the token or row contents.

## 10. Generalizing: one LMS adapter pattern (Moodle, Canvas, Blackboard)

What the three share, and what differs:

| Concern | Moodle | Canvas | Blackboard Learn |
| --- | --- | --- | --- |
| Protocol | Web Services, one POST endpoint, `wsfunction` | REST, GET per resource | REST, GET per resource (`/learn/api/public/v1/...`) |
| User self-service token | yes (Security keys page) | yes but restricted (expiry, schools may block students) | **no**: an admin installs the app's Application ID on the site first |
| Proper multi-user auth | external service tokens | OAuth2 developer key (admin) | OAuth2 3LO (user context) after admin install; 2LO acts as a system user |
| Pagination | none / per function | `Link` header | `paging.nextPage` in the JSON body |
| Errors | HTTP 200 + `exception` JSON | HTTP status + `errors[]` | HTTP status + `status`/`message` JSON |
| Rate limit | site config | per-token cost quota | per developer group, default 10,000 calls / 24 h, `X-Rate-Limit-*` headers |
| Free test site | moodle-docker (GPL) | canvas-lms Docker (AGPL) | developer AWS image (no license fee; AWS costs) |
| License of the LMS | GPL-3.0 | AGPL-3.0 | proprietary |

So the shared part is real, and worth pulling out before CANVAS is written
(ruling CV-b, slice C0):

- `src/cli/lms/lms_core.{hpp,cpp}`, namespace `cli::lms`: `Site` + slug,
  site file, token store (DPAPI / 0600, expiry sidecar), identity and network
  gates, `write_table()` from a schema_json_v1 file, `plain()`, stamps,
  selfdoc `record()`, a `Pager` interface (Link header for Canvas,
  body cursor for Blackboard, none for Moodle) and a `Throttle` policy.
- `cmd_moodle.cpp` moves onto it with no behaviour change, proven by the
  MOODLE cloud proof and MOODLERO when it exists.
- `cmd_canvas.cpp` is then mostly the endpoint table and JSON-to-row maps.

Blackboard is noted, not scoped. The key fact: a student cannot use a
BLACKBOARD command on their school's site unless the school's admin installs
our Application ID, and registered apps start with low developer quotas.
For Blackboard the realistic student-facing path is LTI 1.3 (AIF-194), with a
BLACKBOARD adapter only if an institution or the developer image is
available (CV-n). (Ownership note: Anthology emerged from Chapter 11 and
renamed itself Blackboard in March 2026; docs moved between docs.anthology.com
and docs.blackboard.com, so cite both when scoping.)

A provider-neutral view (LMSCOURSE, LMSASSIGN, LMSGRADE filled from MDL* and
CNV*) is attractive for teaching ("same question, two LMSs") but waits until
two adapters exist and their columns are measured (CV-o).

## 11. Writes (later; designed, not built)

Same path as MOODLE section 9: `CANVAS QUEUE ...` writes a
`labtalk.lms.message.v1` envelope to the LMS outbox; `CANVAS SEND` drains it
through a `CanvasTransport` that returns Canvas's response as the receipt.
Candidate first write: a personal calendar event (`POST
/api/v1/calendar_events` in the user's own context). Then own submission.
Grading others stays out (owner: "dottalkpp is NOT about grading"; grade
passback belongs to the LTI tool via AGS). The 7 LMS-lane gates apply.

## 12. Usage contract (proposed, `@dottalk.usage v1`)

```
// @dottalk.usage v1
// owner: DOT|CANVAS
// command: CANVAS
// category: network
// status: proposed
// noargs: usage
// effect: network-and-table
// mutates: x64-tables-under-DATA/lms (PULL and table verbs only)
// usage-access: CANVAS USAGE
// summary:
//   Read your own Canvas LMS courses, modules, assignments, grades and
//   calendar through the Canvas REST API and land them as x64 tables.
//   Read-only in phase 1.
//
// usage:
//   CANVAS USAGE
//   CANVAS STATUS
//   CANVAS SITE <url>
//   CANVAS TOKEN SET
//   CANVAS TOKEN CLEAR
//   CANVAS PROBE
//   CANVAS COURSES
//   CANVAS CONTENTS <courseid>
//   CANVAS ASSIGNMENTS [<courseid>]
//   CANVAS SUBMISSION <courseid> <assignid>
//   CANVAS GRADES [<courseid>]
//   CANVAS CALENDAR [DAYS <n>]
//   CANVAS PULL
//   CANVAS CALL <path> [<name>=<value> ...] [TO <file>]
//   CANVAS OUTBOX
//
// examples:
//   CANVAS SITE https://canvas.example.edu
//   CANVAS TOKEN SET
//   CANVAS PROBE
//   CANVAS PULL
//   USE CNVGRADE
//   CANVAS CALL /api/v1/courses/12/modules TO tmp\c12_modules.json
//
// notes:
//   CANVAS USAGE and CANVAS STATUS make no network request and never print the token.
//   CANVAS TOKEN SET reads the token with a no-echo prompt and asks for its expiry date.
//   Make the token in Canvas: Account > Settings > New access token (purpose + expiry).
//   Many schools limit or block personal tokens, and tokens now expire (90 days at most).
//   The token is stored DPAPI-encrypted under %LOCALAPPDATA%\x64base\canvas\.
//   The token is sent only as an Authorization header, never in a URL.
//   Only HTTPS sites are accepted, except plain http on a loopback host (the local sandbox).
//   Every call shows in your Canvas page views; read verbs change nothing.
//   CALL accepts GET paths under /api/v1/ on the allow-list only.
//   Needs DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1.
//
// risk:
//   network_access: PROBE COURSES CONTENTS ASSIGNMENTS SUBMISSION GRADES CALENDAR PULL CALL
//   writes_filesystem: TOKEN SET, PULL and table verbs (DATA/lms), CALL ... TO
//   mutates_table_data: yes (own CNV* tables only)
//   mutates_remote: no (phase 1)
//   personal_data: yes (own grades; stays under DATA/lms, never committed)
//
// related:
//   MOODLE
//   WEB
//   M365
```

## 13. Licensing, credits, trademark wording

- **Using the API is not using the code.** CANVAS is our own client talking
  HTTP to a server; no canvas-lms code is linked, copied or shipped, so the
  AGPL-3.0 places no duty on x64base. The sandbox script fetches canvas-lms
  at run time on the user's machine (as moodle-docker does for Moodle) and
  vendors nothing into this tree.
- Do not copy Canvas API documentation text or its example JSON into the
  tree (the docs live in the AGPL repo). Fixture JSON is recorded from our
  own sandbox with fake data; cite doc URLs instead.
- **Credit line** (manual, site credits page, sandbox README):
  "Canvas LMS is developed by Instructure, Inc. and published under the GNU
  Affero General Public License v3 (github.com/instructure/canvas-lms).
  Canvas and Instructure are trademarks of Instructure, Inc. x64base is not
  affiliated with or endorsed by Instructure."
- **Wording:** nominative use only. Say "CANVAS reads from Canvas LMS" or
  "the Canvas adapter"; never name an x64base product, page title or logo
  "Canvas ..."; no Instructure logos. The command keyword CANVAS is a plain
  description of what it talks to, like MOODLE and SMTP.
- Blackboard, when it comes: "Blackboard is a trademark of Blackboard Inc.
  or its affiliates" (verify the current legal entity at that time, given
  the 2026 restructuring).
- LTI credit stays as in AIF-194 (1EdTech).

## 14. Findings from this scoping (co-development record)

- **F1** `http_client` keeps only the first header of a given name
  (`header()`), fine for Canvas's single `Link` header, but a multi-valued
  header would be lost. Note for the shared core; no fix needed now.
- **F2** MOODLE's id columns are N(10,0). Canvas shard ids need N(20,0); if
  the shared `write_table()` assumes 10 digits anywhere, C0 must widen it.
- **F3** The LTI sandbox and the campus spine assume one LMS. A second
  sandbox means `campus_services.yaml` gets a second LMS service and the
  keep-alive logic must not assume Moodle.

## 15. Rulings (approved 2026-12-12 PT, all as recommended)

Owner, 2026-12-12 7:58 PM PT: "yes for canvas". He also said he was not sure
he wants to bring in a proprietary product, but that interfaces matter on a
campus. Two things follow from that, and they hold for every LMS adapter:

- **Vendor-neutral first.** Shared code goes in `src/cli/lms/lms_core`
  (CV-b). Open standards stay the first path between x64base and any LMS:
  LTI 1.3 at the LabTalk level (AIF-194), and later the neutral LMS* view
  (CV-o). A vendor's adapter is a thin layer on top, never the design center.
- **Say what is open and what is not.** canvas-lms, the software, is
  open source under AGPL-3.0, and anyone can run it, as our sandbox does.
  "Canvas" as most schools use it is Instructure's hosted service, which is a
  commercial product. Docs, the manual and the site say both, plainly.
  Moodle is GPL-3.0 software and also a hosted service (MoodleCloud).
  Blackboard Learn is proprietary throughout.

The bracketed recommendation after each ruling is the one that was approved.


- **CV-a** CANVAS is the second live adapter of the LMS lane, engine CLI,
  read-only first, writes later via the outbox. [Adopt]
- **CV-b** Pull the shared LMS core out of cmd_moodle.cpp into
  `src/cli/lms/lms_core` first (slice C0, MOODLE unchanged), then build
  CANVAS on it. [Adopt]
- **CV-c** Verb set identical to MOODLE; SUBMISSION takes
  `<courseid> <assignid>`. [Adopt]
- **CV-d** Phase 1 auth = personal token via no-echo TOKEN SET, with an
  optional expiry date and STATUS warnings; Bearer header only, never
  `access_token=` in a URL. [Adopt]
- **CV-e** OAuth2 developer-key flow designed now, built as a later slice
  and proved on the sandbox (we can mint keys there); until it ships, docs
  do not tell other students to paste school tokens. [Adopt; the one ruling
  worth a pros/cons talk, see section 5]
- **CV-f** Pagination: `rel="next"` only, same-origin check before sending
  the token, `per_page=100`, 100-page cap with a warning. [Adopt]
- **CV-g** Throttling: serial calls, cost headers in selfdoc, back-off on
  429 and 403-rate-limit, 4 tries. [Adopt]
- **CV-h** Tables CNV* from schema_json_v1 files in
  `dottalkpp/data/schemas/canvas/`, under `DATA/lms/canvas/<site>/`,
  snapshot replace, ids N(20,0). [Adopt]
- **CV-i** CALL = GET only under `/api/v1/` on a registry allow-list;
  GraphQL later. [Adopt]
- **CV-j** Gates identical to MOODLE (identity, env switches, https except
  loopback). [Adopt]
- **CV-k** Token store DPAPI under `%LOCALAPPDATA%\x64base\canvas\`, added to
  the backup exclude test. [Adopt]
- **CV-l** Test env: fixture server for spec CANVASRO and CI, official
  canvas-lms Docker in WSL for the live proof and as the AIF-194 Canvas LTI
  platform; no school site in specs. [Adopt]
- **CV-m** Licensing and wording as section 13 (API only, vendor nothing,
  credit line, nominative use). [Adopt]
- **CV-n** Blackboard: noted, not scoped; LTI first for Blackboard, adapter
  only when an institution or the developer image is available. [Later]
- **CV-o** Provider-neutral LMS* view across adapters after two adapters
  exist. [Later]

## 16. Build order (approved)

1. C0: `src/cli/lms/lms_core` extracted; MOODLE re-proved (cloud Docker).
2. C1: CANVAS USAGE/STATUS/SITE/TOKEN (no network) + fixture server
   (`labtalk/canvas/fixtures/`, loopback) + registry block + its test.
3. C2: PROBE, COURSES, CONTENTS, ASSIGNMENTS, SUBMISSION, GRADES, CALENDAR,
   PULL, CALL against the fixture server; then live against the official
   Docker sandbox (C2s: `canvas_sandbox.sh`, campus spine entry).
4. C3: spec CANVASRO (opt-in), manual page, site LMS page update, credits.
5. C4: OAuth2 developer-key flow, proved on the sandbox (CV-e).
6. C5: writes, separate scoping pass against section 11 and the 7 gates.

Each slice lands by lane branch + PR into development; the MSVC build is
the owner's check.

## 17. Build status (AIF-198)

- **C0 (2026-12-12 PT): shared LMS core.** `src/cli/lms/lms_core.{hpp,cpp}`,
  namespace `cli::lms`, holds the vendor-neutral parts: a `Provider`
  descriptor (command keyword, folder name, state override variable, DPAPI
  description, product name), site and slug, token store (DPAPI / 0600),
  identity and network gates, `open_credentials`, selfdoc `record`,
  `write_table` from schema_json_v1, JSON and time helpers, and the shared
  SITE / TOKEN / STATUS / OUTBOX verbs. `src/cli/cmd_moodle.cpp` now keeps only
  what Moodle speaks on the wire (usage, function list, `call_ws`, the read
  verbs). `lms_core.cpp` joins `cmd_moodle.cpp` in the EXTERNAL-component
  list in `src/CMakeLists.txt`.
  - **MOODLE unchanged, measured:** the development build and the C0 build ran
    the same scripts against the moodle-docker sandbox. Console output is
    identical, and the table files differ only inside PULLED_AT.
    Proof: `labtalk/proofs/runs/20261212_lms_core_c0_moodle_parity_cloud.txt`.
  - Not yet in the core, by design: the `Pager` (Link header) and `Throttle`
    policy (section 6). They arrive with C1/C2, where CANVAS is their first
    user and the fixture server can test them.
  - **Merged with development (2026-12-12 PT):** PR 114 picked up MOODLERO's
    `X64BASE_MOODLE_SITE` override; `Provider` gained `site_env` and the core
    honors it with MOODLE's wording. Parity re-measured: identical output incl.
    `REGRESSION RUN MOODLERO` PASS 11/11.
- **C1 (2026-12-12 PT): CANVAS local verbs.** `src/cli/cmd_canvas.cpp`
  (usage contract, `Provider` CANVAS / `X64BASE_CANVAS_STATE` /
  `X64BASE_CANVAS_SITE`, `kEndpoints`), registered beside MOODLE in the
  EXTERNAL block. Working verbs: USAGE, STATUS, SITE, TOKEN SET/CLEAR,
  ENDPOINTS, OUTBOX. The read verbs pass the identity and network gates and
  their argument checks, then say "not built yet ... (slice C2); nothing was
  sent".
  - **Token expiry (ruling CV-d), in the core:** `Provider::asks_expiry`. TOKEN
    SET asks for the date Canvas showed (Enter skips) and keeps it in
    `<slug>.expires` beside the token. STATUS shows days left, warns inside 7
    days; the read verbs refuse after the date. Days count by the UTC date, so
    the refusal can come up to a day early in Pacific time (conservative).
  - **Schemas:** eight schema_json_v1 files under
    `dottalkpp/data/schemas/canvas/` (CNVSITE, CNVCOURSE, CNVMODULE, CNVITEM,
    CNVASSIGN, CNVSUBMIT, CNVGRADE, CNVEVENT). Every one starts SITE,
    PULLED_AT; Canvas ids are N(20,0).
  - **Registry:** `canvas_endpoints:` in `labtalk/registries/lms.yaml`, same
    rows and order as `kEndpoints`; `labtalk/lms/tests/test_canvas_registry.py`
    fails if they differ or a table has no schema.
  - **Fixture server:** `labtalk/canvas/fixtures/canvas_fixture_server.py`
    (stdlib, 127.0.0.1 only, fake data): Link-header pagination, a foreign
    `next` link, 429 and 403 "Rate Limit Exceeded" throttling, 401 with
    `WWW-Authenticate`, 400 for `access_token` in the URL, 405 for writes, and
    a request log at `/__fixture/requests`. Tested by
    `labtalk/lms/tests/test_canvas_fixture_server.py`. C2 points CANVAS at it.
  - **Backup:** `tools/backup_tools/grimwood_backup.ps1` excludes
    `LocalAppData\x64base\canvas` (tokens), as it does `moodle`.
  - **Finding (co-development):** `cli::console::can_prompt_for_secret` only
    tested for a terminal. Under `--script` on a real console it prompted and
    read the next script line as the token (MOODLE too, since AIF-197 S1).
    Fixed by the same two checks `cmd_user.cpp` already had (DOTSCRIPT running;
    `std::cin` streambuf swapped). Measured in a pty before and after.
  - Proof: `labtalk/proofs/runs/20261212_canvas_c1_local_verbs_cloud.txt`.
- **C2a (2026-12-13 PT): the read verbs, proven against the fixture server.**
  Owner "go" 2026-12-13 1:18 PM PT.
  - **Core (`lms_core`):** `rest_get_all` = GET with `Authorization: Bearer`,
    `per_page=100`, follows `rel="next"` up to `kMaxPages` (100) and only on
    the same scheme/host/port (`same_origin`); throttle = 429 or 403 whose body
    says "Rate Limit Exceeded", waits `Retry-After` (capped 60 s) else 1, 2, 4,
    8 s, gives up after 4 waits; any other error prints the server's
    `errors[].message` (redacted) plus a caller hint. `link_rel`,
    `iso_to_stamp`/`jiso` (ISO 8601 with Z or offset -> UTC stamp), `jnum`.
    `Provider::free_verbs` names the no-permission verbs in the identity
    refusal (CANVAS adds ENDPOINTS; MOODLE wording unchanged).
  - **http_client:** `HttpRequest::follow_redirects` (default true, so WEB,
    MOODLE and M365 are unchanged). CANVAS sets it false: a 3xx is reported,
    never followed with the token. libcurl `FOLLOWLOCATION 0`; WinHTTP
    `WINHTTP_OPTION_DISABLE_FEATURE` / `WINHTTP_DISABLE_REDIRECTS`.
  - **Verbs:** PROBE (users/self + profile -> CNVSITE, TOKEN_EXP from the
    recorded expiry), COURSES (include term, total_scores), CONTENTS (modules
    with items; items read separately when Canvas leaves them out), ASSIGNMENTS,
    SUBMISSION (submissions/self), GRADES (enrollment totals + per-assignment
    scores via students/submissions?student_ids[]=self), CALENDAR (events and
    assignments, user + course context codes, 10 per request), PULL (all six
    steps), CALL (any GET under /api/v1/, all pages, `access_token=` refused).
    Over several courses a 401/403/404 on one course part is skipped with a
    note; for one named course it is an error.
  - **Fixture server:** adds `/api/v1/courses/302/assignments` -> 302 to
    `http://other.invalid` (redirect trap) and its test.
  - Proof: `labtalk/proofs/runs/20261213_canvas_c2a_reads_fixture_cloud.txt`.
- **C2b (2026-12-13 PT): canvas-lms Docker sandbox and the live proof.**
  - **Owner choice (card, 2026-12-13 ~1:39 PM PT), "Both":** the current
    canvas-lms Dockerfile cannot build in the cloud container (its proxy
    refuses nodesource, postgresql.org and a Launchpad PPA), so the live proof
    uses Instructure's published `instructure/canvas-lms:stable` image (built
    2019-06-05, Ruby 2.4, `RAILS_ENV=production`), pinned by sha256 digest. A
    script for the current canvas-lms build on Grimwood WSL is a later slice.
  - **Files:** `labtalk/canvas/sandbox/canvas_sandbox.sh`
    (up|seed|token|status|stop|down, 127.0.0.1:8791 only, non-loopback bind
    refused), `canvas_sandbox.compose.yml` (postgres:11, redis:6, web, jobs),
    `seed_canvas_sandbox.rb` (fake CNV101 + CNV103, three fake users, idempotent;
    mints a 60-day token for the fake student only when asked), `README.md`.
    State stays outside the repo: Docker volume `x64base_canvas_pgdata`,
    `~/.x64base/canvas-sandbox/admin.pass`, and the token in 0600 files under
    `~/.local/share/x64base/canvas/` (and `%LOCALAPPDATA%\x64base\canvas\`
    under WSL). The token is never printed.
  - **Campus spine:** `campus.svc.canvas_sandbox` in
    `labtalk/registries/campus_services.yaml` (probe `/login/canvas` 200,
    keepalive), tested in `labtalk/campus/tests/test_campus_services.py`.
  - **Findings (co-development):**
    1. The 2019 Canvas issues 64-character tokens with no `<digits>~` prefix;
       C1's `token_shape_ok` required the `~` and would have refused them at
       TOKEN SET. The prefix is now optional (20..256 chars, at least 16
       letters/digits after an optional prefix).
    2. Without a delayed_job worker the student sees no assignments, because
       submission rows are created by background jobs; the compose file runs a
       `jobs` container.
    3. `rake db:initial_setup` fails with "database canvas does not exist" on a
       fresh volume; the script runs `createdb` first.
  - **Live result (cloud, libcurl):** PROBE as "Casey Student (fake)" (user 3);
    COURSES 2; CONTENTS 2 modules / 2 items; ASSIGNMENTS 2 and 12; SUBMISSION
    graded 87.5 and unsubmitted; GRADES 2 totals + 14 scores; CALENDAR 2;
    CALL with per_page=5 followed Canvas's own Link header to 12 items; PULL
    6 of 6; CONTENTS 999 -> 404 hint; a wrong token -> 401 hint.
  - Proof: `labtalk/proofs/runs/20261213_canvas_c2b_sandbox_live_cloud.txt`.
- **C3 (2026-12-13 PT): spec CANVASRO, user manual page, credits.** Owner
  "go" 2026-12-13 ~2:20 PM PT.
  - **Spec `REGRESSION RUN CANVASRO`** (validator `CanvasReadOnlyV1`, script
    `dottalkpp/data/scripts/canvasro_regression.dts`). Opt-in like MOODLERO:
    UNMEASURED with `DOTTALK_CANVAS_TEST_SITE` unset, network switches off, no
    CANVAS in the build, or an acting member without `host.shell`. When it runs
    the runner sets `X64BASE_CANVAS_SITE` for the process, deletes the site's
    CNV* tables and proves they are gone (sentinel), and points the DBF slot at
    the table directory. Graded: three no-network refusals, PROBE, PULL 6 of 6,
    then 11 CNVRO_ markers read back from the tables (one CNVSITE row as
    "Casey Student (fake)", CNV101 at 87.50, Lab 1 out of 100, Lab 1 scored
    87.5). **Only values the fixture server and the canvas-lms sandbox share are
    graded**, so either may be the test site (ruling CV-l: fixture first).
  - **One runner for both LMS specs:** MOODLERO's `moodlero_unmeasured_reason`
    and `MoodleTestSiteBracket` became `lms_unmeasured_reason` and
    `LmsTestSiteBracket` over an `LmsSpecSite` row per command, so the two
    cannot drift. MOODLERO's wording is unchanged (its sentinel included).
    `src/cli/canvas_site.hpp` exposes `cli::canvas::table_dir_for_site`.
  - **Fixture server `--write-token [SITE]`:** writes its published fake token
    (0600) and a 60-day `.expires` where CANVAS reads them
    (`X64BASE_CANVAS_STATE`, else `%LOCALAPPDATA%`, else `~/.local/share`), slug
    computed the engine's way; tested.
  - **Measured (Linux cloud):** fixture PASS 11/11; sandbox PASS 11/11; MOODLERO
    PASS 11/11 in the same run; wrong token -> FAIL (2 required lines absent, 4
    red, 4 missing); network off and unset -> UNMEASURED.
  - **User manual:** `docs/manuals/user/lms-connectors.md` (M4, MOODLE and
    CANVAS together), proof `docs/manuals/user/proofs/user_lms_connectors_v1.*`
    (+ network-off RED). Reads back with SQLSEL. Not yet in
    `tools/manualgen/manual_assembly_manifest.yaml`: adding a part changes the
    assembled manual, so it waits for the next full-stack doc push.
  - **Credits:** `CREDITS.md` "Software we build on": Moodle + moodle-docker
    (GPL-3.0) and canvas-lms (AGPL-3.0), with the trademark lines.
  - **Not done in C3:** the website LMS page update (site changes wait for the
    owner's review in dev; next site batch).
  - Proof: `labtalk/proofs/runs/20261213_canvas_c3_canvasro_cloud.txt`.
- **Current-build sandbox script (2026-12-13 PT, owner choice "Both").**
  `labtalk/canvas/sandbox/canvas_current.sh` fetch|build|up|seed|token|status|
  stop|down builds canvas-lms from a pinned current release tag
  (`release/2026-05-20.143` = commit 2e2b4a46, newest tag on 2026-12-13) with
  canvas-lms's own Docker development setup, on 127.0.0.1:8792 beside the 2019
  site. Same seed and token folders; shared helpers moved to
  `canvas_sandbox_lib.sh`. Campus spine row `campus.svc.canvas_current`.
  - **Measured (cloud):** fetch + pin check PASS; the merged compose config
    publishes exactly one port, 127.0.0.1:8792; the image build cannot run here
    (Docker Hub 429 on the base images, and the proxy refuses the build's apt
    hosts, as found in C2b). So build/up/token are **UNMEASURED until the
    Grimwood WSL run**.
  - **Finding:** canvas-lms's Dockerfile remaps the container user to
    `USER_ID`; `usermod -u 0` fails (exit 4) when the caller is root, so the
    script passes `USER_ID` only for an ordinary user.
  - Proof: `labtalk/proofs/runs/20261213_canvas_current_build_cloud.txt`.
- **C4 (2026-12-18 PT, owner "go"): OAuth2 sign-in.** CLIENT SET / SHOW /
  CLEAR, LOGIN, LOGOUT, and a self-refreshing access token for every read
  verb. Design and facts in section 18.
  - **Measured (Linux cloud):** fixture end to end 19 of 19
    (`labtalk/canvas/fixtures/canvas_oauth_e2e.py`, ctest `canvas_oauth_e2e`);
    fixture unit tests 20 of 20; live on the 2019 sandbox with a confidential
    developer key and a scripted browser consent: LOGIN, PULL 6 of 6, forced
    refresh (old token then 401), LOGOUT (token then 401), Cancel.
  - Proofs: `labtalk/proofs/runs/20261218_canvas_c4_oauth_fixture_cloud.txt`,
    `labtalk/proofs/runs/20261218_canvas_c4_oauth_sandbox_cloud.txt`, and the
    manual transcript `docs/manuals/user/proofs/user_lms_connectors_oauth_v1.console.txt`.
  - **Windows, measured on Grimwood 2026-12-19 PT** (MSVC Release, development
    01d4c7da7, `Check-CanvasC4-Windows.ps1`): build PASS; fixture unit tests
    PASS; `canvas_oauth_e2e` 19 of 19 (Winsock listener, DPAPI sign-in and
    secret files); CANVASRO on WinHTTP PASS 11 of 11 markers. Proof:
    `labtalk/proofs/runs/20261219_canvas_c4_windows.txt`. The script's first
    attempt stopped in the build on another lane's bad DPI manifest
    (`gui/uidef/house_dpi_aware.manifest`, LNK1327 in arctictalk_workbench);
    PR 506 fixed it and the second attempt passed.
  - **Still UNMEASURED:** the `ShellExecuteW` browser launch (the e2e uses
    NOBROWSER; an interactive `CANVAS LOGIN` shows it), and the public-key
    (PKCE only) path against a real Canvas: the 2019 image predates PKCE, so it
    waits for `canvas_current.sh devkey public` in WSL.
- **Next:** the Grimwood WSL run of `canvas_current.sh` (then `devkey public`
  for the PKCE-only path); C5 (writes) stays a separate scoping pass.

## 18. OAuth2 sign-in (C4, as built)

**Why.** Canvas's API policy says an application used by more than one person
must get its tokens through OAuth2, and asking people to paste personal tokens
breaks it (section 3). Ruling CV-e: personal token first (C1), OAuth2 built
later and proved on the sandbox, where we are the admin and can issue keys.

**Gold standard: RFC 8252 (OAuth 2.0 for Native Apps).** A command-line
program signs in through the user's own browser, the authorization server
redirects back to a one-shot listener on the loopback interface, and PKCE
(RFC 7636, S256) binds the code to the process that asked for it. An app
installed on many machines cannot keep a secret, so the secret is optional:
when the school's key comes with one, CANVAS sends it.

**Canvas facts (read in canvas-lms source, release 2026-05-20.143 =
2e2b4a46, on 2026-12-18 PT):**
- `GET login/oauth2/auth` takes `client_id`, `response_type=code`,
  `redirect_uri`, `state`, `scope`, `purpose`, `code_challenge` and
  `code_challenge_method` (S256 only; `lib/canvas/oauth/pkce.rb`, 2024).
- The redirect must match the developer key: its listed redirect URIs, or the
  same scheme and host as its legacy redirect URI (port not compared).
  So a key with redirect URI `http://127.0.0.1` accepts any loopback port.
- `POST login/oauth2/token`: `authorization_code` (+ `code`,
  `code_verifier`) or `refresh_token`. A **public** key (`client_type`
  public) may omit `client_secret` with PKCE and on refresh; Canvas then
  rotates the refresh token on every refresh and ends the sign-in after two
  idle hours (`public_client_token_ttl`, 120 minutes). A **confidential** key
  always sends its secret and keeps one refresh token.
- Access tokens last an hour (`expires_in`); the answer carries `user.id`
  and `user.name`. `DELETE login/oauth2/token` revokes the caller's token.
- Older Canvas (the 2019 image) ignores the PKCE parameters: it works only
  with a confidential key.

**Verbs.**

| Verb | Network | What it does |
| --- | --- | --- |
| `CLIENT SET <client_id> [PORT <n>]` | no | stores the key's id (and a fixed redirect port when the key lists one); asks for the secret at a hidden prompt, Enter = public key |
| `CLIENT SHOW` / `CLIENT CLEAR` | no | shows (no secret) / removes the client and its secret |
| `LOGIN [PORT n] [WAIT s] [NOBROWSER] [SCOPES ...]` | yes | binds 127.0.0.1, prints the sign-in address, opens the browser (as WEB OPEN does), waits (default 300 s), checks `state`, swaps the code for tokens |
| read verbs | yes | use the sign-in when one is on file (it wins over a personal token); refresh first when under a minute is left |
| `LOGOUT` | when on | revokes at Canvas, then removes the sign-in here; with the network off it removes it and says the token lives until it expires |

**Files** (per site, beside the token, same protection: DPAPI on Windows,
mode 0600 elsewhere, plain files accepted only for a loopback site):
`<slug>.client` (plain JSON: client id, port), `<slug>.secret`,
`<slug>.oauth` (refresh and access tokens, expiry, user, public or not).

**Where the code lives.** Vendor-neutral half in
`src/cli/lms/lms_oauth.{hpp,cpp}`: CSPRNG values (libsodium), PKCE S256
(the house `include/security/sha256.hpp`), constant-time state compare, and
the listener (Winsock / POSIX split as in `src/bbs/bbs_server.cpp`; binds
127.0.0.1 only; 404 for anything but `GET /callback`; answers with
`Cache-Control: no-store`, `Referrer-Policy: no-referrer` and a CSP that
allows nothing). Canvas half in `src/cli/canvas_oauth.{hpp,cpp}`.
`lms_core` gained `load_protected` / `save_protected` (the token store, for
any small secret file), `token_credentials` (the token half of
`open_credentials`) and an `extra` hook on `do_status`. The browser launch is
WEB OPEN's, shared through `src/cli/web_launch.hpp`.

**Test sites.** The fixture server plays Canvas's three endpoints with three
fake keys (public, confidential, and public with 5-second access tokens) and
checks PKCE; `--write-client` stores a fake key as CLIENT SET would. Both
sandbox scripts gained `devkey [confidential|public]`, which issues a key with
redirect `http://127.0.0.1`, turns it on for the account, writes the client
files, and gives the fake student a fresh password in a 0600 file;
`labtalk/canvas/sandbox/sandbox_consent.js` (Playwright) then plays the
person's part (local sandbox only; it refuses any other host).

**Not built, on purpose.** Scopes derived from `kEndpoints` (Canvas scope
names are route templates; worth doing once a school asks for a scoped key);
`client_credentials` (LTI Advantage service tokens, AIF-194's lane); device
code (Canvas has none).

## References

- Pagination: https://developerdocs.instructure.com/services/canvas/basics/file.pagination
- Throttling: https://canvas.wisc.edu/doc/api/file.throttling.html
- OAuth2 and manual-token policy: https://canvas.wisc.edu/doc/api/file.oauth.html
- OAuth2 endpoints: https://canvas.wisc.edu/doc/api/file.oauth_endpoints.html
- RFC 8252 (OAuth 2.0 for Native Apps): https://www.rfc-editor.org/rfc/rfc8252
- RFC 7636 (PKCE): https://www.rfc-editor.org/rfc/rfc7636
- canvas-lms PKCE and public clients (source): https://github.com/instructure/canvas-lms/blob/master/lib/canvas/oauth/pkce.rb
- Developer keys: https://canvas.wisc.edu/doc/api/file.developer_keys.html
- User token changes (2025-2026): https://community.canvaslms.com/t5/The-Product-Blog/Strengthening-Security-in-Canvas-Updates-to-User-Access-Token/ba-p/660299
- Ohio State token notice (2026-08-11): https://it.osu.edu/news/2026/08/11/carmencanvas-personal-access-tokens
- Instructure incident update (FFT discontinued): https://www.instructure.com/incident-update/customers
- Canvas Lite vs Free-for-Teacher: https://sites.udel.edu/canvas/2026/09/canvas-free-for-teacher-users/
- canvas-lms license (AGPLv3): https://github.com/instructure/canvas-lms/wiki/FAQ
- canvas-lms Docker dev: https://github.com/instructure/canvas-lms/blob/master/doc/docker/developing_with_docker.md
- Blackboard first steps: https://docs.anthology.com/docs/blackboard/rest-apis/getting-started/first-steps
- Blackboard quotas and rate limits: https://docs.blackboard.com/rest-apis/learn/admin/groups-quotas-rates
- Blackboard 3LO: https://docs.blackboard.com/rest-apis/learn/getting-started/3lo
- Blackboard restructuring (2026-03): https://campustechnology.com/articles/2026/03/03/anthology-rebrands-as-blackboard-following-financial-restructuring.aspx
