# Score the Database Against Codd v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.score_against_codd

## Purpose

In 1985 Edgar Codd published a list of rules, numbered 0 to 12, for deciding whether a product may
call itself a relational database. In this lesson you use his list as a scorecard, and the system
you score is the one you are typing in.

You will not find a perfect score. You will find rules that are kept, rules that are bent, and rules
that are broken, and you will see what each one costs. **We use Codd's rules to examine our own
system. We do not claim that it is fully relational.**

**This is a simulation.** The tool shed, its members and its loans are made up.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Relational | all information is values in tables, and is handled as sets of rows | a question names values, not places |
| Record-at-a-time | one record is current, and you move from it to the next | `GO TOP`, `SKIP` |
| Catalog | the tables in which a database describes itself | SYSFKEY |
| NULL | a mark for "we do not know" | the phone of Omar Beech |
| View | a saved question that is read like a table | RIVERTON |

## Source Story

Codd is the author of the relational model. By 1985 the word "relational" was good for sales, and
products used it freely. Codd answered in two articles in Computerworld, in October 1985, with the
list [1]. It is a demanding list. Writers do not agree on how products do: one book from 1999 says
that most pass the test, and one from 2007 says that no system meets all twelve [1].

DotTalk++ has two parents. One is dBASE, where you stand on a record and move. The other is SQL,
where you describe a set. That is why it is a good system to score: the two answers are side by side.

## The Rules in Short

These are our words, not Codd's. Read the source before you quote a rule.

| Rule | In short |
| --- | --- |
| 0 Foundation | the system manages its data entirely by relational means |
| 1 Information | everything is a value in a table, and nothing is stored in another way |
| 2 Guaranteed access | table, key and column are enough to find any value |
| 3 Missing values | "not known" and "does not apply" have their own marks, which are not blank and not zero |
| 4 Catalog | the database describes itself in tables, read with the same language |
| 5 One full language | one language defines tables, views and rules, changes data, gives permissions, and begins and ends transactions |
| 6 View updating | a view that could be updated can be updated |
| 7 Sets in, sets out | insert, update and delete work on many rows at once |
| 8 Physical independence | a change in storage or indexes does not change a program |
| 9 Logical independence | a table can be split without loss, and programs do not notice |
| 10 Integrity independence | rules about data are written in that language and kept in the catalog |
| 11 Distribution independence | programs do not notice where the data is |
| 12 No subversion | a record-at-a-time language cannot get around the rules |

## Data / Command Setup

You need two windows. DotTalk++ stays open in one, and the other is a terminal for the `python` commands.
In the terminal, go to the folder `labtalk/labs/score_against_codd`:

```text
python shed.py new
```

In the other window, go to the project folder and start DotTalk++. On Windows that is `.\datarun.ps1`.
Then type this in DotTalk++, with the full path of the project on your computer:

```text
DOTSCRIPT <project folder>/labtalk/labs/score_against_codd/make_shed.dts
```

That makes MEMBERS and LOANS, with four records each. It writes only in
`dottalkpp/data/tmp/codd/shed`. If you get lost, run the script again: it makes both tables new. The view
of step 6 stays, so if you had made it, also type `VIEW DROP RIVERTON`.

Steps 1 to 4 only read. From step 5 on you change this practice copy. Never try these steps on real
data.

## Student Path

**Before you start, predict.** Copy the table above and give each rule a guess: kept, partly, or not
kept. Do not change a guess later. The rules you guessed wrong are the ones you learn from.

**1. One question, two ways (rules 1 and 2).** Who is the second member? First stand on a record and
move:

```text
SELECT 1
GO TOP
SKIP
? NAME
? RECNO()
```

Now ask with values only:

```text
SQLSEL SELECT NAME FROM MEMBERS WHERE MEMBER = 'M02'
```

Which of the two would still be right if somebody sorted the file?

**2. What we do not know (rule 3).** One member gave no phone number. Predict how many rows each
question returns, and then run them:

```text
SQLSEL SELECT NAME FROM MEMBERS WHERE PHONE = NULL
SQLSEL SELECT NAME FROM MEMBERS WHERE PHONE IS NULL
SQLSEL SELECT NAME FROM MEMBERS WHERE PHONE <> '555-0101'
```

Four members, and one of them has 555-0101. Who is missing from the last answer, and why?

**3. The database describes itself (rule 4).** LOANS may only name a member who exists. Where is that
rule written down?

```text
SELECT 3
USE &_DATA/tmp/codd/shed/schemas/SYSFKEY
SQLSEL SELECT TABLE_NAME, PARENT_NAME, PARENT_KEY, ENFORCE FROM SYSFKEY WHERE ACTIVE = 'T'
```

