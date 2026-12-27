# How Much Should We Make? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.how_much_should_we_make

## Purpose

Yogurt can't wait. If the creamery makes too little, a store gets half of what it ordered. If it makes too much, the yogurt gets too old and is thrown out. Milk comes three times a week, whatever anybody ordered.

You will choose the rule that decides. Then you will find out that the rule the creamery uses is not the best one, and that finding the best one is harder than it looks.

## Source story

The company is Long Tom Creamery, near Eugene, Oregon. **It is fictional, and so are its owners, workers, farms and customers.** Its costs, prices and volumes are estimates.

Its rule was a guess, and Claude made it: "when every kind of yogurt has one usual week of orders on the shelf or on its way, the next milk becomes cheese". Nobody had tried another number before this lesson was written.

The question itself is famous. It is often told about someone who sells newspapers, who must buy them in the morning before knowing how many people will want one
([MIT OpenCourseWare 15.772J](https://ocw.mit.edu/courses/15-772j-d-lab-supply-chains-fall-2014/6952be57b43aa185119c6f114908bcc5_MIT15_772JF14_Newsboy.pdf)).

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Usual week | what the stores order in a normal week | about 6,000 tubs of plain |
| Cover | how many usual weeks are on the shelf or on their way | your number |
| Short | ordered and not sent | the store has an empty place |
| Too old | still here two weeks after it was made | thrown out |
| Trade-off | less of one bad thing means more of another | short against too old |
| Luck | what would be different if the same year came again | what step 7 shows |

## App, data and command

- Python 3. Nothing else to install, and no internet needed.
- One command: `labtalk/labs/how_much_should_we_make/how_much.py`
- Data: one invented business year, 2025, made again with your rule.

**Safety.** The program works in a temporary folder and deletes it afterwards. It changes no project file, so you can run it as often as you like.

## Student Path

Open a terminal in the top folder of the project. On Windows, if `python` is not found, type `.venv312\Scripts\python.exe` in its place.

**1. What is worse?** See what one tub brings in and costs:

    python labtalk/labs/how_much_should_we_make/how_much.py --one

Take plain. The workers are paid either way, so leave the hours out. How much does the creamery lose when a store wants a tub and there is none? How much when a tub is made and nobody
buys it? Which mistake is dearer?

**2. Choose a rule.** Write down how many weeks of cover you would keep, and why. Remember that a tub must leave within two weeks, and that it spends the first two workdays waiting for the lab.

**3. See the creamery's rule at work.**

    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 1 --kinds

Work out what share of the plain yogurt that stores ordered they didn't get. Is that good? What would a store do?

**4. Go to the ends.** Predict both before you run them:

    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 0.5
    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 3 --kinds

With three weeks of cover, yogurt runs short and gets too old in the same year. How can both be true?

**5. Try your own,** and some numbers around it. Several at once make several years:

    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 0.75 1 1.25 1.5 2

Draw the profit against the weeks. Where would you look for the top?

**6. Look closer.**

    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 1 1.1 1.2 1.25 1.3 1.4

Does the line go up and then down? Would you tell the owner "1.1 weeks is best"?

**7. Live the year again.** The same creamery and the same stores, but other luck: other milk, other losses, other vats that fail.

    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 1 1.1 1.25 1.5 --seed 3
    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 1 1.1 1.25 1.5 --seed 4

Try two seeds of your own. Which rule would you choose now, if you don't know which year is coming?

**8. Decide, and say who feels it.** Write your rule in one sentence. Then one line each for the stores, the farmers, the workers and the owners: is it better for them or worse than the rule of one week?

## Expected Observations

The company's data is still growing, so your numbers may differ a little from these. They were printed on 2026-12-26 (UTC).

**Step 1.** A plain tub that is missing loses $3.99 less the parts we didn't use, $1.49: about $2.50. A plain tub that gets old loses its parts, $1.49, and perhaps less, because the milk had to
be paid anyway. So it is better to make a little too much than a little too little. For a tub of strained it is the other way around: $1.86 against $4.08.

                  a store pays   parts   hours
    plain                 3.99    1.49    0.32
    honey                 4.69    2.09    0.32
    berry cup             1.40    0.48    0.12
    strained              5.94    4.08    1.20

**Step 3.** About one tub of plain in thirty was missing:

                  filled   ordered      sent     short   too old
    plain        300,769   312,570   302,508    10,062         0
    honey         73,881    74,370    72,672     1,698         5
    berry cup    279,777   283,314   280,254     3,060         0
    strained      15,388    15,486    15,378       108         0
    cheese         3,841     3,324     2,646       678         0

Almost nothing got too old. That sounds like a success. It is a sign that the rule is too careful.

**Steps 4 to 6.**

    weeks  vats of cheese  yogurt short  yogurt too old  profit before business tax
        0              72       104,190              12                    -122,984
      0.5              62        86,796             168                     -90,981
     0.75              48        57,234               9                     -45,407
        1              27        14,928               5                      12,860
      1.1              16         6,306             201                      24,810
      1.2              17         5,310             238                      13,656
     1.25              13         1,776              79                      14,588
      1.3              12         3,198           1,484                         542
      1.4              11         3,144           3,828                         135
      1.5              10         3,144           3,859                       1,844
        2               1         3,144          10,552                     -19,406
        3               0         3,150          17,272                     -20,663

Too little costs far more than too much here. With three weeks of cover both go wrong. On May 9 the stores wanted 780 tubs of plain and got none. There were 2,736 on the shelf, but the lab
had not answered for them yet, and over the year 10,169 berry cups got too old. A vat makes one kind, it can't be changed afterwards, and it comes when there is milk, not when somebody asks.

From 1 to 1.5 the profit jumps up and down. A small change in the rule moves one vat by a day, and everything after it is different. The 1.1 is a lucky number of this year, not a law.

**Step 7.** We made the recorded year and 11 others with each rule:

| Weeks | Profit on average | Worst year | Best year | Best of the six, in how many years |
| ---: | ---: | ---: | ---: | ---: |
| 0.5 | -$89,288 | -$111,936 | -$69,349 | 0 |
| 1 | $9,476 | -$4,928 | $18,282 | 0 |
| 1.1 | $15,873 | -$3,611 | $30,225 | 4 |
| 1.25 | $20,160 | $1,555 | $31,031 | 7 |
| 1.5 | $10,512 | -$11,299 | $27,204 | 1 |
| 3 | -$20,798 | -$30,198 | -$9,406 | 0 |

The creamery's rule of one week was never the best of these. At 1.25 it earned about twice as much on average, and no year lost money.

**Step 8.** There is no single right answer. A good one names a number between 1.1 and 1.5, says that one year can't show the best, and sees that a store with an empty shelf may not order again.

## What to take away

1. **No waste can mean too little was made.** Count what you didn't sell because you didn't have it. It is in no pile, so nobody sees it.
2. When you can't know, ask which mistake is dearer, and lean away from that one.
3. **One good year proves little.** Try a rule on many years before you believe in it.
4. A guess that nobody has tested stays in place for a long time, because the reports look fine.

## Questions

1. Thrown-out tubs stand in the books as a cost. Where do the 14,928 missing tubs and cups stand?
2. The creamery could fill smaller vats. What would get better, and what would cost more?
3. Should honey and plain have the same number of weeks? Use step 1 and the table of step 4.
4. The stores call in their orders two workdays before the truck comes. What would change if they called a week before? What could the creamery offer them for it?
5. Who gets hurt by a rule that throws away 17,272 tubs? Could they go somewhere better than the bin, and until which day?
6. In the data a store that gets too little orders the same again next week. What would really happen? Does that make your rule higher or lower?

## Where the numbers come from

| On the screen | Read from |
| --- | --- |
| filled, sent, too old | `MOVES` (BUILT, SHIPPED and THROWN), and `TESTS` to leave out the vats that failed |
| ordered, short | `ORDER_LINES` and `ORDERS`, less what was sent |
| what a tub brings in and costs | the price list, `BOM_LINES`, `BOM_STEPS` and `STOCK` |
| profit | `ENTRY_LINES` and `ACCOUNTS` |

The rule itself is one number, `LEFTOVER`, in the company's file `dottalkpp/data/systems/long_tom_creamery/scripts/ltc_company.py`. The books show the profit after business tax, $8,403.

## Where the comparison stops

- **We knew the end when we chose the numbers to try.** We looked at the recorded year first, and then picked rules near its best ones for the other 11. A fair test would try the winner on years that nobody has looked at yet. You can: use a seed above 11.
- The stores order about the same every week of every one of these years. Real customers go away on vacation, and come back with friends.
- A store that gets too little never complains and never leaves. So the data makes "too little" look cheaper than it is.
- The rule only decides between yogurt and cheese. Which yogurt comes first is another rule: the one that would run out soonest.
- "Short" leaves out 7 orders that were held back because the store had not paid. It also leaves out orders for January. Our first count forgot both, and said that twice as many were missing.
- Nobody has tested whether this lesson teaches the idea well.

## Proof Links

- `proof.lesson.how_much_should_we_make`: the runs of the program, its tests, and the 11 other years
- `labtalk/labs/how_much_should_we_make/how_much.py`
- `dottalkpp/data/systems/long_tom_creamery/README.md`: the company, and what is simplified
- The lesson before this one: `labtalk/lessons/student/what_does_whey_cost_v0.md`

## Credits

- **Derald**, the project owner: the creamery, and the yes to its lessons.
- **Claude** (Anthropic, `member.ai.claude`): the company's data, the lesson, the program and its tests. The rule of one week, which turned out to be a poor guess, was Claude's too.
- The newspaper seller is from the course material of MIT's D-Lab: Supply Chains, 2014. Claude found it, and read it through a tool that sums up a page.

## Instructor Notes

- Allow about 60 minutes (an estimate, not yet timed with a class). One year takes about two seconds to make.
- Collect the numbers of step 2 first. In step 7 let each group take its own seeds, and put all results on one board. The class then has the average that no group has alone.
- Step 6 is where students want to stop with "1.1". Let them, and then do step 7.
- Question 1: nowhere. The books show what happened, and a sale that didn't happen leaves no entry. `ORDER_LINES` has it.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps were run on Linux only; the lab's tests passed on Windows too.
