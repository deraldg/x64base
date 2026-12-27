# Every Dollar Twice v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.every_dollar_twice

## Purpose

So far every table was about soldiers and their pay. A company asks more. What did housing cost us
this month? How much do we still owe for savings bonds? Does what we say we owe agree with what we
say we spent?

In this lesson the pay run goes into books, the way a company keeps them. Every amount is written
twice, once with a plus and once with a minus, so everything together must come to zero. You will
see what that catches. Then you will see a mistake that it does not catch.

**This is a simulation.** The soldiers, the accounts and the money are made up. The Army did not keep
its books like this company, and we do not say it did.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Account | a heading that amounts are collected under | 225000, Owed to soldiers |
| Entry | one event, written in the books | form 00022 line 1 is entry `00022-1` |
| Double entry | each event gives lines that add up to zero | plus 140.00 on housing, minus 140.00 on what we owe |
| Posting rule | which two accounts belong to a kind of event | `ADDHSG`: plus on 624000, minus on 225000 |
| Reversal | a new entry that undoes an old one, which stays | step 7 |
| ERP | one system for all the work of a company, over one set of data | pay, orders and stock end in the same books |

## Source Story

Merchants in northern Italy kept books by double entry long before they were printed about. The first
printed description is a part of Luca Pacioli's *Summa* of 1494. Pacioli wrote down a method that was
already in use [1].

In 1972 five former IBM employees founded SAP. Their aim was software that joins the processes of a
business and has the data ready at once. Their accounting system of 1973 was called RF, and the R
stood for real time. In 1975 they added purchasing and stock, and amounts went from there to the
accounts [2]. Such systems were later called ERP, for enterprise resource planning.

The Army went the same way later. Its system IPPS-A is meant to hold both personnel and pay. By the
Pentagon's test report for 2025, the personnel part was in use, and the pay part was still to
come [3].

## Data / Command Setup

You need the balanced batch of [The Card That Came Back](the_card_that_came_back_v0.md). In DotTalk++:

```text
COBOL TEST pay_cards.cob
```

It must end with `BATCH IN BALANCE: PAY IT`. Then, in a terminal, in the folder
`labtalk/labs/every_dollar_twice`:

```text
python post.py
```

This is the posting program. It counts and adds each paper form once more, makes one entry of each pay
change, and checks that the books owe every soldier exactly the new pay of the COBOL program. If
anything is off, it writes nothing. Then in DotTalk++, with the full path of the project on your
computer:

```text
DOTSCRIPT <project folder>/labtalk/labs/every_dollar_twice/pay_books.dts
```

It makes five tables in `dottalkpp/data/tmp/pay_history/books`, new each time. ACCOUNTS and ENTRIES are
made from the table definitions of Oregon Rain Forest, our made-up boat company. So the pay run now
lies in the same form as its boats, motors and bills.

## Student Path

**1. Predict first.** Form 00022 line 1 gives Cedar Ruth 140.00 housing money. That is one event, and
two things become true. Which two?

**2. Look at the entry.** Then look at the rules that made it:

```text
SQLSEL SELECT l.ENTRY, a.NAME, l.AMOUNT FROM ENTRY_LINES l JOIN ACCOUNTS a ON a.ACCOUNT = l.ACCOUNT WHERE l.ENTRY = '00022-1' ORDER BY l.LINE
SQLSEL SELECT INSTR, PLUS, MINUS FROM POSTING ORDER BY INSTR
```

A minus on an account that says "owed" means that we owe more. Which two rules never touch a cost?

**3. The same question.** Why is this soldier paid this much?

```text
SQLSEL SELECT l.ENTRY, e.DAY, e.SOURCE, a.NAME, l.AMOUNT FROM ENTRY_LINES l JOIN ENTRIES e ON e.ENTRY = l.ENTRY JOIN ACCOUNTS a ON a.ACCOUNT = l.ACCOUNT WHERE l.NUMBER = '100608' ORDER BY e.DAY, l.LINE
```

Add up only the lines "Owed to soldiers". Is it the pay you know from every stop before?

**4. A question nobody could ask before.** Add the lines up by account, not by soldier:

```text
SQLSEL SELECT a.ACCOUNT, a.NAME, SUM(l.AMOUNT) AS TOTAL FROM ACCOUNTS a JOIN ENTRY_LINES l ON l.ACCOUNT = a.ACCOUNT GROUP BY a.ACCOUNT, a.NAME ORDER BY a.ACCOUNT
```

How much must we send away for savings bonds? What did housing cost? No paper form had these totals.

**5. Half an entry.** Ann posts form 00024 line 1, 125.00 housing money for Spruce Walter. After the
first line the telephone rings.

```text
SQLSEL INSERT INTO ENTRIES (ENTRY, DAY, KIND, SOURCE, MADE_BY) VALUES ('00024-1', '1983-05-01', 'PAYCHANGE', 'ADDHSG', 'ANN')
SQLSEL INSERT INTO ENTRY_LINES (ENTRY, LINE, ACCOUNT, AMOUNT, NUMBER) VALUES ('00024-1', 1, '624000', 125.00, '100608')
```

