# Where Does the Counter Live? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.where_does_the_counter_live

## Purpose

Tickets, invoices, patients, parcels: each new one gets the next number, and no number is ever used
twice. Something has to remember the next number. **Where should it be written down?**

You build a counter yourself, in a small table, and use it beside the one that is built into DotTalk++.
Both count well. Then you copy a file, put an old copy back, and let two clerks work at once. Each
counter breaks in its own place.

There is no right answer at the end. There is a choice, and each choice has consequences.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Counter | the place where the next number is written | a row in COUNTERS, or a few bytes in BUILTIN.dbf |
| Header | the first part of a table's file, which describes the table | where the built-in counter sits |
| Source of truth | the one place everybody must ask | the counter, and not the rows |
| Race | the result depends on who comes first | steps 4 and 5 |
| Lock | "wait your turn, I am working on this" | step 5 |

## Source Story

This lesson comes from a real decision, made in this project on 2026-12-30. Old dBASE and FoxPro 2.6
files have no official place for such a counter. An AI, Claude, had planned to keep it in a separate table,
because "the file has no room". It built that, and it worked. Then Derald, who owns the project, asked:
"what happened to the extra byte in the header for the most recent primary key --- couldn't you have
used that?"

There was room: seven bytes that nobody uses, in the header entry of each field. So there were two ways
that worked. Derald asked for a comparison: "which is better, faster, safer". The timings, fifteen
safety tests and all records are in `labtalk/labs/where_the_counter_lives/README.md`. Read it **after**
step 5.

## Data / Command Setup

You need DotTalk++ and the project folder. No other data is used. In DotTalk++, with the full path of the
project on your computer:

```text
DOTSCRIPT <project folder>/labtalk/labs/where_the_counter_lives/make.dts
```

It makes three empty tables in `dottalkpp/data/tmp/counter_lab`: COUNTERS, BYHAND and BUILTIN. You can
run it again at any time to start over.

## Student Path

Before each step, **write down what you expect** for both tables. Below, TICKET means this line:

```text
DOTSCRIPT <project folder>/labtalk/labs/where_the_counter_lives/ticket.dts
```

**Step 1. Count.** Open `ticket.dts` in an editor and find the three moves: look, use, add one. Then make
three tickets each way, and look at them:

```text
TICKET
TICKET
TICKET
SELECT 1
USE BUILTIN
APPEND 3
LIST ALL
USE BYHAND
LIST ALL
```

**Step 2. Throw one away.** Delete ticket 3 for good, then make a new one. Which number does it get? Do the
same with BUILTIN, with `APPEND` instead of TICKET.

```text
USE BYHAND
GO 3
DELETE
PACK
CLOSE
TICKET
```

**Step 3. Move the file.** Close DotTalk++. Make a folder `away` inside `counter_lab`, and copy only
`BYHAND.dbf` and `BUILTIN.dbf` into it, as you would for a colleague. Start DotTalk++ again:

```text
SETPATH DBF &_DATA/tmp/counter_lab/away
TICKET
USE BUILTIN
APPEND
```

Look at both tables. Read what TICKET printed, too.

**Step 4. Put an old copy back.** Start over with `make.dts` and make three tickets each way. Copy the two
files somewhere safe: that is your backup. Make two more tickets each way. Close DotTalk++, put the backup
back, and make one more ticket each way.

**Step 5. Two clerks.** Start over with `make.dts`, and make three tickets each way. Now open a second
DotTalk++, and give it these lines first:

```text
SETPATH DBF &_DATA/tmp/counter_lab
SETPATH INDEXES &_DATA/tmp/counter_lab
SETPATH LMDB &_DATA/tmp/counter_lab
```

The first window is Ann. Ann looks at the counter and is then called to the telephone:

```text
SELECT 2
USE COUNTERS
VAR mine = NEXT_NO
? $mine
```

