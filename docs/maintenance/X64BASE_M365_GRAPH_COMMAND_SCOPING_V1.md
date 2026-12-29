# X64BASE M365 (Microsoft Graph) command -- scoping V1

- Status: BUILDING as AIF-199 (claim coordination/aif/AIF-199.claim). Rulings M-a..M-l APPROVED
  2026-12-10 (Derald: all as recommended, including the amended M-e and M-k). Slice S0
  landed with the MOODLE lane (AIF-197, PR 108). Slice S1 (USAGE, STATUS, AUTH, LOGOUT, ME)
  built 2026-12-12; see section 10. Grok reviewed the rulings 2026-12-09 (section 6.1).
- Date: 2026-12-09 (PT). Author: Claude (M365 design thread). Requested by: Derald.
- Origin: Grok's "minimal Graph command surface for the cmd_m365 stub" proposal, the
  coordinator's four concerns, and Derald's console output showing WEB and SMTP exist.
- Sibling lane: MOODLE command design (same shape, on top of WEB). Both lanes share one
  HTTP helper; names below are agreed with that thread.

## 1. What already exists (measured on Grimwood, ccode HEAD 7b0817911)

### 1.1 There is no `cmd_m365` stub. There is an unregistered `MS365` file-exchange command.

- `src/ms365/dot_talk_m365_integration.{hpp,cpp}` (1,074 lines) plus a duplicate header
  `include/dot_talk_m365_integration.hpp` and two tests
  (`tests/test_dot_talk_m365_integration*.cpp`).
- It defines `cmd_MS365` with verbs STATUS, SCAN, LIST INBOUND|OUTBOUND, EXPORT
  TABLE|RECORD|NOTES, IMPORT, ARCHIVE. It talks to **no Microsoft service**: it writes CSV,
  JSON and TXT files into a `DotTalk_Exchange` folder under the local OneDrive sync root and
  lets the OneDrive client move them.
- It is compiled only when `DOTTALK_COMPONENT_EXTERNAL` is on (DEVELOPMENT product,
  `src/CMakeLists.txt:285-287`) and **is never registered**: nothing outside `src/ms365`
  names `cmd_MS365` or `"MS365"`. So it is dead code today.

### 1.2 WEB (`src/cli/cmd_web.cpp`, 655 lines) -- what M365 would sit on

| Fact | Where | Consequence for M365 |
|---|---|---|
| HTTP is WinHTTP only; non-Windows prints "not implemented" | `http_request_bytes`, `#ifdef _WIN32` | Linux/WSL/mainframe ports have no HTTP at all |
| Methods GET and HEAD only; no request headers; no request body | `WinHttpSendRequest(... WINHTTP_NO_ADDITIONAL_HEADERS ... WINHTTP_NO_REQUEST_DATA ...)` | Graph needs `Authorization: Bearer`, JSON bodies, POST |
| Any status >= 400 becomes `HTTP error N`; the response body is dropped | status check before read loop | Graph's JSON error (code, message) is lost; can't tell consent from licence errors |
| Status code and content type are not returned to the caller | function returns bytes only | Can't detect 202 (sendMail) vs 200, or 401 (refresh) vs 403 |
| No timeouts set | default WinHTTP timeouts | A hung call blocks the REPL for minutes |
| URL path cracked without asking for `lpszExtraInfo` | `parse_url` | **Verify** the query string survives; Graph needs `?$top=` / `$select=` |
| **WEB never calls a network gate** | no `authorize_external_process`, no identity check | WEB GET/HEAD/FETCH reach the network with `DOTTALK_ALLOW_NETWORK` unset. SMTP, SFTP and NET EGRESS all gate. (Correction to the coordinator note, which assumed WEB already had the gate.) |

### 1.3 SMTP (`src/cli/cmd_smtp.cpp`) -- the precedent to copy

- Thin command over a Python helper (`tools/notify/smtp_probe.py`); the command never sees
  credentials. STATUS sits before the gates (reports presence, never secrets).
- Gates in order: identity `agent_permitted("host.shell")`, then
  `cli::security::authorize_external_process("SMTP", true)` (needs
  `DOTTALK_ALLOW_HOST_COMMANDS=1` and `DOTTALK_ALLOW_NETWORK=1`).
- Grammar: keywords first, `SUBJECT` last and read to end of line; body comes `FROM <file>`.

### 1.4 Token storage precedent

`bbs_token_dir()` (`src/cli/cmd_user.cpp:553-560`): `X64BASE_BBS_STATE` override, else
`%LOCALAPPDATA%\x64base\bbs\tokens`, else `$HOME/.local/share/x64base/bbs/tokens`. Files are
plain text. That is acceptable for a BBS token on a local daemon; it is **not** acceptable for
a Microsoft refresh token, which can read a person's mail for up to 90 days.

