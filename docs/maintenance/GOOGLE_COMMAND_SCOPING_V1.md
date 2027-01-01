# GOOGLE: a Google plug-in for our apps (AIF-223)

Status: first slice built (sign-in and calendar). Lane `google_command`.
Agent: Claude. Asked by the owner on 2026-12-31 PT: the app needs its own
plug-in for a Google interface.

## What was already there

| Piece | Where | Used here |
| --- | --- | --- |
| Browser sign-in for a desktop program: PKCE, state, one-shot listener on 127.0.0.1 | `src/cli/lms/lms_oauth.cpp`, written for `CANVAS LOGIN` (AIF-198) | yes, unchanged |
| Random values and SHA-256 from libsodium | `lms_oauth.cpp`, `src/security/token_crypto.cpp` | yes |
| Small secret files: DPAPI on Windows, mode 0600 elsewhere | `lms_core.cpp` `save_protected` | yes |
| One HTTP client, with secrets kept out of error text | `src/cli/net/http_client.hpp` | yes |
| Identity and network gates, event log | `lms_core.cpp` | yes |
| `M365 AUTH` | `src/cli/cmd_m365.cpp` and a Python helper with MSAL | the words and the shape, not the helper |

`M365` needs Python because Microsoft's own library does the sign-in. Google's
answer for a desktop program is plain OAuth with PKCE, which the engine can
already do, so `GOOGLE` has no helper and nothing to install.

## Google's rules that shape it

Read on 2026-12-31 PT and 2027-01-01 UTC.

- A desktop app signs in through the person's own browser with a loopback
  address and PKCE. The copy-a-code way is gone.
  <https://developers.google.com/accounts/docs/OAuth2InstalledApp>
- Permissions can't be added to an earlier desktop sign-in, and a person may
  leave some boxes empty. So `AUTH` asks for everything at once and reads back
  what was given. Same page.
- `calendar.app.created` lets an app make its own calendars and change events on
  those only. It covers `calendars.insert`, `events.insert` and `events.list`.
  <https://developers.google.com/calendar/api/auth>
- An event may bring its own id: a to v and 0 to 9, 5 to 1024 long.
  <https://developers.google.com/workspace/calendar/api/v3/reference/events/insert>
- Sending mail (`gmail.send`) is a sensitive permission. Reading mail is a
  restricted one, with a stricter review.
  <https://developers.google.com/workspace/gmail/api/auth/scopes>
- Who may sign in is a setting of the app at Google. Personal: only the account
  that made it, no time limit. Testing: up to 100 named people, and each
  sign-in ends after 7 days.
  <https://support.google.com/cloud/answer/15549945>
- An organization's administrator can block an app or must allow it first.
  <https://knowledge.workspace.google.com/admin/apps/control-which-apps-access-google-workspace-data>

## Choices made in this slice

All of these are Claude's, open to the owner.

- **G-a. One engine command, not code in one app.** Any app, script or form step
  can call it.
- **G-b. The client is the user's own file, never in the repo.** `CLIENT SET FROM`
  keeps the id and the secret and ignores the web addresses in the file, so a
  changed file can't send a sign-in elsewhere.
- **G-c. Smallest permission first.** `calendar.app.created` and nothing wider.
  `GOOGLE` cannot see a person's other calendars.
- **G-d. The table is the truth.** `PUT CAL` makes the calendar match the rows.
  An event's id comes from the table's name and `EVKEY`, so a second run changes
  nothing and a stopped run is finished by running it again.
- **G-e. Each table owns its events.** They carry the table's name in a private
  property. Two tables can share a calendar, and an event a person typed in
  Google is left alone. The first version lacked this, and a test run with a second
  table removed the first table's events.
- **G-f. An empty table removes nothing** unless `EMPTYOK` is given, because an
  open filter or a wrong table looks the same as "no events".
- **G-g. The access token stays in memory.** Only the refresh token is on disk.

## Not in it

- A change a person makes in Google to one of our events stays until the row
  changes. Nothing is read back into the table.
- The list of calendars is kept on the computer that made them. Another computer
  makes its own calendar of the same name.
- No repeating events, guests or reminders of their own.
- `NOTE` from a memo field.

## What could come next

Order not decided by the owner. Recommended, smallest permission first:

1. done: the word `calendar` in the solution file, so an app's own button runs
   `PUT CAL` (`dottalkpp/data/systems/solutions/README.md`)
2. `GOOGLE SEND`, mail from one's own Gmail (`gmail.send`). `SMTP` sends mail today
3. reading one's own calendar into a table (`calendar.events.readonly`)
4. reading mail or Drive (restricted; only if an app needs it)

## Tests

`dottalkpp/tools/google/google_e2e.py` drives the real `dottalkpp` against
`fake_google.py`, a server on this machine that checks the client, PKCE, the
redirect address, permissions and event ids. ctest name: `google_e2e`. It shows
that our side keeps to the rules as we read them. It does not show that Google
agrees: that needs one run with a real account.
