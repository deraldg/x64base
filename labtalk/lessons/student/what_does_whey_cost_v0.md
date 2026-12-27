# What Does Whey Cost? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.what_does_whey_cost

## Purpose

A creamery makes a vat of cheese. When the curd is pressed, a thin yellowish liquid runs off: whey. There is nine times as much whey as cheese. A pig farm takes it for
a dollar a hundred pounds.

The report says that the whey lost $1,674 on this vat. Someone wants to stop making it. Should they? You will split the cost of the vat yourself, see how the same vat gives
any answer you like, and then ask the question that has only one answer.

## Source story

The company is Long Tom Creamery, near Eugene, Oregon. **It is fictional, and so are its owners, workers, farms and customers.** Its costs and prices are estimates, and the
price of the whey is a guess.

The question is an old one in accounting. When one process makes two things, the cost up to the point where they part is a **joint cost**, and there are
several accepted ways to split it. The free textbook *Principles of Managerial Accounting* from OpenStax explains them, with milk as one of its examples
([chapter 10.5](https://openstax.org/books/principles-managerial-accounting/pages/10-5-evaluate-and-determine-whether-to-sell-or-process-further)).

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Joint cost | what it costs to make several things at once, before they part | one vat: $1,884.24 |
| By-product | something small that comes out beside the main thing | the whey |
| Split | a rule that says how much of the cost each one carries | your choice |
| Already spent | money that is gone whatever you decide now | most of the vat |
| What changes | the only thing a decision should look at | the year with cheese, and without it |

## App, data and command

- Python 3. Nothing else to install, and no internet needed.
- One command: `labtalk/labs/what_does_whey_cost/whey_cost.py`
- Data: one invented business year, 2025. The creamery makes yogurt first. Milk that the yogurt doesn't need becomes cheese.

**Safety.** The program works in a temporary folder and deletes it afterwards. It changes no project file, so you can run it as often as you like.

## Student Path

Open a terminal in the top folder of the project. On Windows, if `python` is not found, type `.venv312\Scripts\python.exe` in its place.

**1. Look at the vat.**

    python labtalk/labs/what_does_whey_cost/whey_cost.py --vat

Which of the four costs is for the cheese only? Which would you have to pay for the whey, if you could make whey alone?

**2. Split it yourself.** Write down how many dollars the whey should carry, and one sentence saying why that is fair. Then divide what is left by 144.
That is what a wheel costs you. Check your sum with your own number in place of 300:

    python labtalk/labs/what_does_whey_cost/whey_cost.py --split 300

**3. Try four rules.** Each one sounds fair to somebody:

    python labtalk/labs/what_does_whey_cost/whey_cost.py --split nothing
    python labtalk/labs/what_does_whey_cost/whey_cost.py --split sales
    python labtalk/labs/what_does_whey_cost/whey_cost.py --split worth
    python labtalk/labs/what_does_whey_cost/whey_cost.py --split weight

- *nothing*: whey is only left over.
- *sales*: whey carries just what the pig farm pays. This is what the creamery does.
- *worth*: each carries a share as big as its share of the money that comes in.
- *weight*: a pound is a pound.

Compare the cost of a wheel. Then compare the last line of all four. What do you see?

**4. Read the bad report.** By weight, the whey loses $1,674 on every vat, and there were 27 vats. Someone says: "Stop making whey, and we save $45,000 a year." Write down what is
wrong with that, before you go on.

**5. Ask the question that has an answer.** You can't stop the whey and keep the cheese. So compare two whole years, one as it was and one in which no milk becomes cheese. Predict the profit of
the second. The first is $12,860 before business tax.

    python labtalk/labs/what_does_whey_cost/whey_cost.py --year
    python labtalk/labs/what_does_whey_cost/whey_cost.py --year --no-cheese

**6. Find out why.** Look at three lines in both years: the milk, the pay, and the tubs too old to send. A vat of cheese costs $1,884. When the creamery doesn't make it, how much of
that does it save?

**7. Suppose that the pig farm stops paying.** It still fetches the whey, for nothing:

    python labtalk/labs/what_does_whey_cost/whey_cost.py --year --free-whey

What did the whey bring in over the year? Now suppose that nobody wants it, and a truck has to take it away for 2 cents a pound. Work out the profit by hand.

**8. Decide.** Which rule would you put in the books, and which number would you use to decide whether to make cheese? They need not be the same.

## Expected Observations

The company's data is still growing, so your numbers may differ a little from these. They were printed on 2026-12-26 (UTC).

**Step 1.**

    Organic whole milk, raw                     1,239.84
    Cheese culture and rennet for a vat            65.00
    Wax, wrap and label for a wheel               129.60
    Hours on the vat, at $30 each                 449.80
    One vat                                     1,884.24

    Out of it come 144 wheels of 2 pounds and 2,664 pounds of whey.
    A store pays us 25.20 for a wheel. The pig farm pays 0.01 for a pound of whey.

The wax and wrap are for the cheese only. The milk, the culture and most of the hours are spent before the two part. You can't make whey alone.

**Step 3.** Four rules, one vat:

| The whey carries | A wheel costs | The cheese | The whey | The vat |
| --- | --: | --: | --: | --: |
| nothing, $0.00 | $13.09 | earns $1,744.56 | earns $26.64 | earns $1,771.20 |
| what it sells for, $26.64 | $12.90 | earns $1,771.20 | $0.00 | earns $1,771.20 |
| by worth, $13.73 | $12.99 | earns $1,758.29 | earns $12.91 | earns $1,771.20 |
| by weight, $1,700.41 | $1.28 | earns $3,444.97 | loses $1,673.77 | earns $1,771.20 |

The last column never moves. A split shares out a cost. It doesn't make one bigger or smaller.

**Steps 5 and 6.**

| | As it was | No cheese |
| --- | --: | --: |
| vats of cheese | 27 | 0 |
| tubs and cups of yogurt too old to send | 5 | 17,272 |
| pounds of whey sold | 162,954 | 102,600 |
| paid to the farms for milk | $456,468 | $455,469 |
| pay for hours worked | $666,085 | $666,247 |
| **profit before business tax** | **$12,860** | **-$20,663** |

Without the cheese the company is $33,523 worse off. The farms are paid for their milk whether or not it becomes cheese, and the workers are paid for their day. The milk goes into more
yogurt than the stores want, and it gets too old. Of the $1,884 that a vat "costs", almost nothing is saved by not making it. Whey still runs off, from the strained yogurt.

**Step 7.** The profit is $11,230, so the whey brought in $1,630. If a truck took it away for 2 cents a pound, 162,954 pounds would cost $3,259, and the profit would be about $7,971. That is still far better than no cheese.

**Step 8.** Any of the first three rules is usual for something as small as this whey. For the decision, none of them is needed. Compare the two years.

## What to take away

1. **"What does it cost?" has no answer until somebody chooses a rule,** when one process makes two things. Ask which rule.
2. **A split can make a good thing look bad,** and a bad thing good, without a dollar changing hands.
3. To decide, compare what happens if you do it with what happens if you don't. Leave out what is paid either way.
4. "Paid either way" depends on time. This year the milk and the workers are paid anyway. Next year the creamery could agree to buy less milk.

## Questions

1. With the split by weight, a wheel costs $1.28. A store offers you $5 for one. What goes wrong if you believe the split?
2. The creamery values its aging wheels at what they cost. On December 31 there were 1,195 of them. Which rule makes the company look richest on that day? Who might like that?
3. What would the farms say to buying less milk next year? What would you want to know before you asked them?
4. A machine that dries whey into powder costs a lot. What would you compare to decide about it? Does what the whey "cost" matter?
5. Where else does one process give two things? Think of sawdust, or of beef and leather.
6. Two of the three owners of a creamery are paid by the cheese's profit, and the third by the whey's. What would each of them say about the split?

## Where the numbers come from

| On the screen | Read from |
| --- | --- |
| the parts of a vat | `BOMS` and `BOM_LINES` (how much of what), `STOCK` (what each costs as planned) |
| hours on the vat | what is left of the planned cost; `BOM_STEPS` has the minutes |
| vats, wheels, tubs and whey | `MOVES`, and `TESTS` for tubs that had passed the lab |
| pay and profit | `ENTRY_LINES` and `ACCOUNTS` |

The creamery's own books, [BOOKS.md](../../../dottalkpp/data/systems/long_tom_creamery/BOOKS.md), have three of these rules in one table. They show the year's profit after business tax, $8,403.

## Where the comparison stops

- **In the year without cheese nobody is clever.** The same milk comes, and the same vats of yogurt are made. A real creamery would sell the milk to somebody else, or buy less of it. So $33,523 is the most that the cheese is worth, not the least.
- The orders for cheese stay in the data of that year. They are dropped, because there is no cheese. Nobody is angry about it.
- It is one year. We made 11 others. The cheese was better than no cheese in every one, by $12,688 to $48,480. In 2 of them the company lost money even with the cheese.
- Whey is a cost for some makers: it can't be poured into a river. What a real creamery near Eugene gets or pays for it, we don't know. Our price is a guess.
- The numbers for one vat are planned costs. A real vat varies a little.
- Nobody has tested whether this lesson teaches the idea well.

## Proof Links

- `proof.lesson.what_does_whey_cost`: the runs of the program, its tests, and the 11 other years
- `labtalk/labs/what_does_whey_cost/whey_cost.py`
- `dottalkpp/data/systems/long_tom_creamery/README.md`: the company, and what is simplified
- The lesson before this one: `labtalk/lessons/student/who_got_the_bad_batch_v0.md`

## Credits

- **Derald**, the project owner: the creamery, and the yes to its lessons.
- **Claude** (Anthropic, `member.ai.claude`): the company's data, the lesson, the program and its tests.
- The ideas of joint cost and by-product are from OpenStax, *Principles of Managerial Accounting*, and [AccountingTools](https://www.accountingtools.com/articles/by-product-costing-and-joint-product-costing). Claude found both, and read them through a tool that sums up a page.

## Instructor Notes

- Allow about 45 minutes (an estimate, not yet timed with a class). Steps 1 to 4 need no computer if you copy the table of the vat.
- Collect the splits of step 2 on the board before step 3. The spread is the lesson.
- Step 4: good answers say that the cheese would then carry the $1,700, or that whey can't be stopped alone.
- Step 5 surprises students who expect the company to save 27 x $1,884, about $51,000.
- Question 2: the rule that puts nothing on the whey gives the dearest wheels, so the most on the shelf.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps were run on Linux only; the lab's tests passed on Windows too.
