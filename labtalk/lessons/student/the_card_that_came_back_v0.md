# The Card That Came Back v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.the_card_that_came_back

## Purpose

It is 1983. A soldier's housing money changed, so a clerk fills in one line of a paper form. Each
line is one instruction, one letter to a box. Somebody punches the line into a card. The card goes
into a batch with other cards, and the big computer reads the batch. If one hole is wrong, the card
comes back, and the soldier waits.

In this lesson you are the finance office. You get three paper forms with ten lines on them, and a
deck of cards with mistakes in it. You run the pay program, fix what comes back, and run it again. When the batch is
right, you hand it on to the next kind of database.

**This is a simulation.** The soldiers, the instructions, the card layout and the money are made
up. They are not the Army's. What is real history is under "Source Story", with its sources.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Instruction and arguments | what to do, then what to do it with | `ADDHSG`, then soldier, date and amount |
| Field | a place for one fact | columns 24 to 30 hold the amount, and nothing else says so |
| Fixed-length record | every record has the same length and layout | one card, 80 columns |
| Batch | many records handled together, later | the ten lines of one day |
| Edit | a check that a value could be right | there is no February 31 |
| Reject | a record sent back with a reason | `R4 NO SUCH DATE` |
| Control total | a sum made before punching, compared after | the forms add up to 945.00 |

## Source Story

**The Army's pay system.** JUMPS is the Joint Uniform Military Pay System. The Army started it
worldwide between July and December 1971. Its first center ran on UNIVAC 494 computers and tape,
with one pay run a month that took six days [1]. The center got a newer UNIVAC in
May 1979 [9], and that series still ran the pay systems in 1987 [10]. Much of the input was punched cards [2]. In 1978
auditors counted the cards that JUMPS sent back: 1 in 100 at Fort Campbell and 3.6 in 100 at Fort
Bragg. Putting a rejected card right took both posts six days on average [3].

**The form.** The shape of our form comes from the memory of the owner of this project, who worked
in an Army finance office in the 1980s: about 5 by 7 inches, in duplicate, about four rows of
character boxes with no gaps and no headings, the first six or so darker, probably the instruction,
with its arguments after it.
The real one carried a DD number. We have not found a picture of it yet. The office worked out each
soldier's pay and travel money and coded the card to match. A 1978 Army report on JUMPS speaks of
"transaction mnemonics" [3], short codes that say what to do, which fits this memory.

**Who is this?** The armed forces gave up their own service numbers for Social Security numbers. The
Army changed on July 1, 1969 [8]. So the real cards probably carried a Social Security number, but
we have not seen one. Our soldiers have made-up six-digit numbers instead, because no real person's
number belongs in a lesson. The owner also remembers a key made of the first four letters of the
last name and the last four of the first name, perhaps for looking people up on microfiche.

**Grace Hopper.** Hopper joined the Navy Reserve in December 1943 and learned to program on the
Mark I at Harvard [4]. At the company that built UNIVAC, Hopper's team had FLOW-MATIC running in
1956, a language that used words. In 1959 Hopper took part in the conference that set out to make
one common business language, COBOL [5]. The Navy called Hopper back in 1967 [6] to help make its
computer languages the same everywhere [5]. Hopper left UNIVAC in December 1971 [4], as the Army
was finishing its move to a pay system on UNIVAC machines.

**Where the connection stops.** Hopper served in the Navy, and JUMPS here is the Army's. We found
no source that says Hopper worked on JUMPS, or which language the Army's pay programs were
written in. The pay program in this lesson is in COBOL because we chose it. What ties the two
together is the problem: a pay clerk and a computer must mean the same thing by the same words.
A line on the form is already a small program, one instruction with its arguments. Hopper's idea
was to let such instructions be words.

## Apps, dataset and commands

- `labtalk/labs/the_card_that_came_back/punch_a_card.html`: open it in a browser
- `labtalk/labs/the_card_that_came_back/deck.py`: Python 3.10 or newer, nothing to install
- `dottalkpp/data/projects/cobol/src/pay_cards.cob`: the pay program, in COBOL
- DotTalk++ with `COBOL TEST`, `DOTSCRIPT` and `SQLSEL`; GnuCOBOL (`cobc`)
- Dataset: eight made-up soldiers and ten made-up form lines, inside `deck.py`

Nothing you do here can harm the project. `deck.py new` always gives you a fresh deck.

## Setup

Open a terminal in the top folder of the project.

```text
cd labtalk/labs/the_card_that_came_back
python deck.py new
python deck.py forms
```

The second command shows the three forms as the clerk wrote them, and which boxes hold what. The
form itself does not say it. Keep both in view.