## 2. Answers to the four points

1. **Free-tool rule.** M365 is an **optional connector**, like SMTP, and is never part of the
   core teaching path or any curated regression. It builds only in the EXTERNAL component
   (DEVELOPMENT product), as the old MS365 code does. One softening: Graph also works with a
   **free personal Microsoft account** (outlook.com / hotmail.com) through the `common` or
   `consumers` authority, so a student without a school tenant can still try it at no cost.
   The client libraries (MSAL for Python, msal-extensions) are MIT.
2. **School tenants.** Correction to the "AUTH works, then 403" expectation: a tenant that
   blocks user consent usually stops the student **during sign-in**, on the consent page
   ("Need admin approval", for example AADSTS65001 or AADSTS90094), before any token exists.
   Microsoft's recommended setting allows user consent only for apps from **verified
   publishers** and low-impact permissions, and Mail.Read / Mail.Send are not low impact. A
   Graph **403** after sign-in means something else: no Exchange mailbox or licence,
   Conditional Access, or a missing scope. The command reports each case in plain words
   (section 5) and the docs tell students to ask their admin to approve the app or use a
   personal account.
3. **Order.** Read-only first: AUTH, ME, STATUS, LOGOUT, then LIST CAL. SEND comes last, after
   the token cache is proven. Each verb asks for its own scope only when first used
   (incremental consent), so a student whose tenant refuses Mail.Send can still use calendar.
4. **HTTP.** Reuse is right in spirit, but WEB's function can't carry Graph as is (1.2). The
   plan extracts one shared helper that WEB, M365 and MOODLE all call (section 4.2). Most of
   that cost is shared with the Moodle lane.

## 3. Design choice that matters most: who does OAuth

Microsoft's own docs say to use MSAL rather than hand-rolling the device-code and refresh
protocol. There is no public MSAL for C++. Options:

| | A. Python MSAL helper for tokens; C++ calls Graph (RECOMMENDED) | B. Python helper does everything | C. Native C++ OAuth over WinHTTP |
|---|---|---|---|
| Auth correctness | MSAL (official, maintained) | MSAL | Hand-rolled: device code, polling, refresh, cache, MSA vs AAD quirks |
| Refresh-token storage | msal-extensions: DPAPI (Win), Keychain (mac), libsecret (Linux) | same | Must write DPAPI code ourselves; nothing for Linux |
| Graph calls | Shared C++ http_client (also serves WEB, MOODLE) | Python `urllib` | Shared C++ http_client |
| Cross-platform today | Auth yes; Graph calls need the Linux branch of http_client | Yes | No |
| Precedent | SMTP shape for the secret part | SMTP shape exactly | none |
| Teaching value | Shows the engine making real REST calls | Engine is a launcher only | Most code to explain |
| Cost | Medium | Lowest | Highest, and riskiest |

**Recommendation A.** The secret-bearing, protocol-heavy part (sign-in, refresh, encrypted
cache) uses Microsoft's library. The engine only ever holds a short-lived access token in
memory. B is a fine fallback if Derald prefers the smallest first slice.

## 4. Architecture (option A)

### 4.1 Helper: `tools/m365/m365_token.py`

Runs in the project venv (`.venv312`) with `msal` (1.39.0 on PyPI 2026-09-17, MIT, Python
3.9+) and `msal-extensions` (MIT). Sub-commands:

| Call | Does | stdout | exit |
|---|---|---|---|
| `status` | Reads cache metadata only, no network | `account=<upn>` or nothing | 0 / 2 (no account) |
| `acquire --scopes "<s>"` | `acquire_token_silent` from cache, refreshing if needed | access token, one line | 0; 3 = interaction needed; 4 = consent refused |
| `login --scopes "<s>" [--authority <a>]` | Device-code flow; prints the verification URL and code to **stderr** (shown to the user), polls at the server's `interval`, 15-minute limit | nothing | 0 / 3 / 4 / 5 (declined or expired) |
| `logout` | Removes the account from the cache | nothing | 0 |

- Cache file: `%LOCALAPPDATA%\x64base\m365\msal_cache.bin` (override `X64BASE_M365_STATE`;
  POSIX fallback `$HOME/.local/share/x64base/m365/`). Encrypted with DPAPI on Windows.
- **Refuses** to fall back to a plaintext cache when the platform has no secure store, unless
  `DOTTALK_M365_ALLOW_PLAINTEXT_CACHE=1` is set (prints a warning when it is).
- Never prints a refresh token; never writes the access token to a file; the access token
  goes to stdout over a pipe, never on a command line.
- Scopes always include `offline_access` at login so a refresh token is issued.

### 4.2 Shared HTTP helper (agreed with the MOODLE thread)

