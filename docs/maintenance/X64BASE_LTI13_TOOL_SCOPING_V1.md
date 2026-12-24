# x64base LTI 1.3 Tool Scoping V1

Date: 2026-12-11 (Pacific). Status: RULINGS L-a..L-n APPROVED by Derald
2026-12-11 6:32 AM PT, all as recommended. Layer ruling in the same message:
the MOODLE command stays in the engine (DotTalk++); LTI sits above it at the
LabTalk level, because "dottalkpp is NOT about grading". Grading, launches
and LMS identity never enter the engine. Still DESIGN ONLY: no code yet. Lane AIF-194 (claim
`coordination/aif/AIF-194.claim`). Author: Claude (project thread "Scope LTI support for x64base"),
requested by Derald.

LTI(R) is a trademark of the 1EdTech(R) Consortium, Inc. (1edtech.org).

## 1. What this is, in plain words

LTI (Learning Tools Interoperability) is the 1EdTech standard that lets a
school's LMS (Moodle, Canvas, Blackboard, D2L Brightspace) open an outside tool
with the student already signed in, tell the tool who the student is, what
course they are in and what role they have, and let the tool send a grade back
to the LMS gradebook.

This doc scopes **x64base / LabTalk acting as an LTI 1.3 *tool*** that an LMS
launches. A student clicks "DotTalk++ Lab 2" inside a Moodle course, lands in a
LabTalk lab page already identified, does the lab, and the score appears in the
Moodle gradebook.

Out of scope: x64base acting as an LMS ("platform"). That is the other half of
the standard and nothing in the tree asks for it.

### The one-line relationship to the existing Moodle work

- **MOODLE command** (scoped 2026-12-09, rulings M-a..M-l): x64base *calls*
  Moodle's web services to read courses, and later write. x64base is the client.
- **LTI**: Moodle (or any LMS) *calls* x64base by sending the student's browser
  to it. x64base is the server. Then x64base calls back for grades and rosters.

They are complementary, not competing. MOODLE is Moodle-only; LTI works with
every major LMS, including whatever Northwood uses.

## 2. Prior art in the tree (measured 2026-12-11, read-only)

| What | Where | State |
| --- | --- | --- |
| LabTalk LMS lane | `labtalk/lms/README.md`, `labtalk/registries/lms.yaml` | Reserved, local-only, `live_delivery: false` everywhere. Built 2026-07-10 (summary in `D:\dev\lms.docx`). |
| Message envelope | `labtalk/lms/contracts/lms_message_v1.schema.json` | `labtalk.lms.message.v1`: operation, subject, payload, provider, `direction` (outbound/inbound), correlation_id, message_id. Provider-neutral. |
| Outbox + transport | `src/labtalk/lms/pipe.py` (130 lines), `cli.py` | `LmsTransport` protocol, `ReservedTransport` that refuses to send, `FileOutbox` JSON queue. 3 unit tests (`labtalk/lms/tests`). |
| Portal section | `labtalk/registries/portal.yaml` `portal.lms` | "Check LMS Pipe Status" proof item. |
| Local config | `labtalk/labtalk.local.example.yaml` `lms:` | provider moodle, enabled false, token env var `LABTALK_MOODLE_TOKEN`. |
| MOODLE command design | `docs/maintenance/MOODLE_COMMAND_SCOPING_V1.md` | M-a..M-l proposed; MOODLE = live adapter of the LMS lane; results as MDL* x64 tables under DATA/lms; DPAPI tokens; moodle-docker in WSL sandbox. |
| Shared HTTP helper | agreed MOODLE + M365 (`src/cli/net/http_client`) | Designed, slice S0 not started. |
| Specialty-LMS intake | `docs/maintenance/external_ai_intake/specialty_lms_ecosystem_2026-08-09/` | Copilot pitch (preserved) + Claude assessment. Owner questions **Q1-Q5 still open**; Q1 literally asks "whether xAPI / LTI export ever matters". |
| Website decks | x64base-site `/lms-proposal/`, `/lms-architecture/` | Static, report-only. |
| ERP command | `src/edu/edu_erp.cpp` (1,097 lines) | Cascade Precision ERP SQLite teaching wrapper. Not an LMS interface, but it is a natural LTI launch target (an "ERP lab" link in a course). |
| LTI code | whole ccode tree, D:\dev | **None.** No LTI, JWT launch, OIDC or JWKS code anywhere. |

Reading: the July lane built the pipe "with the last inch deliberately left
off" (the August assessment's words). LTI is a second, standard way to cross
that last inch, and the outbox already has the shape grade passback needs.

## 3. What LTI 1.3 requires (current spec, checked 2026-12-11)

LTI 1.3 Core + the 1EdTech Security Framework (v1.1). LTI 1.1 (OAuth 1.0
signatures) and LTI 2.0 are deprecated; only 1.3 is worth building.