The second window is Ben, who makes a whole ticket with TICKET. Then Ann comes back and finishes:

```text
SELECT 1
USE BYHAND
APPEND
REPLACE ID WITH $mine
CLOSE
SELECT 2
REPLACE NEXT_NO WITH $mine + 1
CLOSE
```

Now try it with a lock. Ann types `LOCK TABLE` right after `USE COUNTERS`, and `UNLOCK TABLE` before the last
`CLOSE`. While Ann is on the telephone, Ben runs `ticket_locked.dts`, which asks for the same lock. Did it
help? Read every line that Ben's window prints.

Do it once more, and let Ben run `ticket_careful.dts`. It is the same script with one line added at the
top: `STOP_ON_ERROR ERROR`. What does Ben get now, and what must Ben do next?

Last, let both open BUILTIN and type `APPEND` as fast as they can.

## Expected Observations

Do not read this before you have your own numbers. `-` is a ticket without a number.

| Step | BYHAND | BUILTIN |
| --- | --- | --- |
| 1. Count | 1 2 3 | 1 2 3 |
| 2. Throw one away | 1 2 4 | 1 2 4 |
| 3. Move the file | 1 2 3 **-** | 1 2 3 4 |
| 4. Put an old copy back | 1 2 3 6 | 1 2 3 **4**, and 4 had been given out before |
| 5. Two clerks | 1 2 3 4 **4** | all different |
| 5. With a lock | 1 2 3 4 **4** | |
| 5. With a lock, and a script that stops | 1 2 3 4, and no ticket for Ben yet | |

## How it works

**A counter in the file goes where the file goes.** That is good in step 3. In step 4 it is the trouble: the
file went back in time, and its counter went back with it. Your counter stood outside and remembered.

**A counter beside the file is a second thing to look after.** Copy it, back it up and restore it together with
its table, or not at all. Nobody tells you when you forget.

**Look, use, add one is three moves.** Between the first and the last, somebody else can look. This is the lost
update of [Two Clerks, One Soldier](two_clerks_one_soldier_v0.md), in another coat.

**The lock did its work, and Ben did not listen.** Ben's window said `LOCK: failed`, and the script went on. A lock
is a question. It protects nothing if the program does not listen to the answer. `ticket_careful.dts` does: it
stops, Ben has no ticket, and tries again when Ann is done. This lesson found that a script could not do so: a
refused lock was only a line on the screen, even with `STOP_ON_ERROR ERROR`. It has been an error since 2026-12-30.

**The built-in counter** makes all three moves while it holds the table, and it makes no ticket if it cannot
get the table.

## Questions

1. Why not simply take the highest number in the table and add one? Try it in your head on step 2.
2. Which of the two would you choose for tickets at a parking garage? For invoices that go to the tax office?
3. After step 4, how could you repair BUILTIN? (Look up `SET AUTOINC` with `NEXT`.)
4. Some systems give every record a long random number instead of the next one. Which steps would that survive,
   and what would you lose?
5. The plan said "the file has no room", and nobody looked until somebody asked. What have you taken on trust
   this week that you could look at?

## Where the comparison stops

- DotTalk++ also has to live with other programs that write the same file. That is in the README, not here.
- FoxPro itself does not know about these seven bytes. A program that rebuilds the file may drop them, and new
  rows then stay without a number until you say `SET AUTOINC` again.
- A few clean runs are good evidence, not a proof.

## Proof Links

- `proof.lesson.where_does_the_counter_live`: every step above, done by a program that checks the numbers

It does not show that anyone learned from this lesson. No learner has tried it.

## Instructor Notes

- About 45 minutes (an estimate, not yet timed with a class).
- Let the class vote for one of the two counters after step 1, and again after step 5.
- Step 5 is strongest with two people. Do not warn Ann.
- It works on paper: a pad with the next number on it, two clerks, and a photocopier.

## Next Gate

A student who did not write the lesson follows it on Windows.
