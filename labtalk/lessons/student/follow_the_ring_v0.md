# Follow the Ring v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.follow_the_ring

## Purpose

The pay batch balanced. Now a soldier stands at the counter and asks: "Why is my pay different this
month?" The answer sits in a stack of cards, in the order they were punched. Nobody wants to read
the whole stack for one soldier.

In this lesson you put the same pay run into a network database, the kind that came after files of
cards. There, records are tied to each other. You start at the soldier and follow the ring to every
change, and from a change you step across to the paper form it came from.

**This is a simulation.** The soldiers, the forms and the money are made up. The `CODASYL` command
in DotTalk++ is a teaching layer over ordinary tables. What is real history is under "Source
Story", with its sources.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Set | a tie between one owner record and its member records | `SOLDIER_CHANGES`: a soldier owns pay changes |
| Owner and member | the one, and the many | Spruce Walter, and two pay changes |
| Ring | the members in a row, and after the last comes the first again | `GET NEXT` after the last change |
| Link record | a member of two sets, which joins their owners | a pay change has a soldier and a form |
| Current record | where you are standing now | the soldier you found last |
| Navigation | the program walks from record to record | find, walk, step across, walk |

## Source Story

**The same people as COBOL.** CODASYL was formed in 1959, and one of its committees wrote the first
COBOL [2]. That is the work Grace Hopper took part in, in the lesson The Card That Came Back. Later
a CODASYL group, the Data Base Task Group, worked out how a COBOL program could use a database. Its
reports came out in October 1969 and April 1971 [2].

**UNIVAC and Unisys.** UNIVAC built its own database from those reports: DMS 1100, for its 1100
series computers. COBOL programs used it, with commands such as FIND and GET [4]. UNIVAC's maker
Sperry merged with Burroughs in 1986, and the company became Unisys [7]. The owner of this project
worked with a Unisys CODASYL database at ALCOA. That is the owner's memory, and we do not know yet
which product it was.

**And the Army?** The first JUMPS pay center ran on UNIVAC 494 machines in 1971 [5]. In May 1979 the
Army's finance center put in a new one of the 1100 series [6], and in 1987 upgraded UNIVACs of that
series still ran the pay systems [8]. That is the series DMS 1100 was made for. In 1987 large parts of
the center's systems used a database system that only this maker had [8]. The report does not name
it, and we have found no source that says JUMPS used a CODASYL database. So putting the pay run into
one is our example, not the Army's history.

**The programmer as navigator.** Charles Bachman built the Integrated Data Store at General Electric
and received the Turing Award for 1973 [3]. In the award lecture, "The Programmer as Navigator",
Bachman described a program that moves through a database: from an owner to its members, from a
member to the next one, and from a member back to its owner [1].

## Data / Command Setup

You need the balanced batch of [The Card That Came Back](the_card_that_came_back_v0.md). If you
finished that lesson before this one existed, start its deck again, because `deck.py new` now also
writes down the total of each paper form. In a terminal, in the folder
`labtalk/labs/the_card_that_came_back`:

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
DOTSCRIPT <project folder>/labtalk/labs/follow_the_ring/pay_sets.dts
```

The first must end with `BATCH IN BALANCE: PAY IT`. The second loads three tables and names two
sets. It writes only in `dottalkpp/data/tmp/pay_history`, and makes its tables new each time.

## Student Path

**1. Read the map.** The script ends with the two sets. Draw three boxes, for SOLDIERS, FORMS and
CHANGES, and an arrow from each owner to its members. Which box do two arrows point at?

**2. Find the owner, walk the ring.** Spruce Walter's number is 100608.

```text
CODASYL FIND OWNER SOLDIER_CHANGES 100608
CODASYL WALK
```

Why did this soldier's pay change?

**3. Walk it one step at a time.** Before the last line, predict what comes after the last change.

```text
CODASYL GET FIRST
CODASYL GET NEXT
CODASYL GET NEXT
```

**4. Step across.** One of the two changes came from form 00023. Who else is on that form?

```text
CODASYL FIND OWNER FORM_CHANGES 00023
CODASYL WALK
```

Take the other soldier's number and find out what else happened to that soldier's pay. You went from
a soldier to a form to another soldier, and you never searched the changes yourself.

**5. Lose your way.** Ask for a soldier who does not exist, and then walk:

```text
CODASYL FIND OWNER SOLDIER_CHANGES 999999
CODASYL WALK
```

Whose changes are these? What would a pay clerk have told the soldier at the counter?

**6. Ask a question the map was not made for.** How much housing money, `ADDHSG`, did the whole batch
add? Count how many rings you must walk to find out. Then ask it this way:

```text
SQLSEL SELECT SUM(AMOUNT) AS HOUSING FROM CHANGES WHERE INSTR = 'ADDHSG'
```

**7. Hand it on.** Does every form still add up to what the clerk wrote down?

```text
SQLSEL SELECT f.FORM, f.LINES, f.TOTAL, COUNT(*) AS CARDS, SUM(c.AMOUNT) AS ADDED FROM FORMS f JOIN CHANGES c ON c.FORM = f.FORM GROUP BY f.FORM, f.LINES, f.TOTAL ORDER BY f.FORM
```

## Expected Observations

- **Step 1.** Both arrows point at CHANGES.
- **Step 2.** Two changes: 50.00 out for a savings bond, and 160.00 of travel costs paid back.

```text
    1 -> CHANGES recno 6  FORM=00022  LINE=2  INSTR=DEDBND  STARTS=19830401  AMOUNT=50.00
    2 -> CHANGES recno 10  FORM=00023  LINE=2  INSTR=ADDTRV  STARTS=19830315  AMOUNT=160.00
    -> (back to first)