### 3.1 The launch (browser-only, no server-to-server)

1. **Login initiation.** The LMS sends the browser to the tool's *login URL*
   with `iss`, `login_hint`, `target_link_uri`, `lti_message_hint`,
   `client_id`, and often `lti_deployment_id`.
2. **OIDC auth request.** The tool stores a random `state` and `nonce`
   (cookie, or the LTI Client Side postMessage storage when cookies are blocked
   in iframes) and redirects the browser back to the LMS auth endpoint.
3. **id_token POST.** The LMS posts a signed JWT (`id_token`, RS256) to the
   tool's *launch/redirect URL*.
4. **Tool validates:** signature against the LMS's public JWKS (fetched from the
   LMS; outbound from the tool), `iss`, `aud` = our client_id, `azp`, `exp`/`iat`,
   `nonce` unused, `state` matches, `deployment_id` known, message type, version
   `1.3.0`.
5. **Tool reads claims:** `sub` (opaque user id), roles (Learner / Instructor /
   ...), context (course id, title), resource_link (which activity), and
   optional name/email (the LMS admin can withhold these).

Important property: for the launch, only the **student's browser** must reach
the tool. A local Moodle and a local tool on Grimwood work together with no
public exposure.

### 3.2 LTI Advantage services (server-to-server, tool calls the LMS)

| Service | What it gives | Scope |
| --- | --- | --- |
| **AGS** Assignment and Grade Services 2.0 | Create line items, post scores (`scoreGiven`, `scoreMaximum`, `activityProgress`, `gradingProgress`), read results. | `.../lti-ags/scope/lineitem`, `.../score`, `.../result.readonly` |
| **NRPS** Names and Role Provisioning Services 2.0 | Course roster with roles. | `.../lti-nrps/scope/contextmembership.readonly` |
| **Deep Linking** 2.0 | Instructor picks which lab to add to a course; tool returns a signed JWT describing the link(s). | message type `LtiDeepLinkingRequest` / `Response` |

To call AGS/NRPS the tool gets an OAuth2 access token with the
**client_credentials grant using a JWT assertion signed by the tool's own
private key**. So the tool needs its own RSA key pair and publishes its public
key either as a JWKS URL or (Moodle allows this) as a pasted PEM key.

### 3.3 Registration

Each LMS must register the tool once: client_id, deployment_id, the LMS's
issuer/auth/token/JWKS URLs on our side; our login URL, launch URL, JWKS/key on
theirs. **LTI Dynamic Registration** automates this (admin pastes one URL).
Moodle supports it ("Add LTI Advantage" with a registration URL in External
tool > Manage tools).

### 3.4 The browser cookie problem

When the LMS opens the tool inside an iframe, browsers block third-party
cookies, which breaks the `state` cookie. 1EdTech's answer is the **LTI Client
Side postMessages / Platform Storage** spec. Simplest workaround: launch in a
new window (Moodle setting), which is also better for a full-screen lab.

## 4. What x64base would need that it does not have today

1. **An HTTPS web endpoint** with login, launch, JWKS, deep-link and
   dynamic-registration routes. Nearest existing servers: the LabTalk portal
   (Python), the reports gateway `tools/reports/serve_dynamic_reports.py`
   (Python, :3000), the BBS daemon (C++). None does OIDC/JWT.
2. **Key management:** tool RSA private key (never in git, never in Dropbox
   unencrypted, DPAPI on Windows as per M-h), key id (`kid`), rotation.
3. **State:** platform registrations, deployments, used nonces (replay guard),
   launch records, `sub` -> learner mapping, outgoing scores.
4. **An LTI transport** behind `LmsTransport` for AGS score posts, so grades go
   through the existing outbox with receipts (the July lane's gate 5:
   "retry, idempotency, receipt, redaction, audit").
5. **Something to launch into:** a LabTalk lab page (the campus has 4 labs, 0
   student-ready per the August count). This is the real long pole, not LTI.
6. **Public reachability** only for real school use: the browser of a student
   off-campus must reach the tool over HTTPS. Local testing needs none.

## 5. Free / open-source building blocks (Derald's rule)