- `src/cli/net/http_client.{hpp,cpp}`, namespace `cli::net`.
- `bool http_request(const HttpRequest&, HttpResponse&, std::string& err)`;
  `HttpRequest{method, url, headers, body, content_type, timeout_ms}`,
  `HttpResponse{status, content_type, body}`.
- Returns the body for every status, including 4xx/5xx, so callers can read the error JSON.
- Never prints or logs the `Authorization` header; redacts `token=`, `access_token=`,
  `wstoken=` query values in any error text.
- Windows: WinHTTP (as today) with explicit timeouts and the query string preserved.
  POSIX: libcurl (vcpkg, MIT-style licence) -- needed anyway for the WSL and mainframe ports.
- **Gates live in the calling command, not in the helper**: identity
  `agent_permitted("host.shell")`, then `authorize_external_process("<CMD>", true)`.
- WEB is moved onto the helper in the same slice, which also adds WEB's missing gate
  (WEB USAGE / DEFAULT / RETRO / OPEN stay outside the network gate; GET / HEAD / FETCH go
  behind it). That is a behaviour change for WEB and needs Derald's OK (ruling M-k).

### 4.3 `cmd_M365` (new file `src/cli/cmd_m365.cpp`)

1. Parse the verb. USAGE and STATUS run before any gate.
2. Gates (as SMTP).
3. For a network verb: get a token from the in-memory slot, else run `m365_token.py acquire`
   with that verb's scope; on exit 3 print "M365: sign-in needed for <scope>; run M365 AUTH".