The rule is a row in a table, and you read it with the language you use for loans. The commands of
DotTalk++ are listed in a table too:

```text
SELECT 4
USE &_DATA/metadata/SYSCMD
SQLSEL SELECT CAN_NAME, TYPE FROM SYSCMD WHERE CAN_NAME = 'FKEY'
```

Keep both in mind for step 9. One of these tables only tells you about the system. The other one runs
it.

**4. One language for everything? (rule 5).** Try to make a table in SQL:

```text
SQLSEL CREATE TABLE RAKES (RAKE CHAR(3))
```

**5. Move the furniture (rule 8).** Ask a question, and look at the first record:

```text
SELECT 2
SQLSEL SELECT LOAN, TOOL FROM LOANS WHERE MEMBER = 'M03' ORDER BY LOAN
GO TOP
? LOAN
```

Now add an index, and do exactly the same again:

```text
INDEX ON MEMBER TAG MEMBER
SQLSEL SELECT LOAN, TOOL FROM LOANS WHERE MEMBER = 'M03' ORDER BY LOAN
GO TOP
? LOAN
```

One way of asking gave the same answer by a faster road. The other gave a different record. Which?

**6. A window on a table (rules 6 and 9).** Save a question as a view, read it, and try to correct a
phone number through it:

```text
VIEW ADD RIVERTON AS SELECT MEMBER, NAME, PHONE FROM MEMBERS WHERE TOWN = 'RIVERTON'
SQLSEL SELECT NAME, PHONE FROM RIVERTON ORDER BY NAME
SQLSEL UPDATE RIVERTON SET PHONE = '555-0199' WHERE MEMBER = 'M01'
```

Is it clear which record that update means? Could the system have done it?

Now split the table. The phone numbers move to a table of their own, and the view is defined again:

```text
SELECT 5
CREATE X64 PHONES (MEMBER C(3), PHONE C(8))
SQLSEL INSERT INTO PHONES (MEMBER, PHONE) VALUES ('M01', '555-0101')
SQLSEL INSERT INTO PHONES (MEMBER, PHONE) VALUES ('M03', '555-0103')
SQLSEL INSERT INTO PHONES (MEMBER, PHONE) VALUES ('M04', '555-0104')
SQLSEL UPDATE MEMBERS SET PHONE = NULL WHERE PHONE IS NOT NULL
VIEW DROP RIVERTON
VIEW ADD RIVERTON AS SELECT m.MEMBER AS MEMBER, m.NAME AS NAME, p.PHONE AS PHONE FROM MEMBERS m LEFT JOIN PHONES p ON p.MEMBER = m.MEMBER WHERE m.TOWN = 'RIVERTON'
SQLSEL SELECT NAME, PHONE FROM RIVERTON ORDER BY NAME
```

The last line is the question you asked before the split, letter for letter.

**7. Many rows at once (rule 7).** Give one member a day more on every loan. Then try to lend a rake
to everybody in Hillside with one statement:

```text
SQLSEL UPDATE LOANS SET DAYS = DAYS + 1 WHERE MEMBER = 'M03'
SQLSEL SELECT LOAN, DAYS FROM LOANS ORDER BY LOAN
SQLSEL INSERT INTO LOANS (LOAN, MEMBER, TOOL, DAYS) SELECT 'L09', MEMBER, 'RAKE', 1 FROM MEMBERS WHERE TOWN = 'HILLSIDE'
```

**8. Who keeps the rules? (rules 10 and 12).** Lend a rake to a member who does not exist. First with
SQL, and then the old way, one record at a time:

```text
SELECT 2
SQLSEL INSERT INTO LOANS (LOAN, MEMBER, TOOL, DAYS) VALUES ('L05', 'M99', 'RAKE', 2)
GO TOP
REPLACE MEMBER WITH 'M99'
? MEMBER
```

[The Rules Move In](the_rules_move_in_v0.md) is a whole lesson about rule 10. Here we go on to rule
12: is there a back door? Close the tables:

```text
CLOSE ALL
```

In the terminal, let a Python program write to the file. It uses pydottalk, the project's own Python
module, which reads and writes one record at a time. If you do not have it, read this step in
[the saved run](../../proofs/runs/20261230_score_against_codd_cloud.txt).

```text
python shed.py back_door
```

The module works only with the Python it was built for. On Windows that is the project's own Python
3.12, so type `..\..\..\.venv312\Scripts\python.exe shed.py back_door` instead.