| Piece | Candidate | License | Notes |
| --- | --- | --- | --- |
| LTI tool library (Python) | **PyLTI1p3** (dmitry-viskov/pylti1.3) | MIT | Core launch, AGS, NRPS, Deep Linking; Flask + Django adapters. Last PyPI release 2.0.0 (2022-11-20), one maintainer, 39 open issues, no dynamic registration. Spec has been stable since then, but treat it as "pinned, wrapped, tested", not "maintained upstream". |
| LTI tool library (Node) | ltijs | Apache-2.0 | Fuller (dynamic registration, platform storage), but adds Node + MongoDB/DB plugin to a Python/C++ house. |
| LTI tool library (PHP) | 1EdTech/packback lti-1-3-php-library; celtic/lti | Apache-2.0 / LGPL | Best maintained, wrong language for the house. |
| JWT / JWK primitives | PyJWT (MIT), cryptography (Apache-2.0/BSD), jwcrypto (LGPL-3.0+, PyLTI1p3 dep) | free | What we would use if we hand-roll the thin parts (dynamic registration). |
| Web framework | Flask (BSD-3) | free | Already the lightest fit for a Python service. |
| Test LMS | **Moodle** via moodle-docker in WSL (same sandbox as ruling M-k) | GPL-3.0 | Full LTI Advantage platform, dynamic registration. |
| Second test platform | saLTIre (free online LTI test platform/tool by Stephen Vickers) and the 1EdTech reference implementation | free to use | Second opinion so we do not only fit Moodle's quirks. Verify current access before relying on them. |

Credit lines (per the "everyone gets credited" rule): 1EdTech for the LTI
specifications (trademark line at the top of this doc), Dmitry Viskov for
PyLTI1p3, Moodle HQ for Moodle, plus the JWT libraries.

## 6. Options

### Option A: Python LTI tool service in LabTalk, grades through the existing outbox [RECOMMENDED]

A small Flask service (`src/labtalk/lti/`) using pinned PyLTI1p3, hand-rolled
dynamic registration, launches into LabTalk lab pages; AGS scores leave through
a new `LtiAgsTransport` behind the existing `LmsTransport` protocol, so every
grade is an outbox envelope with a receipt. Registrations, nonces, launches and
scores stored as x64 tables (dogfooding).

- Pros: standard for every LMS, reuses the July pipe exactly as designed, keeps
  the engine out of web/crypto, Python matches LabTalk and the M365 token
  helper, all free. Students can read and reproduce it.
- Cons: a new long-running web service to secure; PyLTI1p3 is not actively
  maintained (mitigated by pinning, a thin wrapper and our own conformance
  spec); still needs a lab worth launching into.

### Option B: LTI inside the C++ engine or BBS daemon

`dottalk_bbsd` or a new `LTI SERVE` command terminates HTTPS and validates JWTs
(jwt-cpp + OpenSSL).

- Pros: one binary; BBS already has members and sessions.
- Cons: puts web identity and crypto into the protected core layer, breaks the
  four-layer map (LTI is a LabTalk/education concern), far more code to own,
  every LTI fix becomes an engine release. Reject.

### Option C: Moodle-only, skip LTI (MOODLE command + a Moodle plugin)

- Pros: reuses M-a..M-l directly; no inbound endpoint.
- Cons: works only on Moodle, needs a Moodle admin to install a PHP plugin, no
  single sign-on for students, not what schools buy. Keep MOODLE for admin and
  data pulls; it is not a substitute for LTI.

### Option D: Hosted LTI-as-a-service (LTIAAS and similar)

- Pros: least code.
- Cons: paid, student data passes through a third party, fails the "free and
  reproducible" rule. Reject.

### Option E: Node ltijs service

- Pros: most complete library (dynamic registration, platform storage).
- Cons: a third language/runtime and a database plugin for one feature. Hold as
  the fallback if PyLTI1p3 blocks us.

## 7. Recommendation (gold standard)

**Option A**, in this order, each slice runtime-proven before the next:

- **L0 Sandbox.** moodle-docker in WSL (shared with M-k), tool on
  `https://localhost` with a dev certificate. No public exposure.
- **L1 Core launch.** Manual registration, OIDC login + launch, a "hello
  learner" page that shows role and course. Proof: transcript + spec.
- **L2 Deep Linking.** Instructor picks a LabTalk lab from a list.
- **L3 AGS.** Score passback through the outbox with receipts and idempotency.
- **L4 NRPS.** Roster, only if an instructor view needs it (data minimization).
- **L5 Dynamic Registration.**
- **L6 Real school** (Northwood or other): public HTTPS, a privacy statement,
  an admin who agrees to register us. Separate owner decision.

Gold-standard security baseline from day one: RS256 only, JWKS with `kid`,
nonce single-use store with expiry, `state` bound to the browser, `deployment_id`
allow-list, `exp`/`iat` skew limit, HTTPS only, cookies `SameSite=None; Secure`
with a new-window launch default, private key DPAPI-encrypted outside git and
Dropbox, no name/email claims requested by default (opaque `sub` only), all
launches and score posts audited.

## 8. Proposed rulings (recommendation in brackets)

- **L-a** Role: x64base is an LTI 1.3 *tool* only, never a platform. [Adopt]
- **L-b** Version: LTI 1.3 + Advantage only; no LTI 1.1/2.0. [Adopt]
- **L-c** Home: a Python service in the LabTalk layer (`src/labtalk/lti/`), not
  the engine or BBS daemon (Option A). [Adopt]