4. Call Graph through `cli::net::http_request` with `Authorization: Bearer ...`.
5. On 401 once: drop the in-memory token, `acquire` again, retry once.
6. Parse JSON (the tree's existing JSON reader, to be confirmed at build time) and print.

## 5. Usage contract draft (house format, for `src/cli/cmd_m365.cpp`)

```
// @dottalk.usage v1
// owner: DOT|M365
// command: M365
// category: network
// status: experimental
// noargs: usage
// effect: network
// mutates: nothing-local
// usage-access: M365 USAGE
// summary:
//   Read your Microsoft 365 or personal Microsoft account (profile, calendar, later
//   mail and OneDrive) through Microsoft Graph. Optional connector; needs a Microsoft
//   account and network access.
//
// usage:
//   M365 USAGE
//   M365 STATUS
//   M365 AUTH [TENANT <common|organizations|consumers|tenant-id>]
//   M365 LOGOUT
//   M365 ME
//   M365 LIST CAL [DAYS <n>]
//   M365 LIST MAIL [TOP <n>]                                  (slice 3)
//   M365 LIST FILES [PATH <folder>]                           (slice 3)
//   M365 SEND FROM <body-file> TO <address> SUBJECT <text>    (slice 4)
//
// examples:
//   M365 STATUS
//   M365 AUTH
//   M365 ME
//   M365 LIST CAL DAYS 7
//
// notes:
//   M365 with no arguments shows usage.
//   USAGE and STATUS make no network request and need no permission.
//   AUTH uses the device-code sign-in: it prints a web address and a code; open the
//   address in any browser, enter the code, and sign in. The code lasts 15 minutes.
//   Each verb asks for its own permission the first time it is used:
//     ME: User.Read   LIST CAL: Calendars.Read   LIST MAIL: Mail.Read
//     LIST FILES: Files.Read   SEND: Mail.Send
//   School and work accounts: your organization may require an administrator to
//   approve this app before you can sign in ("Need admin approval"). Ask your IT
//   admin, or use a personal Microsoft account.
//   The sign-in is kept, encrypted, under %LOCALAPPDATA%\x64base\m365. This command
//   never prints or stores a password or token. LOGOUT removes the sign-in.
//   DAYS defaults to 7 (1 to 31). TOP defaults to 10 (1 to 50).
//   SEND does not fall back to SMTP; if you are not signed in, it says so and
//   names SMTP SEND as the alternative.
//   Set DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1 to enable.
//   Requires identity permission host.shell, as SMTP does.
//   ODBC remains the path for Excel, Access and DBeaver; M365 is for the
//   Microsoft 365 data itself.
//
// risk:
//   network_access: AUTH, ME, LIST, SEND
//   launches_external_process: python + tools/m365/m365_token.py
//   writes_filesystem: AUTH/LOGOUT (encrypted sign-in cache only)
//   sends_mail: SEND
//   mutates_table_data: no
//
// related:
//   SMTP
//   WEB
```

### 5.1 Graph calls (v1.0)

| Verb | Request | Notes |
|---|---|---|
| ME | `GET /me?$select=displayName,userPrincipalName,mail` | smoke test |
| LIST CAL | `GET /me/calendarView?startDateTime=..&endDateTime=..&$select=subject,start,end,location&$orderby=start/dateTime&$top=50` | header `Prefer: outlook.timezone="<Windows zone>"` so times print local |
| LIST MAIL | `GET /me/messages?$top=n&$select=receivedDateTime,from,subject,isRead&$orderby=receivedDateTime desc` | |
| LIST FILES | `GET /me/drive/root/children` or `/me/drive/root:/<path>:/children` | `$select=name,size,lastModifiedDateTime,folder` |
| SEND | `POST /me/sendMail`, JSON `{message:{subject, body:{contentType:"Text",content}, toRecipients:[...]}, saveToSentItems:true}` | success is **202** with an empty body |

### 5.2 Messages (structured, one line each)

| Situation | Message |
|---|---|
| Gate closed | `M365: refused -- set DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1` (from the shared gate) |
| No sign-in | `M365: not signed in; run M365 AUTH` |
| Scope not yet granted | `M365: this needs permission Calendars.Read; run M365 AUTH to grant it` |
| Consent blocked by tenant | `M365: your organization requires an administrator to approve this app (AADSTS<code>)` |
| 401 after one retry | `M365: sign-in expired or revoked; run M365 AUTH` |
| 403 | `M365: Graph 403 <graph error code> -- <graph message>` plus a hint (no mailbox / licence / policy) |
| 429 / 503 | `M365: Graph busy (<status>); retry after <Retry-After> s` (no automatic loop in slice 1) |
| Helper missing | `M365: helper not found; set DOTTALK_M365_HELPER or install tools/m365` |
| MSAL not installed | `M365: Python package msal is missing; pip install msal msal-extensions` |

## 6. Rulings (APPROVED 2026-12-10, all as recommended)

Derald approved every ruling below as recommended on 2026-12-10, including the M-e and M-k
amendments made after Grok's review. The Recommendation column is now the decision.

| # | Question | Recommendation |
|---|---|---|
| M-a | Command name | **M365**. Retire the unregistered MS365 file-exchange code (1.1) in the first code slice, keeping a note that its OneDrive-folder idea is superseded by LIST FILES and a later PUT FILE. |
| M-b | Where it builds | EXTERNAL component only (DEVELOPMENT product), like the old MS365 code. Not in EDUCATIONAL or the lean build. |
| M-c | Who does OAuth | Option A (section 3): Python MSAL helper for tokens, C++ for Graph calls. |
| M-d | Token cache | msal-extensions encrypted cache under `%LOCALAPPDATA%\x64base\m365\`; refuse plaintext unless explicitly allowed; access token in memory only. |
| M-e | App registration and client ID | Derald registers one multi-tenant **public client** app (Entra admin centre, "Allow public client flows" = Yes, supported accounts = any organization + personal), and commits its **client ID** (not a secret) in config, overridable by `DOTTALK_M365_CLIENT_ID` so a school can use its own registration. Default authority `common`. Publisher verification (needs a Microsoft Partner Network ID) is a later step that helps school consent. **Amended after Grok's review:** the user page and the dev manual say plainly that the client ID is a public identifier, visible to anyone who reads the source, and that this is normal for a public client: it names the app, grants nothing by itself, and every sign-in still needs the user's own account and consent. Anyone who wants their own app can register one and set `DOTTALK_M365_CLIENT_ID`. |
| M-f | Scopes | Incremental: `User.Read offline_access` at AUTH; each verb adds its own scope on first use. Never ask for write scopes until SEND ships. |
| M-g | Gates | Same as SMTP: STATUS and USAGE before gates; everything else needs host.shell plus the two env switches. |
| M-h | SEND with no token | **No silent SMTP fallback** (Grok proposed one). Sending through a different account than the user asked for is a surprise. Refuse and name SMTP SEND. |
| M-i | Output | Console text in slices 1-4. Later: `LIST ... INTO <table>` writes an x64 table (dogfood). |
| M-j | Platforms | Windows first. Linux/WSL once the shared http_client has its libcurl branch (shared with MOODLE and the mainframe lane). |
| M-k | WEB behaviour change | Put WEB GET/HEAD/FETCH behind the network gate when WEB moves to the shared helper. This will refuse WEB GET on machines without `DOTTALK_ALLOW_NETWORK=1`; scripts that use it need the switch. **Amended after Grok's review (the change must not be silent):** (1) the refusal text names the fix in one line: `WEB GET: network is off -- set DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1 (changed in <release>; see release notes)`; (2) the release notes and CHANGELOG of the first release that moves WEB carry a "Breaking change" entry naming the two switches; (3) the WEB usage contract gains a note line saying GET/HEAD/FETCH need the switches; (4) the user-manual WEB page gets a short migration note. A one-time warning that still lets the call through was considered and **not** recommended: a gate that warns and then allows is not a gate, and the measured exposure is small. **Measured 2026-12-09:** no `.dts`, `.prg`, `.ps1`, `.py` or `.txt` script in the ccode tree calls WEB GET, HEAD or FETCH; the only hits are generated help, metadata and command-reference copies of WEB's own usage text, which regenerate from the contract. So the break reaches only users' own scripts, which the release note covers. |
| M-l | Status label | `experimental` until AUTH, ME and LIST CAL are proven live on both a personal account and Derald's Northwood school account. |

### 6.1 Outside review: Grok (relayed by Derald, 2026-12-09)

Advice only; the rulings still await Derald's decision. Review of the doc at commit
f28a297a8, no code and no runs.

| Ruling | Grok's verdict | Grok's reason (condensed) | Change made |
|---|---|---|---|
| M-a | Agree | Clear name; retiring the dead MS365 code is correct | none |
| M-b | Agree | Keeps educational and lean builds free of a cloud connector | none |
| M-c | Agree | MSAL is the maintained path; hand-rolled OAuth not worth the cost | none |
| M-d | Agree | Encrypted cache, memory-only access token, plaintext refused | none |
| M-e | Agree, with a note | Committed client ID becomes a public identifier; docs should say so | M-e amended |
| M-f | Agree | Incremental consent is the right teaching and consent model | none |
| M-g | Agree | Matches SMTP gate order | none |
| M-h | Agree | Clear refusal naming SMTP SEND beats a surprise fallback | none |
| M-i | Agree | Console first, INTO later | none |
| M-j | Agree | Windows first matches WEB's current limit | none |
| M-k | Concern | Gating WEB breaks scripts that lack `DOTTALK_ALLOW_NETWORK=1`; needs a migration note or one-time warning | M-k amended: refusal names the fix, release-note breaking-change entry, contract note, manual note; warn-then-allow not adopted (reason in M-k); exposure measured |
| M-l | Agree | Prove on personal and school accounts before leaving experimental | none |

## 7. Slices (after rulings)

| Slice | Content | Proof |
|---|---|---|
| S0 | Shared `cli::net` http_client; WEB moved onto it and gated (shared with MOODLE lane, one owner) | unit tests against a local test server; WEB GET/HEAD/FETCH unchanged output with gate open |
| S1 | `m365_token.py` + `cmd_m365.cpp` USAGE, STATUS, AUTH, LOGOUT, ME | helper tests with MSAL mocked; live ME on Derald's personal account |
| S2 | LIST CAL | live run; time zone check |
| S3 | LIST MAIL, LIST FILES | live run; school-tenant consent behaviour recorded honestly |
| S4 | SEND | live send to Derald only; 202 handling |
| S5 | `INTO <table>` | spec in the regression registry (explicit-run, needs network) |

Docs at each slice: dev manual section (near dev-37), one user-manual page under optional
connectors, one row in the website matrix (tag: manual), CMDHELPCHK picks up the contract.

## 8. Not in scope

- Any Microsoft service besides Graph v1.0; any app-only (daemon) permissions or client
  secrets; Copilot / MCP exposure (a separate later package, does not change M365 verbs);
  changes to the ODBC driver.

## 9. Sources checked 2026-12-09

- Microsoft identity platform device authorization grant:
  https://learn.microsoft.com/en-us/entra/identity-platform/v2-oauth2-device-code
- Configure user consent (default vs verified-publisher policy):
  https://learn.microsoft.com/en-gb/entra/identity/enterprise-apps/configure-user-consent
- MSAL for Python on PyPI: https://pypi.org/project/msal
- msal-extensions on PyPI: https://pypi.org/project/msal-extensions
- Source read on Grimwood: `src/cli/cmd_web.cpp`, `src/cli/cmd_smtp.cpp`,
  `src/cli/cmd_net.cpp`, `src/cli/cmd_user.cpp`, `src/ms365/*`, `src/CMakeLists.txt`,
  `CMakeLists.txt`.

## 10. Slice S1 as built (2026-12-12 PT)

- Files: `src/cli/cmd_m365.cpp` (registered beside MOODLE, EXTERNAL component only),
  `dottalkpp/tools/m365/m365_token.py` (helper under the product's TOOLS slot, so it ships
  with the product), `dottalkpp/tools/m365/m365_app.json` (public client ID + tenant),
  `dottalkpp/tools/m365/test_m365_token.py` (ctest `m365_token_helper_test`, offline).
  Retired: `src/ms365/`, `include/dot_talk_m365_integration.hpp`, two unbuilt tests.
- App registration: "x64base Dottalkpp", client ID `1d547f4e-f063-4165-a0e2-4ddb06fa406b`,
  registered by Derald in his own Default Directory (personal Microsoft account). Supported
  account types: work, school and personal. Portal settings it needs: Authentication >
  Mobile and desktop applications (redirect URI
  `https://login.microsoftonline.com/common/oauth2/nativeclient`), and "Allow public client
  flows" = Yes. Both were set by the owner on 2026-12-12 PT (screenshots of the redirect
  entry: `labtalk/proofs/runs/20261212_m365_app_registration/`). Without them Microsoft
  answers AADSTS70002, which the helper reports as exit 9 with that fix.
- How the app was registered (owner, Entra admin centre, 2026-12-12 PT), for anyone who
  registers their own and sets DOTTALK_M365_CLIENT_ID:
  1. App registrations > New registration; name it; supported account types = accounts in
     any organizational directory and personal Microsoft accounts; the redirect URI can be
     left blank here.
  2. Copy the Application (client) ID into `m365_app.json` (or DOTTALK_M365_CLIENT_ID).
  3. Authentication > Add a platform > Mobile and desktop applications > tick the
     nativeclient URI above.
  4. Authentication > Settings > "Allow public client flows" = Yes.
  5. No client secret or certificate. The API permissions tab needs nothing beyond the
     User.Read entry Entra adds by default: the command asks for each Graph permission at
     sign-in (User.Read, then Calendars.Read, Mail.Read,
     Files.Read, Mail.Send through AUTH FOR ...).
- Publisher verification: an app registered by a personal Microsoft account can never be
  publisher-verified (it needs a work-account registration, a Microsoft AI Cloud Partner
  Program business account and a DNS-verified domain). It is free. Without it, users in other
  organizations can still consent to basic sign-in and profile read (User.Read, so S1 works
  unless a school turns user consent off entirely); later scopes (calendar, mail, files) will
  need the school's admin approval. Personal accounts are unaffected.
- Helper exit codes: 0 ok, 1 error, 2 no account, 3 interaction needed, 4 admin approval
  needed, 5 declined or expired, 6 no client ID, 7 msal missing, 8 no secure store
  (plaintext refused unless DOTTALK_M365_ALLOW_PLAINTEXT_CACHE=1), 9 app registration
  incomplete (AADSTS70002).
- Environment: DOTTALK_M365_PYTHON (else DOTTALK_SMTP_PYTHON, else python/python3),
  DOTTALK_M365_HELPER, DOTTALK_M365_CONFIG, DOTTALK_M365_CLIENT_ID, DOTTALK_M365_TENANT,
  X64BASE_M365_STATE.
- MSAL adds openid, profile and offline_access itself and refuses them if passed, so the
  helper strips them from any scope list.
- Windows proof (2026-12-12 PT, owner on Grimwood, PR 113 merged): `M365 AUTH` signed in
  with the device code and `M365 ME` returned the profile through Graph:
  `labtalk/proofs/runs/20261212_m365_s1_windows.txt`. Still open for M-l: a school account.
- App registration evidence (owner screenshot, redacted crop: Mobile and desktop platform,
  nativeclient redirect URI): `labtalk/proofs/runs/20261212_m365_app_registration/`.
- Proof: `labtalk/proofs/runs/20261212_m365_s1_cloud.txt` (Linux). Gates, refusals, the
  plaintext refusal and a live call to Microsoft (AADSTS70002 before the toggle) are proven
  there. A completed sign-in and `M365 ME` wait for the toggle and a Windows run (M-l).

## 11. Slice S2 as built (2026-12-12 PT)

- Verbs: `M365 AUTH FOR CAL` asks for User.Read plus Calendars.Read (incremental consent,
  ruling M-f); `M365 LIST CAL [DAYS n]` lists the next n days (1 to 31, default 7).
- Graph call: `GET /me/calendarView` with startDateTime/endDateTime in UTC,
  `$select=subject,start,end,location,isAllDay,showAs,isCancelled`, `$orderby=start/dateTime`,
  `$top=50`. `@odata.nextLink` is followed up to 200 events; a nextLink that does not start
  with the Graph base is refused, so the bearer token never leaves Graph.
- Output: one line per event in local time, `Mon 12-14  09:00-10:00  subject  (location)`,
  all-day events as `all day`, flags `[free]`, `[tentative]`, `[oof]`, `[cancelled]`. Newlines
  in a subject are flattened.
- Tokens: the engine keeps one in-memory access token per scope set, so a LIST CAL token
  and the ME token live side by side; `M365 STATUS` lists each; `M365 LOGOUT` wipes all.
- Missing consent: when the silent acquire for Calendars.Read needs interaction (AADSTS65001
  on a silent call, helper exit 3), the command says to run `M365 AUTH FOR CAL`. During an
  interactive login the same code means the user declined, so the helper now classifies it by
  context (exit 3 silent, exit 4 interactive). Admin-consent codes 90094, 90095, 650056 map to
  exit 4.
- Test server: `dottalkpp/tools/m365/fake_graph.py` serves a fake Graph on loopback and doubles
  as a fake helper. `DOTTALK_M365_GRAPH_BASE` points the engine at it and is honoured only for a
  loopback host; any other value is ignored with a message.
- Proof: `labtalk/proofs/runs/20261212_m365_s2_cloud.txt` (Linux, fake Graph). A live run on
  Grimwood (`M365 AUTH FOR CAL`, then `M365 LIST CAL`) is the next check; a school account
  still waits for M-l.
- Windows proof (2026-12-13 PT, owner on Grimwood): AUTH FOR CAL added Calendars.Read and
  LIST CAL listed 3 live events; `labtalk/proofs/runs/20261213_m365_s2_windows.txt` (redacted).
  It found a dropped connection during the device-code poll; the helper now resumes polling
  with the same code (up to 3 times, while the code is valid).

## 12. Slice S3 as built (2026-12-13 PT)

- Verbs: `M365 AUTH FOR <CAL|MAIL|FILES> ...` (one or more words, each adds its scope to
  User.Read); `M365 LIST MAIL [TOP n]` (1 to 50, default 10); `M365 LIST FILES [PATH folder]`.
- LIST MAIL: `GET /me/mailFolders/inbox/messages?$top=n&$select=receivedDateTime,from,subject,
  isRead,hasAttachments&$orderby=receivedDateTime desc`. Change from section 5.1: the Inbox, not
  `/me/messages`, which mixes Sent and Archive into "list mail". Headers only; no body or preview
  is requested. Line: `* Sun 12-13 08:05  sender  subject  [attachment]` (`*` = unread; sender
  name, else address).
- LIST FILES: `GET /me/drive/root/children` or `/me/drive/root:/<path>:/children`, `$select=name,
  size,lastModifiedDateTime,folder,file`, `$top=200`, next links followed up to 500 items, sorted
  folders first then by name. PATH is the rest of the line (names may contain spaces; outer quotes
  and slashes are dropped), each name percent-encoded. Refused: `.` or `..`, a name ending in a
  space or dot, control characters, and `\ : * ? " < > |` (OneDrive's own forbidden set).
- Consent hint is now table-driven: a silent acquire that needs interaction names the verb's
  permission and the matching `M365 AUTH FOR <word>`.
- Test server: `fake_graph.py` gained an Inbox, OneDrive folders (two-page root, a spaced path,
  a 403 folder, a folder whose next link points off-host) and `FAKE_M365_DENY_SCOPES` for the
  consent hint. This also covers the two S2 paths that were only code-reviewed (403 and the
  off-base next link).
- Proof: `labtalk/proofs/runs/20261213_m365_s3_cloud.txt` (Linux, fake Graph). Live check on
  Grimwood next (done, below). School accounts: ON HOLD until the owner has the school's permission to try one;
  Mail.Read and Files.Read are expected to need the school admin's approval (section 10).
- Windows proof (2026-12-13 PT, owner on Grimwood, ddbcdf13 Debug): AUTH FOR MAIL FILES granted
  both scopes in one sign-in; LIST MAIL listed 10 Inbox headers and LIST FILES 93 OneDrive items;
  `labtalk/proofs/runs/20261213_m365_s3_windows.txt` (counts and line shapes only). Cosmetic fix
  from it: the folder item count moved out of the size column to "(n items)" after the name.

## 13. Slice S4 as built (2026-12-13 PT)

- Verb: `M365 SEND FROM <body-file> [TO <address>] SUBJECT <text to end of line>`, the same
  keyword order as `SMTP SEND` (SUBJECT last, no quoting). `M365 AUTH FOR SEND` grants Mail.Send,
  the only write scope M365 asks for (ruling M-f: none before SEND).
- Graph call: `POST /me/sendMail` with `{message:{subject, body:{contentType:"Text", content},
  toRecipients:[one]}, saveToSentItems:true}`; success is 202 with an empty body, reported as
  "accepted by Microsoft" (queued, not a delivery receipt). The 401 retry is kept: a 401 means the
  request was not processed.
- TO: one address (no lists, commas or semicolons). Default: the signed-in account's own address,
  read from `/me` (`mail`, else `userPrincipalName`), so "send to myself" needs no typing.
- Body: a plain-text file, at most 128 KB, no NUL bytes, a UTF-8 BOM dropped. Not UTF-8: on Windows
  it is read as the ANSI code page (house rule MW1); elsewhere bad bytes become U+FFFD, and the
  result line says which. SUBJECT: at most 255 characters, no control characters.
- Ruling M-h: no SMTP fallback. Any failure prints the Graph error and "not sent. No fallback is
  tried; SMTP SEND can send through a configured mail server instead."
- Test server: `fake_graph.py` answers `POST /me/sendMail` (checks the JSON shape and one
  recipient, 202, optional `FAKE_M365_SENT_LOG`), and 403 ErrorSendAsDenied for
  blocked@example.com.
- Proof: `labtalk/proofs/runs/20261213_m365_s4_cloud.txt` (Linux, fake Graph). Live check: a send
  from the owner to his own address only (section 7), on Grimwood.

## 14. Slice S5 as built (2026-12-13 PT)

- Verbs: `M365 LIST CAL [DAYS n] INTO [<table>]`, `M365 LIST MAIL [TOP n] INTO [<table>]`,
  `M365 LIST FILES INTO [<table>] [PATH folder]` (INTO before PATH, which reads to end of line).
  INTO alone uses M365CAL, M365MAIL or M365FILES; a name is letters, digits and `_`, starting
  with a letter, at most 30. With INTO the command prints one summary line, not the rows.
- Where: `DATA/m365/<TABLE>.dbf`, x64 flavour. `/dottalkpp/data/m365/` is in `.gitignore`: the
  rows are the user's own mail, calendar and file names, and `data/dbf` is tracked (same reason the
  LMS pulls use `data/lms/`). Open with `USE <the path printed>`.
- Shape: `SCHEMAS/m365/M365CAL|M365MAIL|M365FILES.schema.json` (schema_json_v1), the single source.
  `DDL CREATE DBF X64 ... FROM` on each file yields the same field descriptors as the table M365
  writes (checked 2026-12-13). Every table has PULLED_AT (UTC) and the Graph id. CAL: SUBJECT,
  STARTAT, ENDAT, ALLDAY, LOCATION, SHOWAS, CANCELLED. MAIL: RECEIVED, FROMNAME, FROMADDR, SUBJECT,
  ISREAD, HASATTACH (never a body). FILES: FOLDER, NAME, ISFOLDER, SIZE, CHILDREN, MODIFIED.
- Replace rule (snapshot, like the Canvas pulls): an existing `<TABLE>.dbf` in `DATA/m365/` is
  replaced only when its fields are exactly the schema's, it is not open in any work area, and no
  other file shares its name (an index, say); otherwise it refuses and names ERASE or CLOSE.
- Writer: the engine's own `dbf_create::create_dbf` + `DbArea` + `append_fenced` + `writeCurrent`,
  the same calls as `cli::lms::write_table`. Kept in `cmd_m365.cpp` for now so the Canvas lane's
  shared writer is not changed under it; folding both into one helper is a later tidy-up.
  Character fields are cut at the field length on a UTF-8 character boundary.
- Proof: `labtalk/proofs/runs/20261213_m365_s5_cloud.txt` (Linux, fake Graph). Live check on
  Grimwood: counts only, the tables stay on the owner's disk.

## 15. Browser sign-in as built (AIF-216, 2026-12-28 PT)

- `M365 AUTH` now signs in through this machine's browser: authorization code with PKCE, by
  MSAL's `acquire_token_interactive`. `M365 AUTH DEVICE` keeps the device code of slice S1, for a
  machine without a browser. This replaces "AUTH uses the device-code sign-in" in sections 5 and 10.
- Why: a device code signs in whoever asked for it, so an attacker can send one to a victim.
  Microsoft advises organizations to block that flow
  (https://learn.microsoft.com/entra/identity/conditional-access/policy-block-authentication-flows,
  read 2026-12-28 PT). The browser's answer can come back only to this machine.
- `prompt=select_account`: the browser asks which account, so it never signs in the wrong one unasked.
- The registration needs one more address: Authentication > Mobile and desktop applications >
  `http://localhost`. MSAL picks a free port; Entra ignores the port for localhost. "Allow public
  client flows" is needed only for DEVICE. No secret.
- **Without that address** Microsoft shows AADSTS50011 on its own page and never sends the browser
  back, so the helper would wait five minutes for nothing. It says so before it opens the browser and
  names AUTH DEVICE. If the error does come back (50011 or 500113) it is exit 9, with the fix.
- Not finished in five minutes, or cancelled: exit 5.
- Proof: `test_m365_token.py`, which runs the real MSAL against a pretend sign-in server on
  loopback (PKCE, a foreign answer, cancel), and `docs/manuals/user/proofs/user_m365_v1.console.txt`
  (Linux). Owed: one Windows run against Microsoft, after the owner adds the address.
- Who: the owner asked for an Entra showcase on 2026-12-28 PT and accepted its plan. Claude
  found the problem while planning it, and built this.