Every rule of the table is kept. So who notices? Ask for the entries that do not add up to zero:

```text
SQLSEL SELECT ENTRY, SUM(AMOUNT) AS OFF_BY FROM ENTRY_LINES GROUP BY ENTRY HAVING SUM(AMOUNT) <> 0
```

Now write Ann's second line, and ask again:

```text
SQLSEL INSERT INTO ENTRY_LINES (ENTRY, LINE, ACCOUNT, AMOUNT, NUMBER) VALUES ('00024-1', 2, '225000', -125.00, '100608')
SQLSEL SELECT ENTRY, SUM(AMOUNT) AS OFF_BY FROM ENTRY_LINES GROUP BY ENTRY HAVING SUM(AMOUNT) <> 0
```

**6. A whole entry.** Ben posts line 2 of the same form: 50.00 for a savings bond, also for Spruce
Walter.

```text
SQLSEL INSERT INTO ENTRIES (ENTRY, DAY, KIND, SOURCE, MADE_BY) VALUES ('00024-2', '1983-05-01', 'PAYCHANGE', 'DEDBND', 'BEN')
SQLSEL INSERT INTO ENTRY_LINES (ENTRY, LINE, ACCOUNT, AMOUNT, NUMBER) VALUES ('00024-2', 1, '225000', 50.00, '100672'), ('00024-2', 2, '227000', -50.00, '100672')
SQLSEL SELECT ENTRY, SUM(AMOUNT) AS OFF_BY FROM ENTRY_LINES GROUP BY ENTRY HAVING SUM(AMOUNT) <> 0
```

Do the books balance? Now ask what we owe Spruce Walter, and compare it with the pay you worked out in
[Two Clerks, One Soldier](two_clerks_one_soldier_v0.md), 1098.00:

```text
SQLSEL SELECT SUM(AMOUNT) AS OWED FROM ENTRY_LINES WHERE NUMBER = '100608' AND ACCOUNT = '225000'
```

What did Ben do?

**7. Put it right, and hide nothing.** A bookkeeper does not rub out. Ben writes the entry once more with
the signs turned round, and then the right one. The three INSERTs belong together, so they go
in as one transaction, all or nothing. DotTalk++ wants SQL mode for that:

```text
SET MODE SQL
SQLSEL BEGIN TRANSACTION
SQLSEL INSERT INTO ENTRIES (ENTRY, DAY, KIND, SOURCE, MADE_BY) VALUES ('00024-2U', '1983-05-02', 'REVERSAL', '00024-2', 'BEN'), ('00024-2A', '1983-05-02', 'PAYCHANGE', 'DEDBND', 'BEN')
SQLSEL INSERT INTO ENTRY_LINES (ENTRY, LINE, ACCOUNT, AMOUNT, NUMBER) VALUES ('00024-2U', 1, '225000', -50.00, '100672'), ('00024-2U', 2, '227000', 50.00, '100672')
SQLSEL INSERT INTO ENTRY_LINES (ENTRY, LINE, ACCOUNT, AMOUNT, NUMBER) VALUES ('00024-2A', 1, '225000', 50.00, '100608'), ('00024-2A', 2, '227000', -50.00, '100608')
SQLSEL COMMIT
SET MODE NATIVE
SQLSEL SELECT NUMBER, SUM(AMOUNT) AS OWED FROM ENTRY_LINES WHERE ACCOUNT = '225000' GROUP BY NUMBER HAVING NUMBER = '100608' OR NUMBER = '100672' ORDER BY NUMBER
```

**8. Try to rub it out after all.**

```text
SQLSEL DELETE FROM ENTRIES WHERE ENTRY = '00024-2'
SQLSEL DELETE FROM ACCOUNTS WHERE ACCOUNT = '227000'
```

## Expected Observations

**The posting program.**

```text
11 entries with 36 lines, for 8 soldiers and 3 paper forms
plus 6770.00, minus 6770.00
```

And at the end of the script, `36 | 0.00`: 36 lines, together zero.

**Steps 1 and 2.** Housing cost 140.00 more, and we owe Cedar Ruth 140.00 more.

```text
00022-1 | Housing money | 140.00
00022-1 | Owed to soldiers | -140.00
```

`DEDBND` and `DEDFAM` never touch a cost. The money was already owed; now somebody else gets it.

**Step 3.** Six lines. Those on "Owed to soldiers" are -913.00, -160.00 and 50.00: together -1023.00. We
owe Spruce Walter 1023.00, the same as on the cards, in the ring and in the tables.

**Step 4.**

```text
225000 | Owed to soldiers | -6320.00
226000 | Owed to families of soldiers | -150.00
227000 | Owed for savings bonds | -75.00
620000 | Pay before the changes | 5825.00
624000 | Housing money | 395.00
625000 | Food money | 165.00
628000 | Travel paid back | 160.00
```

