# The staff door: a real sign-in in front of the boat company's pay slips (AIF-216)

Status: **candidate**, practice mode built and tested on Linux and Windows on 2026-12-28 PT. The real door, with Microsoft Entra, is
written but has never talked to Microsoft. Local only.

Oregon Rain Forest LLC, our made-up boat builder, already has a rule about pay: you see your own slip, and the controller
and the general manager see everyone's. Its viewer asks who you are and believes whatever you type. `PEOPLE.md` says it
plainly: "A rule is not a lock." This is the lock.

Two jobs, done by two systems:

| Question | Who answers |
| --- | --- |
| Who are you? | the sign-in service: Microsoft Entra, or the practice service |
| What may you see? | our own `PEOPLE` table, with the same rule as before (`may_see_pay` in `company_kit/payslip.py`) |

![Noor opens the slip; Greta is signed in and still refused](practice.png)

## Try it, without any account

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 -m pip install -r .\src\labtalk\staff_door\requirements.txt
& $py12 .\src\labtalk\staff_door\cli.py practice
```

Open <http://localhost:5002>. It needs the year of data, which `run_orf.ps1` makes; without it the door says so.

Everybody in practice mode is made up, and there are no passwords. Try these:

1. Sign in as **Noor Tamsett** and open Noor's slip. It opens.
2. Sign in as **Greta Stonwick**, Noor's boss. Greta is properly signed in, and refused.
3. Sign in as **Tobias Dunlark**, the controller. It opens, because of the job in our table.
4. Sign in as **Emeric Sallowfield**. The season is over and the account is switched off, so there is no sign-in at all.
5. Sign in as **Quill Avendale**, who is in the directory but does not work here. We know who it is, and nothing opens.

Then sign in as Greta and pick something else under "What do you hand to the door?". Each one is a way to cheat.

## What the door checks

The sign-in service hands the door a signed note (its real name is an ID token). Anyone can read a note and anyone can
change one. So the door asks, in this order:

| Question | What it stops |
| --- | --- |
| Does the signature fit? | a changed name, or a note somebody wrote and signed themselves |
| Was it made for this door? | a real note that was made for another app |
| Does it come from our own directory? | a real person from another company |
| Is it still good? | yesterday's note |
| Does it answer the sign-in we just started? | a note copied from somebody else's sign-in |
| Does it name a person by permanent ID? | a note about nobody |

The person is found by the directory's permanent ID, never by name or email address: those can change and be given to
somebody else. Microsoft [says the same](https://learn.microsoft.com/entra/identity-platform/claims-validation).
The checks are in `src/labtalk/staff_door/note.py`, about 40 lines, written to be read.

## With real Entra

Not run yet. It needs an app registration of its own, "Oregon Rain Forest (sample)", for **this directory only**, with the
address `http://localhost:5002/answer` under Mobile and desktop applications. No secret is needed. Then:

```text
cli.py set-up
cli.py open
```

`set-up` asks for the directory's ID, the app's ID and the object IDs of the four made-up workers (P09, P07, P02 and P14),
one by one. To give one more person a badge: `cli.py badge P05 <object id>`.

These IDs are kept in `%LOCALAPPDATA%\x64base\staff_door\door.json`, outside the repository. Keep them out of screenshots.

- Both doors use port 5002, so only one can be open at a time. The real door takes its keys only from Microsoft's address,
  so it never believes a note from the practice service.
- `common` and the other "any Microsoft account" words are refused.

## What it does not protect

- **The file.** Anyone who can open the year's SQLite file can still read the pay table. A lock on the front door does not
  help when the back wall is missing.
- **A page that is already open.** Switching off an account stops the next sign-in. A page that is signed in keeps working
  until its note runs out, about an hour, or until the door restarts.
- **The network.** It answers on this machine only, without HTTPS. It is a teaching tool, not a way to publish pay slips.

## Tests

```text
python labtalk/staff_door/tests/test_staff_door.py -v
```

They take under ten seconds and need no network. Every check is also switched off once, to see that the bad note then gets
in: that proves the check does the work. The same three people get the same three answers here and in today's viewer.
Last runs: `20261228_staff_door_practice_cloud.txt` and
`20261228_staff_door_practice_windows.txt` in `labtalk/proofs/runs/`.

## Where things are

| File | Does |
| --- | --- |
| `src/labtalk/staff_door/app.py` | the door: sign in, ask, open or refuse |
| `src/labtalk/staff_door/note.py` | the note and its checks |
| `src/labtalk/staff_door/slips.py` | the boat company's own viewer, unchanged |
| `src/labtalk/staff_door/practice.py` | the pretend sign-in service and the bad notes |
| `src/labtalk/staff_door/settings.py`, `cli.py` | the real door's settings, and the commands |

## Credits

Derald asked for it. Claude (Anthropic) planned, wrote and tested it. It uses Flask, Requests, PyJWT and cryptography.
Microsoft and Entra are Microsoft's names; this project is not affiliated with Microsoft.