Back in DotTalk++, look for the loan in two ways, and then ask for an inspection:

```text
SELECT 1
USE MEMBERS
SELECT 2
USE LOANS
SQLSEL SELECT LOAN, MEMBER, TOOL FROM LOANS ORDER BY LOAN
SQLSEL SELECT LOAN, MEMBER, TOOL FROM LOANS WHERE MEMBER = 'M99'
FKEY VALIDATE
```

Compare the two lists. What did the Python program break, besides the
rule about members? Repair it:

```text
SQLSEL DELETE FROM LOANS WHERE LOAN = 'L99'
FKEY VALIDATE
```

**9. The catalog is live (rules 4 and 5).** In step 3 you read the row that holds the rule. Now
change that row, with plain SQL, and try the rake again:

```text
SELECT 3
USE &_DATA/tmp/codd/shed/schemas/SYSFKEY
SQLSEL UPDATE SYSFKEY SET ENFORCE = 'SOFT' WHERE FKEY_NAME = 'LOANS_MEMBERS' AND ACTIVE = 'T'
SQLSEL INSERT INTO LOANS (LOAN, MEMBER, TOOL, DAYS) VALUES ('L06', 'M99', 'RAKE', 2)
FKEY VALIDATE
```

Put it right, and check that the rule is back:

```text
SQLSEL DELETE FROM LOANS WHERE LOAN = 'L06'
FKEY ENFORCE LOANS_MEMBERS
SQLSEL INSERT INTO LOANS (LOAN, MEMBER, TOOL, DAYS) VALUES ('L07', 'M99', 'RAKE', 2)
```

**10. Score somebody else.** SQLite comes with Python and is in very many phones and browsers. In the
terminal:

```text
python shed.py sqlite
```

Which of our weak points does it share? Which is its own?

**11. Fill in your scorecard,** with one line of evidence for every rule: the command, and what it
printed. Then compare it with ours below.

## Expected Observations

- **Step 1.** `BEECH OMAR`, record 2, both ways. The record number is a place, not a value of the
  member.
- **Step 2.** 0 rows, 1 row (`BEECH OMAR`), 2 rows (`CHERRY LENA`, `ELM PETER`). Is an unknown number
  different from 555-0101? Unknown, so Omar is left out.
- **Step 3.** `LOANS | MEMBERS | UK_MEMBERS | HARD`, and `FKEY | command`.
- **Step 4.** `SQLSEL: that is not a statement`. Tables are made with other commands: `CREATE`, `DDL`.
- **Step 5.** SQL gives `L01 | LADDER` and `L03 | SAW` both times. The second time it also says that it
  used the index: `WHERE access path -- CDX seek`. But `GO TOP` goes to `L01` before the index, and to
  `L02` after it.
- **Step 6.** Two members, then a refusal:

```text
SQLSEL: 'RIVERTON' is a view, and a view is read-only. Change the table it reads.
```

  After the split the same question gives the same two members and phone numbers.
- **Step 7.** Loans L01 and L03 go to 8 and 11 days in one statement. The INSERT with a SELECT in it is
  refused: `SQLSEL: INSERT requires a VALUES clause.`
- **Step 8.** Both are refused, with the same message, and the record still says `M01`:

```text
23000: MEMBER = M99 names no record of MEMBERS
```

  The Python program is not refused. After it, the list of all loans shows L99 for member M99. The
  question `WHERE MEMBER = 'M99'` finds **0 rows**, because it uses the index, and nobody told the
  index about the new record. `FKEY VALIDATE` finds it: `record 5: MEMBER = M99`.
- **Step 9.** The changed row turns the rule off: the loan goes in, and `FKEY VALIDATE` says `FAILED`.
  After `FKEY ENFORCE` a loan for M99 is refused again. (It has a new
  number, L07, because a deleted record still holds L06 and would be refused for that reason instead.)
- **Step 10.** SQLite also refuses to update the view. It takes the loan of a member who does not
  exist, until `PRAGMA foreign_keys = ON`.

## Our Scorecard

