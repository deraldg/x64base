# The Rules Move In v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.the_rules_move_in

## Purpose

In The Card That Came Back, one program read every card and turned the bad ones away. That works as
long as every card goes past that program. Now the pay run lives in tables, and anyone can write in
them: another program, a web page, a person at the prompt. Who turns the bad cards away now?

In this lesson the checks move out of the program and into the tables. Then you feed the tables the
first deck again, with all its mistakes. Some rules move well. One needs a second table to keep it.
And one is lost on the way, without anybody noticing.

**This is a simulation.** The soldiers, the forms and the money are made up.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Constraint | a rule the table keeps by itself | the amount must be 0.01 or more |
| Type | what kind of value a field can hold | `STARTS` is a date, so February 31 does not fit |
| Unique key | a value, or some values together, that only one record may have | a form number with its line |
| Foreign key | a value that must be found in another table | a pay change names a soldier in SOLDIERS |
| Declared and enforced | written down, and really kept | two different things: see step 7 |

## Source Story

In dBASE a table had names, types and lengths for its fields, and little more. The rules were in
the programs. A programmer who wrote a second program had to remember them all.

In 1985 Edgar Codd wrote down what a relational database must do. One of the rules says that
integrity constraints belong in the database's own language and catalog, and not in the application
programs [1]. In October 1989 the American SQL standard was revised, "with optional integrity
enhancements" [2]. Note the word optional.

In the dBASE family, the basic shape of a table hardly changed until Visual FoxPro, whose databases
could keep rules for fields and records [3]. An x64 table in DotTalk++ can keep them too.

## Data / Command Setup

You need the balanced batch of [The Card That Came Back](the_card_that_came_back_v0.md). If you made
your deck before this lesson existed, start again, because `deck.py new` now also makes the folder
for these tables. In a terminal, in the folder `labtalk/labs/the_card_that_came_back`:

```text
python deck.py new
python deck.py rekey 3 AMOUNT 0009000
python deck.py rekey 5 NUMBER 100482
python deck.py rekey 7 DATE 830213
python deck.py rekey 8 AMOUNT 0007500
python deck.py pull 11
```

Then in DotTalk++, with the full path of the project on your computer:

```text
COBOL TEST pay_cards.cob
DOTSCRIPT <project folder>/labtalk/labs/the_rules_move_in/pay_rules.dts
```

The first must end with `BATCH IN BALANCE: PAY IT`. The second makes four tables. It writes only in
`dottalkpp/data/tmp/pay_history/office`, and makes its tables new each time.

## Student Path

**1. Predict first.** These are the six reasons the COBOL program had. For each one, could a table
refuse the card by itself? How?

| Reason | |
| --- | --- |
| R1 | the instruction is unknown |
| R2 | no soldier has this number |
| R3 | the name does not match the number |
| R4 | there is no such date |
| R5 | the amount is not a number |
| R6 | this line of this form is already paid |

**2. The same question.** The script ended with it: why is Spruce Walter paid this much? Compare the
answer with the one you got before. Then look at the rules of the table DOOR. It has the same fields
and rules as CHANGES, but it is still empty.

```text
RULE STATUS
```

**3. Open the door.** Send the first deck, mistakes and all, straight to the table. No COBOL program
reads it.

```text
DOTSCRIPT <project folder>/labtalk/labs/the_rules_move_in/first_deck.dts
```

The COBOL program turned four cards away: 3, 5, 7 and 11. Which ones does the table turn away?

**4. Ask the paper.** The totals on the forms are in FORMS.

```text
SQLSEL SELECT f.FORM, f.LINES, f.TOTAL, COUNT(*) AS CARDS, SUM(d.AMOUNT) AS ADDED FROM FORMS f JOIN DOOR d ON d.FORM = f.FORM GROUP BY f.FORM, f.LINES, f.TOTAL ORDER BY f.FORM
```

**5. Fix what you see.** Two cards must still come in, and one amount is ten times too big. Then
send the question of step 4 again.