75.00 must go out for savings bonds, and housing cost 395.00.

**Step 5.** First `00024-1 | 125.00`: that entry is off by 125.00. After Ann's second line, no rows.

**Step 6.** No rows: the books balance. But we owe Spruce Walter 1148.00 and not 1098.00. Ben typed the
number of Hazel Ione, 100672, on both lines. Hazel would have paid for Walter's bond.

**Step 7.** `2 tables committed as ONE decision (group commit).` Then:

```text
100608 | -1098.00
100672 | -879.00
```

Walter is right, and Hazel is paid as before. All three entries are still there to be read.

**Step 8.** Twice refused. In the messages:

```text
ENTRIES ENTRY = 00024-2 is still used by 2 record(s) of ENTRY_LINES
ACCOUNTS ACCOUNT = 227000 is still used by 1 record(s) of POSTING
```

## How it works

**One event, two truths.** Housing cost us 140.00, and we owe Cedar Ruth 140.00 more. Written twice, the
event can be read from both sides: step 3 reads the books by soldier, step 4 by account. Nobody typed
anything twice. The posting rule turned one line of the form into both.

**What zero catches, and what it does not.** Zero catches half an entry, and an amount that is typed
differently on the two sides. It does not catch the wrong soldier, the wrong account, or an event that
was never written. In The Card That Came Back the control total had the same blind spot. Another check
found this one: a second way to the same number.

**Which rules are in the tables?** A line must name an entry, an account and a soldier that exist. Those
are foreign keys, and step 8 meets them. "An entry adds up to zero" is not in the tables. It is a rule
about several records at once, and these tables have no word for it. The posting program keeps it for
its own entries. Ann, who typed, had to ask.

**The pay itself is stored nowhere.** In Two Clerks, One Soldier the record had a field NEW_PAY, and one
clerk wiped out the other's sum. Here each clerk only adds lines, and the pay is worked out from them.
Two people adding lines do not wipe each other out.

## Through History

| From the x64 tables | In the books | What changed on the way |
| --- | --- | --- |
| a pay change with one amount | an entry with two lines | the amount now also says where the money came from |
| form and line | the entry number, `00022-1` | nothing: it is still the line on the paper |
| the instruction, `ADDHSG` | the source of the entry, and a posting rule | the meaning became data that can be read and changed |
| NEW_PAY | the sum of the lines "Owed to soldiers" | a stored result became a question |
| the day the change starts | the day of the entry | assumed: a real office has both days, and they differ |
| the old pay | one opening entry on 1 February 1983 | assumed: the day is made up |

Next stop: [A Machine You Never See](a_machine_you_never_see_v0.md), where the books are no longer on your
own computer.

## Questions

1. Ben's mistake stays in the books for ever. Why is that better than a clean page? For whom?
2. Step 8 refused. Can you still make entry `00024-2` disappear? How would a company stop that?
3. Add a sixth instruction: a soldier pays back 20.00 that was paid too much. Which two accounts does it
   need?
4. The totals of step 4 have no names of soldiers in them. Who in an office should see those totals, and
   who should see step 3?
5. An AI agent reads invoices and posts them. Every entry it makes adds up to zero. What else would you
   check?

## Where the comparison stops

- Seven accounts are enough here. Oregon Rain Forest has 39, and real companies have many more.
- A real company would show the lines of one soldier to very few people.
- Real ERP systems refuse an entry that does not add up to zero, because all entries go in through their
  programs. Here you can type into the tables yourself.
- The posting program reads the files that the pay program handed on, not the tables of the last lesson.
  Both hold the same ten lines.
- Nothing is paid out. On payday two more lines would move the money from "Owed to soldiers" to the bank.

## Proof Links

- `proof.lesson.every_dollar_twice`: every command above, and the tests

## Sources

None of these was read in full. Open the source before you quote it.

1. Wikipedia, [Summa de arithmetica](https://en.wikipedia.org/wiki/Summa_de_arithmetica).
2. SAP, [The early years: 1972-1980](https://www.sap.com/about/company/history/1972-1980.html). This is the company's own account.
3. Director, Operational Test and Evaluation, [IPPS-A, FY2025 annual report](https://www.dote.osd.mil/Portals/97/pub/reports/FY2025/army/2025ipps-a.pdf), pages 87 and 88.

## Instructor Notes

- Allow about 45 minutes after The Rules Move In (an estimate, not yet timed with a class).
- Step 6 is the heart of the lesson. Let students say "it balances" out loud before they ask for the pay.
- It works on paper: one sheet for each account, two students write each amount, a third adds up all
  sheets.
- For more, the boat company's own books are in `dottalkpp/data/systems/oregon_rain_forest/BOOKS.md`.

## Next Gate

A student who did not write the lesson follows it on Windows. All steps were run on Linux on 2026-12-27.