| Rule | Score | Evidence |
| --- | --- | --- |
| 0 Foundation | not kept | tables are made outside SQL (step 4), and a record can be reached and changed without it (steps 1 and 8) |
| 1 Information | partly | SQL sees only values; record numbers and a current record exist beside them (step 1) |
| 2 Guaranteed access | kept here | step 1. MEMBERS has a unique key. A table made without a key has no such promise |
| 3 Missing values | partly | step 2: SQL keeps "not known" apart from blank, for a field that was declared to allow NULL. But there is one mark, and Codd also asks for "does not apply" |
| 4 Catalog | mostly | steps 3 and 9 for foreign keys. SYSCMD is a list made from the source code |
| 5 One full language | not kept | step 4. SQL here changes data, but does not define tables or views |
| 6 View updating | not kept | step 6 |
| 7 Sets in, sets out | partly | step 7: UPDATE and DELETE yes, INSERT from a SELECT no |
| 8 Physical independence | SQL yes, dBASE side no | step 5 |
| 9 Logical independence | reading yes, writing no | step 6: rule 6 stands in the way |
| 10 Integrity independence | partly | step 8: the rule is in the catalog, but it is written with DDL and FKEY, not in SQL |
| 11 Distribution independence | not tested | everything here is on one computer. Codd lets such a system pass if its language would not have to change [4]; we did not look into that |
| 12 No subversion | not kept | DotTalk++'s own record commands obey, but the Python module does not (step 8). Step 9 is another matter: there SQL itself changed the rule, and the question is who may do that (rule 5) |

You may disagree with a score. Then say which observation makes you disagree. That is how such a list
should be used.

## What the Scores Teach

**The rules lean on each other.** The Python program broke rule 12, and after that rule 8 failed too:
adding an index should never change an answer, and now it did. Rule 9 stops halfway because of rule 6.

**A broken rule can be a choice.** `GO TOP` and `SKIP` are what dBASE users come for. The price is in
step 5. SQLite leaves its check off so that old databases keep working [2]. Ask what a product gets
in return, and whether it tells you.

**A live catalog has two edges.** It is good that the rule is a row that the engine obeys, because
then the description cannot disagree with the behaviour. But whoever may change the row may change the
rule. That is why Codd's language must also give permissions (rule 5).

## Questions

1. Name a question that `GO TOP` and `SKIP` answer well and SQL answers badly. Is there one?
2. RIVERTON could have been updated in step 6 before the split. Think of a view that no system could
   update. What makes the difference?
3. Which two rules would you repair first if the shed were a bank? Why those?
4. An index should not change an answer. What could the engine do when it finds that a file was
   changed from outside?
5. Pick a product you use, such as a spreadsheet or another database. Score it on rules 1, 3 and 12,
   with evidence.

## Where the Comparison Stops

- We tested one or two cases for each rule. A test can show that a rule is broken. It cannot prove
  that a rule is always kept.
- The scores are about this version, on the date below.
- Codd's list is one opinion about what matters. It says nothing about speed, price or ease of use.
- We did not test permissions, several users at once, or data on several computers.

## Proof Links

- `proof.lesson.score_against_codd`: every command above, in this order, and the tests
- [The Rules Move In](the_rules_move_in_v0.md) and its proofs, for rule 10

## Sources

We have not seen Codd's two articles of 1985. The rules above come from [1], checked against the short
list in [3] and against Codd's own report of 1986 [4], which we read through a summary and not word for
word. Open the report before you quote it.

1. Wikipedia, [Codd's 12 rules](https://en.wikipedia.org/wiki/Codd%27s_12_rules). It cites E. F. Codd,
   "Is Your DBMS Really Relational?" and "Does Your DBMS Run By the Rules?", Computerworld, 14 and 21
   October 1985, and the two books of 1999 and 2007.
2. SQLite, [Quirks, Caveats, and Gotchas](https://www.sqlite.org/quirks.html), on foreign keys, and
   [CREATE VIEW](https://www.sqlite.org/lang_createview.html), on read-only views. Read in part.
3. Computerworld, [Codd's 12 Rules](https://www.computerworld.com/article/2784925/codd-s-12-rules.html),
   2 September 2002. It leaves out rule 0.
4. E. F. Codd, "The Twelve Rules for Determining How Relational a DBMS Product Is", The Relational
   Institute, report EFC-6, 16 May 1986: [a copy from an old CD-ROM](https://discmaster.textfiles.com/view/18224/World_Of_Computer_Software-02-387-Vol-3of3.iso/c/coddrule.zip/CODDRULE.TXT).

## Instructor Notes

- Steps 1 to 7 fit one class hour, and steps 8 to 11 another (an estimate, not timed with a class).
- Collect the predictions before step 1. The talk about wrong guesses is the best part.
- Step 8 needs pydottalk, which is built from source and is not in the release zip. Without it, show
  the proof on the screen and go on with step 9.
- Boyce-Codd normal form is another subject: it is about the design of tables, not about products.

## Next Gate

A student who did not write the lesson follows it on Windows, with step 8. Claude ran steps 1 to 10 on
Linux (2026-12-30 UTC) and on Windows (2026-12-31 PT).