- **L-d** Grades leave only through the LMS outbox via an `LtiAgsTransport`
  with provider receipts; no direct posts. [Adopt]
- **L-e** Library: pinned PyLTI1p3 (MIT) behind a thin wrapper; dynamic
  registration hand-rolled on PyJWT/cryptography; ltijs is the fallback. [Adopt]
- **L-f** State in x64 tables (proposed names LTIPLAT, LTIDEPLOY, LTINONCE,
  LTILAUNCH, LTISCORE) under DATA/lms, git-ignored and outside Dropbox like
  M-g. [Adopt] This also answers August **Q3** for LTI data: learner records
  live in x64base tables.
- **L-g** Privacy default: opaque `sub` only; name/email and NRPS requested only
  when a feature needs them and the owner approves. [Adopt]
- **L-h** Keys: tool RSA key DPAPI-encrypted at `%LOCALAPPDATA%\x64base\lti\`,
  published as JWKS with `kid`; rotation procedure documented. [Adopt]
- **L-i** Launch presentation default: new window, not iframe (avoids the
  third-party cookie problem); platform-storage postMessage support later. [Adopt]
- **L-j** Test platforms: Moodle in WSL first, plus one independent platform
  (saLTIre or the 1EdTech reference implementation) before any real school.
  [Adopt]
- **L-k** Naming and trademark: use the 1EdTech trademark line on every page
  that names LTI; describe the work as "implements the 1EdTech LTI 1.3
  specification", never "LTI certified" or an LTI logo. 1EdTech's trademark
  page reserves product use of its marks to members with written approval, so
  any public product claim ("x64base supports LTI") waits for an owner decision
  and, if wanted, a question to 1EdTech. [Adopt; flag for owner]
- **L-l** Real-school deployment (public HTTPS, privacy notice, admin
  registration) is a separate later decision, not part of this lane. [Adopt]
- **L-m** Lane number: register a new AIF when coding starts (claim file
  needed), linked to the LMS lane and the MOODLE command. [Adopt]
- **L-n** Background priority, behind ODBC, like the MOODLE and M365 lanes;
  good Codex-style no-deadline work if the design is complete first. [Adopt]

## 9. Open questions that are really the owner's

1. **What should a student launch into?** LTI is plumbing. The August count
   found 0 student-ready labs. Candidates: a LabTalk lab page, a browser
   DotTalk++ session (`D:\dev\dottalk-webui`), or the ERP command lab on the
   Cascade seed. This decides L2/L3 more than the spec does.
2. **August Q1** ("is the Moodle pipe a real destination?"): adopting L-a..L-d
   answers yes, through two doors (MOODLE command and LTI).
3. **August Q2** (who is the student): LTI assumes a class with an instructor;
   self-directed learners never see an LMS.
4. Is there a specific LMS in mind (Northwood's, a course you teach, the
   reviewer's)? It changes L6 only. (Per the standing rule, nothing goes to
   the reviewer until they agree and your final is done.)

## 10. Findings from this scoping (co-development record)

- F1: no LTI code exists anywhere in ccode or D:\dev; every LMS surface in the
  tree is outbound-only and reserved.
- F2: the July envelope already has `direction: inbound`, unused. LTI launches
  are the first real inbound LMS events and could be recorded through it.
- F3: PyLTI1p3, the obvious Python library, has had no release since 2022-11;
  any adoption must pin and wrap it.
- F4: 1EdTech's trademark rules limit product use of "LTI" to members with
  approval, which affects website and manual wording, not the code.

## References

- 1EdTech LTI Core 1.3: https://www.imsglobal.org/spec/lti/v1p3 and
  https://standards.1edtech.org/lti/specifications/core/lti-spec
- 1EdTech Security Framework v1.1: https://www.imsglobal.org/spec/security/v1p1
- LTI Advantage Implementation Guide:
  https://standards.1edtech.org/lti/specifications/guides/implementation_guide/implementation-guide
- LTI Client Side postMessages: https://www.imsglobal.org/node/208701
- 1EdTech trademarks: https://www.1edtech.org/about/legal/trademarks
- 1EdTech LTI certification: https://www.1edtech.org/certification/lti
- Moodle "Publish as LTI tool" / external tool docs (5.3):
  https://docs.moodle.org/503/en/Publish_as_LTI_tool
- PyLTI1p3: https://pypi.org/project/PyLTI1p3 , https://github.com/dmitry-viskov/pylti1.3
- ltijs: https://github.com/kritikio/ltijs
- 1EdTech/packback PHP library: https://packagist.org/packages/packbackbooks/lti-1p3-tool
