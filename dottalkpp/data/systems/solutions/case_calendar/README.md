# Case calendar

For a volunteer advocate: somebody a court asks to speak up for children in a case. Visits, court days, reports that are due and
meetings with the supervisor, for all cases in one list. Everything in the example is made up.

```powershell
cd D:\code\ccode
.\solution.run.ps1 case_calendar
```

## Before the first real day goes in

**Ask the program first.** What an advocate learns is confidential by law in many places (in Oregon, ORS 419B.112 and 419A.255), and programs have
rules of their own about computers, mail and notes. Whether even this calendar may be kept at home is for the program to say, not for this file. Show
the supervisor the app with the made-up cases, and the page of diagrams (`-Draw`). Ask also: how often must a child be seen, when is a report due, and
how may a report be sent? The first two are numbers at the top of `solution.yaml`, and ours are only examples.

## What it does not hold

- No names of children, parents or workers, no addresses, schools or court numbers, and no notes. A case is called after a tree. Its children are 1, 2, 3.
- No form has a box for words. You pick, or you type a day or a number. A test keeps it that way.
- The list of which tree is which child belongs with the program's own papers, and not on this computer.
- It sends nothing. It needs no account, no mail and no internet.

Days and times alone can still tell something to a person who knows the family. Treat them with care.

## What protects it

- The page "What is kept" shows the tables themselves, and words can be typed there, past the forms. Do not.
- The app has no lock of its own, and its tables are not encrypted. What protects them is the computer: an account of your own with a
  password, a screen that locks, and a disk that is encrypted (on Windows, BitLocker or Device encryption).
- The rows are in `case_calendar/app/data`. Git ignores that folder, so it does not go to GitHub. Keep it out of OneDrive and other shared folders, unless the program agrees.
- Do not paste real days into a chat with an AI, and do not send pictures of the window.

## When a case ends

"Close a case" refuses while something is open. Then hand everything back the way the program wants, and press "Take a case out". After that no list
shows it. The engine only marks such rows as deleted: they are in the files until the tables are packed, or until the folder `app` is deleted. An older copy
(`app/data.old-...`) has them too.

## How it counts

- A child must be seen again within 30 days after the last visit (`VISITS`), or after the day the case began for them. When only one of the children was there, say
  so in "It is done", and the others still count as not seen.
- A report is due 14 days before the court day (`REPORTS`), unless you give another day. When the court day moves, its report moves as many days, and
  the form asks you to check that.
- Two things at the same time are not refused, because nobody can tell a court to move. The list says SAME TIME. It compares when things start, not how long they take.

`solution.yaml` is the whole app. The guide to it is [`../README.md`](../README.md).