```

- **Step 3.** Positions 1 of 2, 2 of 2, and then 1 of 2 again. Here the ring starts over without a
  word, so you must notice by yourself that you have been all the way around.
- **Step 4.** Line 1 of the form is soldier 100417, Alder June, with 100.00 out for the family. That
  soldier's ring also has 125.00 of housing money from form 00021.
- **Step 5.** The find fails and says so. The walk then shows Alder June's changes, because Alder
  June is still the current owner. Nothing on the screen of the walk says that the find had failed.
- **Step 6.** All eight soldiers' rings, or all three forms' rings. The SQL line answers 395.00.
- **Step 7.** 290.00, 395.00 and 260.00, the same on both sides, and 945.00 in all.

## How it works

In a file of cards, a soldier and the pay changes belong together only because the same number is
punched in both. To find them you read everything. In a network database the tie itself is part of
the database. That makes the questions the designer thought of quick and easy to follow.

There is a price. The program must know the map, and it must always know where it stands. Step 5
shows how that goes wrong: the program that forgets to check a failed find gives a true answer about
the wrong soldier. Step 6 shows the other price: a question nobody planned a ring for means walking
all of them. SQL took the other road. You say what you want, and the database finds the way.

A pay change is a member of two sets, and that is how a network joins many to many. A soldier can be
on many forms, and a form can have many soldiers, with the pay change in between. Relational tables
kept that idea and call it a link table.

## Through History

| From the pay run | In the network | What changed on the way |
| --- | --- | --- |
| the soldier's number, punched in every card | the set `SOLDIER_CHANGES` | sameness of a number became a tie with a name |
| form and line, columns 75 to 80 | the set `FORM_CHANGES` | the thread back to the paper can now be walked |
| the control total of the batch | `FORMS`, a total for each form | the check became finer: it can say which form is wrong |

Next stop: tables that carry their own field names, asked with SQL. The script
`pay_handover.dts` of the first lesson does that with the same pay run, and steps 6 and 7 gave you a
taste. After that, [The Rules Move In](the_rules_move_in_v0.md) moves the checks of the pay program into
the tables. The question "Why is this soldier paid this much?" must get the same answer at every stop.

## Questions

1. `pay_forms.csv` is written before the cards are punched, by the clerk. Why is that better than
   adding up the cards of each form afterwards?
2. A new form arrives with a change for a soldier who is not in SOLDIERS. Should the database refuse
   it, or keep it without an owner? Who has to decide that, and when?
3. Type `CODASYL LOAD MCC` and `CODASYL SETS` to see a college. Which two record types are members of
   two sets? What do they join?
4. A phone, a map app and a web page all have a "where am I now". Find a case where step 5 could
   happen there.
5. An AI agent works through a list of customers and one lookup fails. What should it check before
   it writes the next letter?

## Where the comparison stops

- There are no real pointers here. The command looks through the member table for matching keys each
  time. In a CODASYL database the ties were kept in the database itself.
- Bachman's program could step from a member straight to its owner [1], and so could a DMS 1100
  program [4]. This command cannot, so in step 4 you read the form number and asked for it. The words
  `FIND OWNER` mean something else here: look up an owner by its number.
- A real program did this in COBOL and could also store, change and remove records. This command only
  reads.
- At the end of a set, DMS 1100 gave the program a status code that said so [4]. This command just
  starts over.
- A real database had a written schema. Here the map is built into the command: the world named PAY.

## Proof Links

- `proof.lesson.follow_the_ring`: every command above, and tests that compare each ring with the
  paper forms
- `docs/cases/CASE_HIST_030_UNISYS_CODASYL_ALCOA.md`: the history case, not yet reviewed

## Sources

None of these was read in full. Open the source before you quote it.

1. Charles W. Bachman, [The Programmer as Navigator](https://fermatslibrary.com/s/the-programmer-as-navigator), Communications of the ACM 16(11), November 1973, pages 653-658.
2. National Bureau of Standards, [CODASYL Data Description Language, Handbook 113](https://nvlpubs.nist.gov/nistpubs/Legacy/hb/nbshandbook113.pdf), January 1974.
3. IEEE Computer Society, [Charles Bachman](https://history.computer.org/pioneers/bachman.html).

4. UNIVAC, [DMS 1100 Data Manipulation Language, Programmer Reference, UP-7992](https://fourmilab.ch/documents/univac/manuals/pdf/Software/UP-7992_DMS_1100_DML_Programmer_Ref_1973.pdf), 1973.
5. J. Claud Wallace Jr., [The Development and Fielding of a Major Computer System: JUMPS-Army](https://apps.dtic.mil/sti/pdfs/AD0764799.pdf), US Army War College, 1972.
6. Georgia Institute of Technology, [Automating the Exchange of Military Personnel Data, Appendices, Volume II](https://apps.dtic.mil/sti/pdfs/ADA110066.pdf), June 1981, Army papers of 15 and 30 May 1979.
7. Wikipedia, [Unisys](https://en.wikipedia.org/wiki/Unisys).
8. US General Accounting Office, [GAO/IMTEC-88-14BR](https://gao.justia.com/department-of-defense/1987/12/adp-procurement-imtec-88-14br/IMTEC-88-14BR-full-report.pdf), December 1987, appendices II and V.

## Instructor Notes

- Allow about 45 minutes after The Card That Came Back (an estimate, not yet timed with a class).
- It works without a computer: tie ten cards to eight name tags and three forms with two colors of
  string, and let students walk the string.
- Step 5 is the heart of the lesson. Let students say whose pay it is before they look at the number.
- Three Things Called a Set compares this meaning of "set" with two others in the same system.

## Next Gate

The owner checks the history, and names the Unisys product if it comes back to mind. Then a student who did not write the
lesson follows it on Windows. All steps were run on Linux on 2026-12-27.