## Student Path

**1. Punch a card.** Open `punch_a_card.html`. Click on a line, or empty the form and
write your own. How many holes does a letter take? A digit? Then press "Slip the amount one column left". What does the machine
read now?

**2. Predict first.** The deck was punched by somebody in a hurry. Before you run it, write down
three mistakes a program could catch, and one it could not.

**3. Run the batch.** In DotTalk++:

```text
COBOL TEST pay_cards.cob
```

Without DotTalk++, `python deck.py run` does the same.

**4. Look at a card that came back.**

```text
python deck.py show 3
```

Find the wrong column. Which two holes are where one should be?

**5. Fix the rejects.** For each one, find its form and line and compare. These commands punch a
card again and take a card out:

```text
python deck.py rekey 3 AMOUNT 0009000
python deck.py pull 11
```

Work out the commands for cards 5 and 7 yourself. Fix card 3 first, and pull card 11 last.

**6. Run it again.** No card is rejected now. Is the batch right? Read the last lines.

**7. Find the card nobody rejected.** The cards add up to more than the forms. Take the
difference and divide it by 9. Then look for that number on the forms.

**8. Fix it, and run it a third time.** Wait for `BATCH IN BALANCE: PAY IT`.

**9. Hand it on.** The pay program has now written its result for the next database. In DotTalk++,
with the full path of the project on your computer:

```text
DOTSCRIPT <project folder>/labtalk/labs/the_card_that_came_back/pay_handover.dts
```

It puts the soldiers and their pay changes in two dBASE tables and asks four questions.

## Expected Observations

- **Step 1.** A letter takes two holes and a digit takes one. After the slip, 75.00 is 750.00, and
  the card still passes.
- **Step 3.** Eleven cards read, seven accepted, four rejected:

```text
CARD    3  FORM 00021 LINE 3  ADDFOD DOUGL  REJECT  R5 AMOUNT IS NOT A NUMBER
CARD    5  FORM 00022 LINE 1  ADDHSG CEDAR  REJECT  R3 NAME DOES NOT MATCH THE NUMBER
CARD    7  FORM 00022 LINE 3  ADDHSG HAZEL  REJECT  R4 NO SUCH DATE
CARD   11  FORM 00021 LINE 2  DEDBND BIRCH  REJECT  R6 THIS LINE IS ALREADY PAID
```

- **Step 4.** Column 29 holds the letter O (rows 11 and 6) and not a zero (row 0).
- **Step 6.** Ten cards read, ten accepted, and still this:

```text
TOTAL OF FORMS         945.00
TOTAL OF CARDS       1,620.00
DIFFERENCE             675.00
HOLD THE BATCH: CARDS AND FORMS DO NOT AGREE
```

- **Step 7.** 675.00 divided by 9 is 75.00. That is form 00022, line 4, Juniper Carl's food
  money. The card says 750.00.
- **Step 8.** Both totals are 945.00, and the program hands on two files.
- **Step 9.** The tables give the same ten changes and the same 945.00. Spruce Walter's pay went from
  913.00 to 1023.00. Two lines explain it: form 00022 line 2 (50.00 out) and form 00023 line 2
  (160.00 of travel costs paid back). For all soldiers, 5825.00 became 6320.00. The simulation
  adds everything into one figure. In life, housing money comes every month and a trip is paid
  back once.

## How it works

A rule can only ask whether a value **could** be right. 750.00 is a fine number, so no rule
stopped it. The control total asks something else: does the whole batch still say what the paper
said? Somebody added up the forms before anyone touched the keypunch.

Why divide by 9? Moving a number one place to the left multiplies it by 10. The error is then ten
times the number less the number itself, which is 9 times the number. Swapping two digits that
stand side by side also gives an error you can divide by 9. Bookkeepers used this long before
computers.

## Through History

The pay run is over, but the data goes on. This is the first link in a chain that LabTalk is
building, from paper to the cloud. Each stop takes the last one's data and hands on its own.

| From the cards | In the dBASE tables | What changed on the way |
| --- | --- | --- |
| columns 24 to 30, `0007500` | `AMOUNT`, 75.00 | the decimal point is now in the data |
| columns 18 to 23, `830301` | `STARTS`, March 1, 1983 | two digits of the year became four |
| the layout, in the program | the field names, in the table itself | the next program needs no copy of the layout |
| form and line, columns 75 to 80 | `FORM`, `LINE` | nothing: they are the thread back to the paper |

The network database came between the two: the lesson [Follow the Ring](follow_the_ring_v0.md) puts
this same pay run into one.