```text
SQLSEL INSERT INTO DOOR (FORM, LINE, NUMBER, INSTR, STARTS, AMOUNT) VALUES ('00021', '3', '100533', 'ADDFOD', '1983-03-01', 90.00)
SQLSEL INSERT INTO DOOR (FORM, LINE, NUMBER, INSTR, STARTS, AMOUNT) VALUES ('00022', '3', '100672', 'ADDHSG', '1983-02-13', 130.00)
SQLSEL UPDATE DOOR SET AMOUNT = 75.00 WHERE FORM = '00022' AND LINE = '4'
```

Every rule is kept and every total agrees. Would you pay this batch?

**6. Find the lost rule.** CHANGES holds the same ten lines as they came from the COBOL program. Put
the two tables side by side:

```text
SQLSEL SELECT c.FORM, c.LINE, c.NUMBER, d.NUMBER, c.AMOUNT, d.AMOUNT FROM CHANGES c JOIN DOOR d ON d.FORM = c.FORM AND d.LINE = c.LINE WHERE c.NUMBER <> d.NUMBER OR c.AMOUNT <> d.AMOUNT
```

Who was going to get whose housing money? Which of the six reasons would have stopped it, and why
did no table have that rule? Repair it:

```text
SQLSEL UPDATE DOOR SET NUMBER = '100482' WHERE FORM = '00022' AND LINE = '1'
```

**7. Test a promise.** Open `CHANGES.schema.json` in the folder `labtalk/labs/the_rules_move_in` and
find the relation from CHANGES to SOLDIERS. It says `HARD`. DOOR was made from the same file. Does the
table keep that promise? First pay a soldier who does not exist, and then look for changes without a
soldier:

```text
SQLSEL INSERT INTO DOOR (FORM, LINE, NUMBER, INSTR, STARTS, AMOUNT) VALUES ('00023', '3', '999999', 'ADDHSG', '1983-03-01', 125.00)
SQLSEL SELECT d.FORM, d.LINE, d.NUMBER, d.AMOUNT FROM DOOR d LEFT JOIN SOLDIERS s ON s.NUMBER = d.NUMBER WHERE s.NUMBER IS NULL
```

A tie has two ends. Take out Spruce Walter, who has pay changes, and ask which ties there are:

```text
SQLSEL DELETE FROM SOLDIERS WHERE NUMBER = '100608'
FKEY LIST
```

**8. Try another way in.** SQL is one way to write. Here is an older one:

```text
SELECT 4
GO TOP
REPLACE AMOUNT WITH -5
? AMOUNT
```

## Expected Observations

- **Step 2.** The same two lines as before: 50.00 out and 160.00 paid back, from 913.00 to 1023.00.
- **Step 3.** The table turns three cards away, not four:

```text
SQLSEL: INSERT refused -- AMOUNT: invalid numeric for field.
SQLSEL: INSERT refused -- STARTS: invalid date for field.
```

  Those are cards 3 and 7. Card 11 would repeat the unique key of form and line. Eight cards are in,
  and card 5 is one of them.
- **Step 4.** Form 00021 has 3 of its 4 lines, and 200.00 where the clerk wrote 290.00. Form 00022
  has 3 of its 4 lines, and 940.00 where the clerk wrote 395.00. Form 00023 is right.
- **Step 5.** 290.00, 395.00 and 260.00 on both sides, with 4, 4 and 2 lines.
- **Step 6.** One line comes out: form 00022 line 1. The COBOL table has soldier 100482, Cedar Ruth.
  DOOR has 100428, Birch Tomas. The 140.00 would have gone to the wrong soldier, and all the totals
  would still be right.
- **Step 7.** Both are refused, and no change is without a soldier:

```text
23000: NUMBER = 999999 names no record of SOLDIERS
23000: SOLDIERS NUMBER = 100608 is still used by 2 record(s) of CHANGES
```

  `FKEY LIST` shows four ties, all `ENFORCED`: CHANGES and DOOR each name a form and a soldier.
- **Step 8.** Refused, and the amount is still 125.00.

## How it works

| Reason | Where it lives now | Does the table keep it? |
| --- | --- | --- |
| R1 | a list of five instructions | yes |
| R2 | a foreign key to SOLDIERS | yes, but only that the soldier exists, not that it is the right one |
| R3 | nowhere | no: lost |
| R4 | the type of `STARTS` | yes |
| R5 | the type of `AMOUNT` | yes, and a smallest value was added |
| R6 | a unique key on form and line | yes |

