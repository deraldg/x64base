# Who Got the Bad Batch? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.who_got_the_bad_batch

## Purpose

A customer brings back a cup of berry yogurt that smells wrong. It has a number on it: **0000000749**. Someone has to find out what else is bad and
who has it, today.

You will do it with one table and a pencil. Then you will decide how far to go, because nobody can tell you that. At the end you look at a day when the
creamery had a warning, and see what it did with it.

## Source story

The company is Long Tom Creamery, near Eugene, Oregon. **It is fictional, and so are its owners, workers, farms and customers.** Its costs and volumes are estimates.

The rule behind the lesson is real. In the United States a company that makes food has to keep records of whom it sent the food to, with the lot number if there is one, and to keep
what it can reasonably know about where the ingredients of each lot came from ([21 CFR 1.345](https://www.law.cornell.edu/cfr/text/21/1.345)).

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Batch | goods made or bought together, under one number | one vat of yogurt, or one pickup of milk |
| Run | one time that somebody made something | it uses batches and makes batches |
| Trace back | from the goods to what went into them | from the cup to the milk |
| Trace forward | from what went in to everything made from it, and everyone who got it | from the milk to the stores |
| Sister batches | batches made from the same milk | what may be bad too |
| Recall | asking for goods back | the list you will write |

A cup never says which milk is in it. The run is the link: it wrote down what it used and what it made.

## App, data and command

- Python 3. Nothing else to install, and no internet needed.
- One command: `labtalk/labs/who_got_the_bad_batch/bad_batch.py`
- Data: one invented business year, 2025. The creamery makes yogurt in four kinds and an aged cheese, and sells whey to a pig farm.

**Safety.** The program works in a temporary folder and deletes it afterwards. It changes no project file, so you can run it as often as you like.

## Student Path

Open a terminal in the top folder of the project. On Windows, if `python` is not found, type `.venv312\Scripts\python.exe` in its place. Type batch
numbers with all their zeros.

**1. Guess first.** The creamery filled 3,976 of these cups in one run. Write down how many tubs and cups you think it has to call back, and from how many customers.

**2. Look at the cup.**

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --batch 0000000749

Every line is one thing that happened to this batch. Which run made it?

**3. Go back.** Put the number of the run in here:

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --run RUN

Three batches went into the cup. Which of them do you suspect? Say why, and say what you can't know yet.

**4. Go forward.** Suppose that it is the milk. Look at the milk's batch, then at each run that used it. Make a list of every batch that has to come
back. One of them was never sold in a store. Where did it go?

**5. Check your list.**

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --names

Add up one line by hand: filled is sent, plus thrown out, plus still here. What would it mean if it were not?

**6. Change the suspect.** Now suppose that it is the berries, and then the culture that turns milk into yogurt:

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --suspect berries
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --suspect culture

Look at the dates of the berry batches. Which cups are probably eaten already? Would you call the stores about them?

**7. How far do you go?** The sister batches used other milk too, and that milk went into other vats. Going back and forward once is one round. Predict the size of three rounds, and
then of as many as there are:

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --rounds 2
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --rounds 3
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --rounds 999

Where do you stop? Write the rule in one sentence, so that somebody else would stop at the same place.

**8. Take the numbers away.** Suppose that the cup came back on October 13 and had no number and no date on it. All you know is that it is yours, and still good:

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --no-numbers 2025-10-13

**9. Be faster.** The same recall, if the creamery had known on October 5, 7 or 8:

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --day 2025-10-05
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --day 2025-10-07
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --day 2025-10-08

One thing had left by October 5, before the lab had answered. What was it, and did the lab ever look at it?

**10. The warning.** Now the other way around. In this year the lab failed one vat before any of it was sold. Find it, and then its sisters:

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --lab
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall BATCH

What did the creamery do with the vat that failed? What did it do with the others? Try `--day` with the day before the lab's answer, and with the day of
the answer. What would you have done, and on which day?

## Expected Observations

The company's data is still growing, so your numbers may differ a little from these. They were printed on 2026-12-26 (UTC).

**Steps 2 to 4.** Run 000001000314 used milk 0000000744, culture 0000000615 and berries 0000000644. The milk went into three runs:

    day         what     how many  batch       run           what of, and who sold or got it
    2025-10-01  BOUGHT      3,015  0000000744  -             Organic whole milk, raw from Marsh Hawk Dairy
    2025-10-01  USED         -424  0000000744  000001000313  Organic whole milk, raw
    2025-10-01  USED       -1,320  0000000744  000001000314  Organic whole milk, raw
    2025-10-01  USED       -1,271  0000000744  000001000315  Organic whole milk, raw

**Step 5.** Three runs made four batches, because a vat of cheese also makes whey. The whey went to the pig farm:

    batch       made        good until  lab     on          filled   sent  thrown  still here  what
    0000000748  2025-10-02  2025-10-16  PASSED  2025-10-06   1,382  1,382       0           0  Plain whole-milk yogurt, organic, 32 oz
    0000000749  2025-10-02  2025-10-16  PASSED  2025-10-06   3,976  3,976       0           0  Berry yogurt, organic, 6 oz cup
    0000000750  2025-10-02  2026-10-02  PASSED  2025-10-06     142      0       0         142  Aged cheese, organic, 2 lb wheel
    0000000751  2025-10-02  2025-10-09  -       -            2,664  2,664       0           0  Whey, for feed

    To call: 14 customers, 5,358 tubs, cups and wheels. And the pig farm: 2,664 pounds of whey.

If filled were more than the rest together, some tubs would be somewhere that nobody wrote down. All of these passed the lab. The lab looks at a few tubs of a vat, so
"passed" does not mean that every tub is good.

**Steps 6 to 8.** The answer depends on the question:

| What you suppose | Batches | Customers | Tubs, cups and wheels |
| --- | --: | --: | --: |
| the milk | 4 | 14 | 5,358 |
| the berries | 7 | 18 | 27,619 |
| the culture | 50 | 20 | 75,326 |
| the milk, two rounds | 6 | 20 | 8,109 |
| the milk, three rounds | 10 | 20 | 11,257 |
| the milk, all rounds | 497 | 20 | 661,358 |
| nothing, and no numbers on the tubs | 39 | 20 | 22,984 |

All rounds is every batch of the year. No rule in the records says where to stop. One round is what this creamery does.

**Step 9.** Three days are the difference between no store and eight:

| Known at the end of | Customers | Tubs and cups gone |
| --- | --: | --: |
| October 5 | 0 | 0 |
| October 7 | 3 | 1,063 |
| October 8 | 8 | 3,328 |
| October 10 | 14 | 5,358 |

The whey left on October 3. The lab never tested it: it has no result.

**Step 10.** Batch 0000000260, honey yogurt, failed on April 10. All 1,489 tubs were thrown out. But look at its sisters:

    batch       made        good until  lab     on          filled   sent  thrown  still here  what
    0000000259  2025-04-07  2025-04-21  PASSED  2025-04-09   1,380  1,380       0           0  Plain whole-milk yogurt, organic, 32 oz
    0000000260  2025-04-08  2025-04-22  FAILED  2025-04-10   1,489      0   1,489           0  Honey yogurt, organic milk, 32 oz
    0000000261  2025-04-08  2025-04-22  PASSED  2025-04-10   1,380  1,380       0           0  Plain whole-milk yogurt, organic, 32 oz
    0000000262  2025-04-08  2025-04-22  PASSED  2025-04-10   3,944  3,944       0           0  Berry yogurt, organic, 6 oz cup

    To call: 17 customers, 6,704 tubs, cups and wheels.

Only 726 of those 6,704 had left on the evening before the lab answered. The other 5,978 left on that day or later. So if the lab called before the trucks
were loaded on April 10, the creamery could have held most of them back while it looked for the cause. Its records had everything it needed to know that. Nobody asked them.

That may not have been wrong. The three sisters passed, and the honey vat may have failed because of its honey, or its vat. But the records don't show that anybody
found out.

## What to take away

1. **The run is the link.** Goods in, goods out, one number. Without that one row, the cup and the milk have nothing to do with each other.
2. **A recall answers "what if it was the milk?"** Records can say what was together. They can't say what was wrong.
3. **You choose where to stop,** and it is better to choose before the day you need it.
4. **Numbers make a recall small, and speed makes it smaller.** Both protect the people who eat the yogurt and the people who make it.
5. A warning is worth something only if somebody follows it. The table knew. It doesn't speak first.

## Questions

1. The creamery knows which store got the cups. What does nobody in this data know about who ate them? How would you reach those people?
2. If each pickup of milk went into only one vat, most recalls would be smaller. What would it cost?
3. The pig farm fetched the whey the day after it was made, before the lab answered for the cheese. Should it wait? What would the pigs eat?
4. What if neither the milk nor the berries was bad, but the machine that fills the cups? Which batches would you call back then, and could `MOVES` tell you?
5. Somebody types one wrong digit in the number of a milk batch. What happens to the recall? How could the screen stop it?
6. In step 10, the lab fails one vat. Write the rule that the creamery should follow, in one sentence. Who loses money by it, and who is safer?
7. In 2009 the FDA said that a peanut plant had found Salmonella in some of its products, had a second test done that found none, and shipped them
   ([CIDRAP News](https://www.cidrap.umn.edu/foodborne-disease/fda-cites-problems-peanut-butter-plant-recall-expanded)). The recall grew to everything the plant had made in two years. What is alike
   in step 10, and what is not?

## Where the numbers come from

| On the screen | Read from |
| --- | --- |
| what happened to a batch | `MOVES`: BOUGHT, USED, BUILT, SHIPPED or THROWN, each with its batch, and with its run or order |
| made, good until | `BATCHES` |
| lab | `TESTS` (the day of the answer, and the result) |
| who sold or got it | `PURCHASES` and `SUPPLIERS`, `ORDERS` and `CUSTOMERS` |

The company's folder has the same recall in x64base: `scripts/recall.dts` asks it in three views and six questions, and [RECALL.md](../../../dottalkpp/data/systems/long_tom_creamery/RECALL.md) shows the
answer as a page.

## Where the comparison stops

- **Nothing was wrong with the milk.** The program that makes the year lets a vat fail by chance, whatever went into it. So its data can teach how to follow a batch, and can't show which cause is likely.
- Every step was written down, on time and without a mistake. In a real plant that is the hard part.
- It is one year. We made 11 others. In all of them one round found 2 to 7 batches, and the middle was 4. Between 2 and 6 vats failed, and each time tubs made from the same milk were sold. Followed to the end, a tub from the middle of the year reached
  every batch in 5 of the 11, and between two thirds and nearly all in the others. Try `--lab --seed 4`.
- The program counts what was sent, not what is still in the stores or eaten.
- A real recall also has a public notice, a health agency and a risk class. This lesson is not advice for a food company.
- Nobody has tested whether this lesson teaches the idea well.

## Proof Links

- `proof.lesson.who_got_the_bad_batch`: the runs of the program, its tests, and the 11 other years
- `labtalk/labs/who_got_the_bad_batch/bad_batch.py`
- `dottalkpp/data/systems/long_tom_creamery/README.md`: the company, and what is simplified

## Credits

- **Derald**, the project owner: the creamery, and the yes to its lessons.
- **Claude** (Anthropic, `member.ai.claude`): the company's data, the lesson, the program and its tests.
- The rule on records is from the U.S. Code of Federal Regulations, read at Cornell's Legal Information Institute. The peanut plant is from CIDRAP News, University of Minnesota. Claude found both, and read them through a tool that sums up a page.

## Instructor Notes

- Allow about 50 minutes (an estimate, not yet timed with a class). Steps 2 to 4 work well on paper, in pairs.
- Collect the guesses of step 1. A student who says 3,976 has counted the cup's own batch only. That is the idea to work on.
- Step 7 is the heart of the lesson. Good rules name a reason to stop, such as "one round, and further only if a sister batch turns out bad too".
- Let step 10 be a surprise. Students who have just learned to trace see at once what the creamery didn't do.
- Question 4: `MOVES` has the run but not the machine. `RUN_STEPS` and `BOM_STEPS` say where each step was done, so the records can answer it. This program doesn't ask.
- Question 5: the recall misses a batch, and nothing looks wrong. One of the tests does exactly this, and 1,382 tubs stay in the stores.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps were run on Linux only; the lab's tests passed on Windows too.
