# Two Clerks, One Soldier v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.two_clerks_one_soldier

## Purpose

Until now one program worked on the pay run at a time. Now the tables sit behind a server, and two
clerks use them at once: Ann and Ben. Both do everything right. Every rule is kept. And a soldier
still loses 125.00.

In this lesson you play both clerks. You see how the money gets lost, how the paper gives it away,
and two ways to stop it. At the end two programs take the clerks' places, and you find out whether
the server keeps its word at full speed. When this lesson was first run, it did not.

**This is a simulation.** The clerks, the soldiers and the money are made up.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Server | a program that owns the tables and answers others | `x64base_sqld`, on your own computer |
| Connection | one person's or program's line to the server | Ann has one, Ben has another |
| Primary key | the number that says which record you mean | `ID` 6 is Spruce Walter |
| Lost update | a change that is wiped out by someone who had not seen it | step 3 |
| Optimistic check | "do this only if nothing has changed since I looked" | step 5 |
| Lock | "wait your turn, I am working on this" | step 7 |

## Source Story

A stack of cards has no such trouble: one batch, one program, one night. It starts when many people
reach the same records at the same time. In 1979 the Army began to test JACS, which let finance
offices type pay changes at a terminal [1]. Those changes were still collected and sent on. We do not
know how the Army's systems guarded a record that two people wanted.

The trouble has a name, the lost update. Six database researchers described it in 1995: two
transactions read the same value, both write, and one of the writes is lost [2].

The web met it again. A program can send a page back to a server with the condition "only if it is
still the version I read", and the server answers 412 if it is not [3]. You will do the same in step 5.

## Data / Command Setup

You need:

- the balanced batch of [The Card That Came Back](the_card_that_came_back_v0.md). If you made your
  deck before this lesson existed, start it again, because `deck.py new` now also makes the folder for
  these tables.
- Node.js 20.9 or later
- the server and its test program, `x64base_sqld` and `sqld_test_host`. On Windows,
  `.\build.ps1 -WithTests` builds both.

In DotTalk++, with the full path of the project on your computer:

```text
COBOL TEST pay_cards.cob
DOTSCRIPT <project folder>/labtalk/labs/two_clerks/pay_counter.dts
```

The first must end with `BATCH IN BALANCE: PAY IT`. The second makes the tables of
[The Rules Move In](the_rules_move_in_v0.md) again, with one field more, `ID`. The engine gives out its
numbers. Then, in a terminal, in the folder `labtalk/labs/two_clerks`:

```text
node counter.mjs
```

This starts a server for you alone, with a login that is good for this run only, and gives it a copy of
the tables. You cannot harm anything. Type `quit` to close, and start again for fresh tables.

## Student Path

Start each line with the clerk's name.

**1. Both look.** Ann has form 00024, line 1: 125.00 housing money for Spruce Walter. Ben has line 2 of
the same form: 50.00 for a savings bond. What should the pay be when both are done?

```text
ann SELECT ID, NAME, NEW_PAY FROM SOLDIERS WHERE NUMBER = '100608'
ben SELECT ID, NAME, NEW_PAY FROM SOLDIERS WHERE NUMBER = '100608'
```

**2. Both write down their line.**

```text
ann INSERT INTO CHANGES (FORM, LINE, NUMBER, INSTR, STARTS, AMOUNT) VALUES ('00024', '1', '100608', 'ADDHSG', '1983-05-01', 125.00)
ben INSERT INTO CHANGES (FORM, LINE, NUMBER, INSTR, STARTS, AMOUNT) VALUES ('00024', '2', '100608', 'DEDBND', '1983-05-01', 50.00)
```

**3. Both do the sum, and write the result.** Ann adds 125.00 to what she saw. Ben takes 50.00 from
what Ben saw.

```text
ann UPDATE SOLDIERS SET NEW_PAY = 1148.00 WHERE ID = 6
ben UPDATE SOLDIERS SET NEW_PAY = 973.00 WHERE ID = 6
```

**4. The same question.** Why is this soldier paid this much?

```text
ann SELECT s.NAME, s.OLD_PAY, c.FORM, c.LINE, c.INSTR, c.AMOUNT, s.NEW_PAY FROM SOLDIERS s JOIN CHANGES c ON c.NUMBER = s.NUMBER WHERE s.NAME = 'SPRUCE WALTER' ORDER BY c.FORM
```

Start at the old pay and do the four lines yourself. What do you get? Who made the mistake?

**5. Say what you saw.** First put the pay right. Then both clerks have another change, 10.00 food
money each. This time each one names the value they saw:

```text
ann UPDATE SOLDIERS SET NEW_PAY = 1098.00 WHERE ID = 6
ann UPDATE SOLDIERS SET NEW_PAY = 1108.00 WHERE ID = 6 AND NEW_PAY = 1098.00
ben UPDATE SOLDIERS SET NEW_PAY = 1108.00 WHERE ID = 6 AND NEW_PAY = 1098.00
```

Read Ben's answer with care. It is not an error. What must Ben do now?

**6. Let the database do the sum.** Then nobody writes down a number that may be old:

```text
ben UPDATE SOLDIERS SET NEW_PAY = NEW_PAY + 10.00 WHERE ID = 6
ann SELECT NEW_PAY FROM SOLDIERS WHERE ID = 6
quit
```

**7. Now at full speed.** You typed one line after the other. Programs do not wait for each other. First
write down what you expect. Then:

```text
node race.mjs
```

