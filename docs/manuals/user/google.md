---
page_id: USER-GOOGLE-01
title: Putting an app's dates on your Google Calendar (GOOGLE)
audience: DotTalk++ users who want dates from a table on their own Google Calendar
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M2
last_verified: 2027-01-01
runtime_scope: "Linux cloud container (g++ 13, libcurl), DEVELOPMENT build of development 8e0555c9 + AIF-223, against a stand-in server with made-up data. Not run against Google itself, and not run on Windows."
proofs:
  - ../../../labtalk/proofs/runs/20270101_google_e2e_cloud.txt
---

# Putting an app's dates on your Google Calendar (GOOGLE)

`GOOGLE` signs you in to Google through your browser and copies the events of a
table to a calendar on your account. It makes that calendar itself. It cannot
see or change your other calendars.

It is **experimental** and optional. Every command on this page was run against
a stand-in server that comes with the tree, not yet against Google.

## 1. Once, at Google

You need a client: the name your copy of DotTalk++ signs in with. It is free.
You make it, so nobody else's app stands between you and your calendar.

1. Open <https://console.cloud.google.com/projectcreate>, name the project (for
   example `DotTalk`), and press **Create**.
2. Open <https://console.cloud.google.com/apis/library/calendar-json.googleapis.com>,
   check that your project is chosen at the top, and press **Enable**.
3. Open <https://console.cloud.google.com/auth/branding>. If it says it is not
   configured yet, press **Get started** and fill in a name and your address.
   Under **Audience** choose the one that fits:
   - **Personal**, where it is offered: only the account that makes it can sign
     in, with no time limit. It can't be changed later.
   - **External**: then add each person under **Audience > Test users**. Each
     sign-in ends after 7 days.
   - **Internal**: only people of your own Workspace organization.

   Press **Next**, give a contact address, accept the policy, and press
   **Create**.
4. Open <https://console.cloud.google.com/auth/clients>, press **Create client**,
   choose **Desktop app**, press **Create**, and download the JSON file there
   and then.

Keep that file out of shared folders and out of git.

## 2. Once, on this computer

Turn on the two network switches in the window that starts DotTalk++:

```powershell
$env:DOTTALK_ALLOW_HOST_COMMANDS = '1'
$env:DOTTALK_ALLOW_NETWORK = '1'
```

Then, at the dot prompt, logged in as yourself (`USER LOGIN <member>`):

```text
GOOGLE CLIENT SET FROM C:\Users\me\Downloads\client_secret.json
GOOGLE AUTH FOR CAL
GOOGLE ME
```

Your browser opens at Google. Leave the calendar box ticked. The console then
says who signed in:

```text
GOOGLE AUTH: signed in as sample.person@example.com
GOOGLE AUTH: calendar permission given (only calendars GOOGLE makes itself)
```

## 3. Send a table

The table needs three fields. Three more are used when they are there.

| Field | Holds |
| --- | --- |
| `EVKEY` | a value that names the event and never changes |
| `TITLE` | what the calendar shows |
| `STARTS` | a date, or a date and time |
| `ENDS` | the last day, or the end time. Without it: one day, or one hour |
| `PLACE` | where |
| `NOTE` | anything else (a C field) |

`STARTS` and `ENDS` may be `D`, `T` or `C` fields. In a `C` field write
`2027-02-14` or `2027-02-14 18:30`. Times are this computer's local time.

Look first. `CHECK` sends nothing:

```text
USE GEVENTS
GOOGLE PUT CAL CHECK CALENDAR Garden club
```

Then send:

```text
GOOGLE PUT CAL CALENDAR Garden club
GOOGLE PUT CAL: Garden club (new calendar): 3 added, 0 changed, 0 removed, 0 already right
```

Run it again whenever the table changes. New rows are added, changed rows are
changed, and an event whose row is gone is removed. Without `CALENDAR` the
calendar is named `DotTalk++`.

- An event you type in Google yourself is left alone.
- Two tables can share one calendar.
- If one row is wrong, nothing is sent, and the message names the row.
- If the table has no rows, nothing is removed unless you add `EMPTYOK`.
- `SET FILTER` counts: a row it hides is a row that is gone.

`GOOGLE LIST CAL CALENDAR Garden club` shows what is on that calendar now.

An app made from a solution file can do this from a button. The case calendar does:
`.\solution.run.ps1 case_calendar -Google`. See "A Google calendar" in
[the guide to solutions](../../../dottalkpp/data/systems/solutions/README.md).

## 4. Leave

`GOOGLE LOGOUT` ends the sign-in at Google and removes it here. The calendar
stays; delete it in Google Calendar if you don't want it. You can also see and
remove the sign-in at <https://myaccount.google.com/connections>.

## 5. When it says no

| Message | What to do |
| --- | --- |
| `network is off` | set the two switches of part 2 |
| `no client yet` | part 1, then `GOOGLE CLIENT SET FROM` |
| `access_denied` | you pressed Cancel, or your address is not under Test users |
| `admin_policy_enforced` | the organization's administrator has to allow the app |
| `invalid_grant` | the sign-in ran out (7 days in Testing mode): `GOOGLE AUTH` |
| `accessNotConfigured` | step 2 of part 1: enable the Google Calendar API |

## 6. What goes where

`PUT CAL` sends the titles, places, notes and times of the table to Google.
Don't send what the calendar's owner may not store there. The client and the
sign-in are kept under `%LOCALAPPDATA%\x64base\google`, encrypted for your
Windows user. Tokens are never printed.