A batch that is held hands on no rows. An error that crosses is harder to find at every later stop.

## Questions

1. Card 5 carried the number of another real soldier in the file. What would have happened if the
   program had checked the number and not the name?
2. The card has two digits for the year. The program writes `19` in front. What goes wrong with a
   soldier who joins in 2001? Whose mistake is it?
3. If two cards were wrong, by 675.00 too much and 675.00 too little, what would the program say?
   Invent a check that would notice.
4. A web form today can refuse February 31 while you type. Which of the six reasons could it
   catch, and which mistake would it still let through?
5. An AI program reads a photo of a paper form and types in the amount for you. What could play
   the part of the control total?
6. Hopper wanted programs that people in business could read. Open `pay_cards.cob` and read
   `EDIT-THE-CARD` aloud. What can someone who never programmed understand, and what not?
7. Make a key for each soldier from the first four letters of the last name and the last four of
   the first name, such as `CEDARUTH`. Invent two soldiers who get the same key. When is such a key good enough, and
   when must a number do the work?
8. Type `HELP REPLACE` in DotTalk++. Which part of that command is the instruction, and which are
   the arguments? What does DotTalk++ use where the form had only a place in the row?

## Where the comparison stops

- The real system had far more rules and codes than six, and a soldier's record was much longer.
- In 1979 the Army began to test JACS, which let finance offices type pay changes at a terminal and
  check them before sending [9]. The owner remembers the terminals
  arriving in the field around 1986, and before them a separate travel system on Wang computers in a
  local network. Both are memories, and the dates are uncertain.
- Your second run takes a second. For a finance office in 1978 a reject took days.
- The machine code of the holes is the common one for capital letters and digits [7]. The layout
  of the columns is ours.
- The shape of the form is a memory, not a copy. The instructions on it are ours, and so are the
  columns of the card. A picture of the real form would settle them.

## Proof Links

- `proof.lesson.the_card_that_came_back`: every command above, and 300 damaged decks judged twice
- `docs/cases/CASE_HIST_020_JUMPS_73C_ARMY_SYSTEM.md`: the history case, not yet reviewed

## Sources

None of these was read in full. Open the source before you quote it.

1. J. Claud Wallace Jr., [The Development and Fielding of a Major Computer System: JUMPS-Army](https://apps.dtic.mil/sti/pdfs/AD0764799.pdf), US Army War College, 1972.
2. Raymond S. Allred Jr., [An Army Bank: Five Steps Beyond JUMPS-Army](https://apps.dtic.mil/sti/pdfs/AD0747842.pdf), 1972.
3. [COPPER final report](https://apps.dtic.mil/sti/pdfs/ADA055049.pdf), May 1978, annex III of appendix A, and page B-2 for the mnemonics.
4. Naval History and Heritage Command, [Grace Hopper](https://www.history.navy.mil/browse-by-topic/people/namesakes/grace-hopper.html).
5. Yale University, [Biography of Grace Murray Hopper](https://president.yale.edu/biography-grace-murray-hopper).
6. Naval History and Heritage Command, [Hopper, Grace Murray](https://history.navy.mil/research/library/research-guides/modern-biographical-files-ndl/modern-bios-h/hopper-grace-murray-text.html).
7. [FIPS PUB 14, Hollerith Punched Card Code](https://nvlpubs.nist.gov/nistpubs/Legacy/FIPS/fipspub14.pdf), 1971.
8. National Archives, [Social Security Numbers](https://www.archives.gov/personnel-records-center/social-security-numbers).
9. Georgia Institute of Technology, [Automating the Exchange of Military Personnel Data, Appendices, Volume II](https://apps.dtic.mil/sti/pdfs/ADA110066.pdf), June 1981, Army papers of 14, 15 and 30 May 1979.
10. US General Accounting Office, [GAO/IMTEC-88-14BR](https://gao.justia.com/department-of-defense/1987/12/adp-procurement-imtec-88-14br/IMTEC-88-14BR-full-report.pdf), December 1987, appendices II and V.

## Instructor Notes

- Allow about 60 minutes (an estimate, not yet timed with a class).
- It works well with roles: a clerk, a punch operator, a second operator who checks, and the
  computer center. Only the center may run the program.
- Without computers, print the page `punch_a_card.html` and let students mark the holes by hand.
- Collect the predictions of step 2 first. Most lists will miss the card that is wrong and valid.
- Pairs well with Explained Is Not Correct: a card can pass every rule and still be false.

## Next Gate

The owner checks the history, and the form against a picture or the 1981 manual, if one can be had. Then a student
who did not write the lesson follows it on Windows. All steps were run on Linux on 2026-12-27.