One program adds 1.00 forty times. Then two programs do it at the same time. Compare what the server
accepted with how far the pay grew. Run it again with the whole table locked for each change. In
PowerShell:

```text
$env:DOTTALK_ROW_WRITE_LOCKS = "0"; node race.mjs; Remove-Item Env:DOTTALK_ROW_WRITE_LOCKS
```

On Linux or a Mac:

```text
DOTTALK_ROW_WRITE_LOCKS=0 node race.mjs
```

## Expected Observations

- **Step 1.** Both see 1023.00. The right pay is 1023.00 + 125.00 - 50.00 = 1098.00.
- **Step 3.** Both get `UPDATE: 1 record`. Nobody is warned.
- **Step 4.** The four lines give 1098.00, and the record says 973.00. Ann's 125.00 is gone, although
  Ann's line is still there.
- **Step 5.** Ann gets `UPDATE: 1 record` and Ben gets `UPDATE: 0 records`. Ben must look again.
- **Step 6.** 1118.00: both changes count.
- **Step 7.** The pay grows by exactly the number of accepted changes, with one program and with two.
  One of our runs:

```text
one program: accepted 40, refused 0, the pay grew by 40.00
two programs: accepted 77, refused 3, the pay grew by 77.00
```

  With the whole table locked nothing is lost either, but many more changes are refused:

```text
one program: accepted 40, refused 0, the pay grew by 40.00
two programs: accepted 14, refused 66, the pay grew by 14.00
```

  Your numbers will differ from run to run, but accepted and grown must agree. If two programs have
  more accepted than grown, your server is older than the repair described below. The first time we ran
  this, it said `accepted 77, refused 3, the pay grew by 50.00`.

## How it works

**Ann and Ben each wrote a true sum of an old number.** No rule of the table was broken: 973.00 is a
fine amount. The rules look at one record at one moment. This mistake sits between two moments.

**The lines saved us.** SOLDIERS holds a result. CHANGES holds what happened. The result can be worked
out again from the lines, so a wrong one can be found. That is why bookkeepers keep the entries and not
only the balance.

**The two remedies.** In step 5 the clerk checks, and has to look at the answer: 0 records means "do it
again". In step 6 the database reads and writes in one statement, so there is no old number in anybody's
head.

**And step 7?** Step 6 is only as good as the server behind it. Between reading and writing, the server
too must keep others away. This one locks the record. But it read the record before it had the lock,
and did not look again. So the server made the clerks' mistake, too fast for anyone to see. This
lesson found that fault. The repair is the remedy of step 5: once it holds the record, the server looks
again, and if something has changed it does the sum again. The whole story is in
`docs/maintenance/FINDING_SQL_UPDATE_LOSES_ANOTHER_WRITERS_CHANGE_V1.md`.

The first version of `race.mjs` had the same fault itself. It counted the accepted changes with
`accepted += (await the answer)`, which reads the old count before the answer comes. Its numbers agreed
with the pay, and the fault stayed hidden. A test can make the same mistake as the thing it tests.

## Through History

| From the x64 tables | On the server | What changed on the way |
| --- | --- | --- |
| one person at the prompt | many connections | the order of events is no longer yours |
| the rules of the tables | the same rules, for everyone | nothing: try a wrong instruction as Ben |
| form and line as the name of a record | `ID`, given out by the engine | the server can tell which record you mean |
| the lines of the paper forms | the same lines | they are how the lost money was found |

Next stop: [Every Dollar Twice](every_dollar_twice_v0.md), where the pay goes into the books of a company.

## Questions

1. Should NEW_PAY be stored at all, if it can be worked out from the lines? What speaks for it, and
   what against?
2. Two people edit the same shared document. How does your editor avoid step 3?
3. Locking the whole table lost nothing, but refused many changes. When is that a good trade?
4. Look for a "+ 1" in a program you know: a counter, a stock level, a number of seats. Is it step 3 or
   step 6?
5. Two AI agents work on the same order. Each reads it, thinks for a minute, and writes it back. Which
   remedy would you give them?

## Where the comparison stops

- Ann's two writes in steps 2 and 3 belong together. If the power fails in between, the line is there
  and the pay is not. A transaction binds them. This program has no command for it yet.
- The server listens on your own computer only.
- Step 7 was run on Linux. Equal numbers in a few races are good evidence, not a proof. The engine's own
  tests hold one writer still at the dangerous moment, so they do not depend on luck.

## Proof Links

- `proof.lesson.two_clerks_one_soldier`: every command above, and the tests

## Sources

None of these was read in full. Open the source before you quote it.

1. Georgia Institute of Technology, [Automating the Exchange of Military Personnel Data, Appendices, Volume II](https://apps.dtic.mil/sti/pdfs/ADA110066.pdf), June 1981, Army papers of 14, 15 and 30 May 1979.
2. Berenson, Bernstein, Gray, Melton, O'Neil and O'Neil, [A Critique of ANSI SQL Isolation Levels](https://arxiv.org/pdf/cs/0701157), ACM SIGMOD, 1995, page 6.
3. MDN, [If-Match header](https://developer.mozilla.org/en-US/docs/Web/HTTP/Reference/headers/If-Match).

## Instructor Notes

- Allow about 45 minutes after The Rules Move In (an estimate, not yet timed with a class).
- Two students, one as Ann and one as Ben, make steps 1 to 4 much stronger. Do not warn them.
- It works on paper: one card with the pay on it, two clerks who each copy the number, go to their desk,
  do the sum, and come back to write it.

## Next Gate

A student who did not write the lesson follows it on Windows. All steps were run on Linux on 2026-12-27.