**Why the name got lost.** The card had a number and a name. The table keeps the number only, because
the name is already in SOLDIERS, and a good design does not store the same fact twice. But the name on
the card was not only a fact. It was also a second look at the number. When the copy went, the
check went with it, and nothing gave an error.

The remedy is not to store the name again. Check it at the moment the card comes in, as the COBOL
program did, or show the clerk the name that belongs to the number before saving.

**Why step 7 matters.** A foreign key is a rule about two tables, so it can be broken from both ends:
by a change that names nobody, and by taking out a soldier who still has changes. The table must look
at the other one each time.

When this lesson was first written, on 27 December 2026, the engine accepted the soldier who does not
exist. The relation was in the schema file and it looked like a rule, but nothing kept it. The lesson
said so, and the check was built the same day. Tables made before that day have no such check until
`FKEY ADD` and `FKEY ENFORCE` give them one. In any database, try the rule before you trust it.

**What tables add.** The checks no longer depend on which program is used. Step 8 comes in by another
way and meets the same rule.

## Through History

| From the pay run | In the x64 tables | What changed on the way |
| --- | --- | --- |
| checks in the COBOL program | types, lists, limits and keys of the table | the rule belongs to the data, whatever program writes |
| the field names of dBASE | the same names | nothing |
| the owner of a set, in the network | the soldier's number, the same value in two tables | the tie is a value again, and a foreign key guards it |
| the name on the card | only in SOLDIERS | stored once, but the double check is gone |

Next stop: the SQL server, where many people use the same tables at the same time, in
[Two Clerks, One Soldier](two_clerks_one_soldier_v0.md). The question "Why
is this soldier paid this much?" must get the same answer there.

## Questions

1. The control total could not see the mistake of step 6. What could a clerk add up that would show
   it? Hint: it may be a sum that means nothing by itself.
2. A company moves from an old program to a new database. How would you make sure that no check stays
   behind?
3. Write a rule for a date: a pay change may not start more than a year from now. Should the table
   keep it, or a program?
4. Someone tells you "the database takes care of that". What do you type to find out?
5. An AI agent writes to your tables through a tool. Which rules do you want in the tables, and
   which in the instructions to the agent? Why?

## Where the comparison stops

- We feed the tables by hand with SQL. In a real move, a program would have read the cards.
- The smallest amount, 0.01, is new. The COBOL program had no such rule: a card with an amount of zero
  passed it.
- Many databases can also take the changes out together with their soldier (`CASCADE`). This one does
  not do that yet: it refuses.
- Nobody here knows how the Army's own systems divided their rules between program and database.

## Proof Links

- `proof.lesson.the_rules_move_in_foreign_keys`: every command above, and tests that break each rule once
- `proof.lesson.the_rules_move_in`: the first run, when step 7 still let the unknown soldier in

## Sources

None of these was read in full. Open the source before you quote it.

1. Wikipedia, [Codd's 12 rules](https://en.wikipedia.org/wiki/Codd%27s_12_rules), rule 10. It cites E. F. Codd, "Is Your DBMS Really Relational?", Computerworld, 14 October 1985, which we have not seen.
2. Leonard Gallagher, [SQL3 Support for CALS Applications, NISTIR 4494](https://nvlpubs.nist.gov/nistpubs/Legacy/IR/nistir4494.pdf), 1991, page 1.
3. [Hacker's Guide to Visual FoxPro, section 1, chapter 2](https://hackfox.github.io/section1/s1c2.html).

## Instructor Notes

- Allow about 45 minutes after The Card That Came Back (an estimate, not yet timed with a class).
- Step 5 is a trap, and it is the heart of the lesson. Let students vote on paying the batch before
  they go on.
- After it, [Score the Database Against Codd](score_against_codd_v0.md) tests DotTalk++ against all of Codd's rules.
- Pairs well with Explained Is Not Correct: every rule kept, every total right, and still wrong.

## Next Gate

A student who did not write the lesson follows it on Windows. All steps were run on Linux on
2026-12-27.
