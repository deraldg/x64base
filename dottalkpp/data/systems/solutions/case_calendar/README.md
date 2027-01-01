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
how may a report be sent, and may a name be kept here? The first two are numbers at the top of `solution.yaml`, and ours are only examples.

## What it holds, and what not

- No addresses, schools or court numbers, and no notes. A case is called after a tree. Its children are 1, 2, 3.
- **A box for a name, which may stay empty.** A case and a child can have an ordinary name beside the tree and the number. Nothing needs it: every list, form
  and sum works without. It is the only box for words in the app, and a test keeps it that way. "Name a child" with an empty box takes a name away again.
- **Without names, somebody who finds these files learns days and trees. With names, they learn which child has a court case.** So leave the box empty until the
  program has said yes to names, and not only to the calendar. A first name or a letter is less than a whole name, and is mostly enough.
- **Names are covered.** Who has a `Y` under "May see names", in the table of people, sees them. Everybody else sees `**********`, and cannot change one. Who you are is the
  account you sign in to the computer with. Try it: `.\solution.run.ps1 case_calendar -As P1` shows the names, `-As P2` covers them, and without `-As` they are covered too. In a real
  copy, put the real accounts in the table of people and take out `practice: yes`.
- Without names here, the list of which tree is which child belongs with the program's own papers, and not on this computer.
- Started as above it sends nothing, and it needs no account, no mail and no internet. Started with `-Google` it can send one list, as told below. What a form says back to you has the tree in it and never the name.

Days and times alone can still tell something to a person who knows the family. Treat them with care.

## What protects it

- The asterisks are for the screen. The name itself is in the table file, and somebody who opens that file, here or with another program, can read it.
- The page "What is kept" shows the tables themselves, and words can be typed there, past the forms. Do not.
- The app has no lock of its own, and its tables are not encrypted. What protects them is the computer: an account of your own with a
  password, a screen that locks, and a disk that is encrypted (on Windows, BitLocker or Device encryption).
- The rows are in `case_calendar/app/data`. Git ignores that folder, so it does not go to GitHub. Keep it out of OneDrive and other shared folders, unless the program agrees.
- Do not paste real days into a chat with an AI, and do not send pictures of the window.

## When a case ends

"Close a case" refuses while something is open. Then hand everything back the way the program wants, and press "Take a case out". After that no list
shows it. The names are wiped first, and a search through the files after a trial found none. The days stay in the files, in rows that are marked as deleted, until the
tables are packed or the folder `app` is deleted. An older copy (`app/data.old-...`) and a backup of the computer keep everything they had, names too.

The papers you printed are pages in `app/data/papers`. They have trees on them, and they stay until you delete them.

## Hours and miles on paper

"Print my month", under "What I did", asks for the first and the last day and opens a page in the browser: every visit, meeting and court day that was done, with
minutes and miles, a total for each case and one for all. Ctrl+P prints it or keeps it as a PDF. No name is on it.

## On a Google calendar, for who wants it

```powershell
cd D:\code\ccode
.\solution.run.ps1 case_calendar -Google
```

"For my Google calendar", under Reports, shows every line that would go: the day, the time, what it is, and the tree. No name is among them. "To my Google calendar" puts them on
a calendar called Case calendar, which the app makes in your own Google account. Press it again after a change, and the calendar follows. What is done or called off goes away there.

What is needed once is in [the guide to GOOGLE](../../../../../docs/manuals/user/google.md). An account of an organization may need its administrator to allow the app first.

## How it counts

- A child must be seen again within 30 days after the last visit (`VISITS`), or after the day the case began for them. When only one of the children was there, say
  so in "It is done", and the others still count as not seen.
- A report is due 14 days before the court day (`REPORTS`), unless you give another day. When the court day moves, its report moves as many days, and
  the form asks you to check that.
- Two things at the same time are not refused, because nobody can tell a court to move. The list says SAME TIME. It compares when things start, not how long they take.

`solution.yaml` is the whole app. The guide to it is [`../README.md`](../README.md).
