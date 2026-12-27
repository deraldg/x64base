# What Do We Pay the Farmers? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.what_do_we_pay_the_farmers

## Purpose

Three farms sell all their milk to one small creamery. It pays them $42 for a hundred pounds. One family says that they can't live on it, and asks for $50.

The creamery earned $12,860 in the whole year. You will find out what $8 more would do to it, look at the same price from the farm's kitchen table, and then decide who should pay for the difference. There is no answer
in which nobody pays.

## Source story

The company is Long Tom Creamery, near Eugene, Oregon. **It is fictional, and so are its three farms, its owners and its workers.** Its costs and prices are estimates.

Two things are from the real world:

- **What farms are paid.** Organic farms in the United States were paid about $35 to $45 for a hundred pounds in early 2026 (nodpa.com). We found no figure for Oregon.
- **What milk costs a farm.** The University of Vermont studied 31 organic farms in New York, New Hampshire and Vermont in 2025. Their cows ate only grass and hay. They spent $31.60 in cash for a hundred pounds, before anybody
  in the family was paid. With the family's work and a return on what they own, it was $57.67. They were paid $46.24
  ([the study](https://www.uvm.edu/d10-files/documents/2026-11/2025-COP-article-compressed.pdf)).

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Hundredweight | 100 pounds, the unit in which milk is priced | $42 |
| Cash cost | what a farm must pay to others: feed, fuel, vet, hired help | $31.60, from the study |
| Unpaid work | what the family does and nobody pays for | $48,706 a year for one person, from the study |
| Margin | what is left after the costs | $12,860 on sales of $2,090,069 |
| Break even | the price at which nothing is left | what step 3 looks for |

## App, data and command

- Python 3. Nothing else to install, and no internet needed.
- One command: `labtalk/labs/what_do_we_pay_the_farmers/milk_price.py`
- Data: one invented business year, 2025, made again with your prices.

**Safety.** The program works in a temporary folder and deletes it afterwards. It changes no project file, so you can run it as often as you like.

## Student Path

Open a terminal in the top folder of the project. On Windows, if `python` is not found, type `.venv312\Scripts\python.exe` in its place.

**1. Say what is fair.** Write down a price for a hundred pounds of milk, and one sentence saying why. Keep it.

**2. See the year as it was.**

    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py

"Left for the family" must pay for their work, their debts, and machines that wear out. Which farms can pay one person $48,706? Who earned more in this year, the creamery's owners or the smallest farm's family?

**3. One dollar more.** Work it out by hand first: the three farms sell 1,086,829 pounds. What does one dollar more for each hundred pounds cost the creamery? How many dollars can it give before nothing is left?

    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py --milk 43

**4. Eight dollars more.** Predict the creamery's profit, and then:

    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py --milk 50

Now all three families are better off, for how long?

**5. Ask the shoppers.** A tub of plain has 2.1 pounds of milk in it. How many cents more does that milk cost at $50? The store keeps 30% of what a shopper pays. So how much must the price in the store go up for the creamery to get those cents?
Try your price for a tub, and then this one:

    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py --milk 50 --tub 6.10

**6. Doubt it.** The program sells the same number of tubs at any price. Why is that wrong? Which way does it push your answer? And try the same prices in another year:

    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py --milk 50 --tub 6.10 --seed 5

**7. Doubt the farm's side too.** The $31.60 comes from other farms, far away, in a dry year. Suppose that ours spend $40:

    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py --farm-cost 40

What would you ask the three families before you decide? Would they tell you?

**8. Decide.** Write a price for milk and a price for a tub. Then write one line each for the farms, the workers, the owners, the stores and the shoppers: what does your choice give them, and what does it take?
Compare it with your price of step 1.

## Expected Observations

The company's data is still growing, so your numbers may differ a little from these. They were printed on 2026-12-26 (UTC).

**Step 2.**

                          pounds of milk      we pay  cash it spends  left for the family
    Marsh Hawk Dairy             543,249     228,165         171,667               56,498
    Two Gates Farm               362,424     152,218         114,526               37,692
    Quiet Heifer Dairy           181,156      76,086          57,245               18,840

    The creamery: sales 2,090,069, pay and benefits 893,257, profit before business tax 12,860

Only the biggest farm has enough for one person's year. The smallest has $18,840, and still that is more than the owners of the creamery earned with everything they put into it. Nobody here is getting rich.

**Step 3.** A dollar more costs about $10,868. The program says $10,651, because some of the dearer milk is still on the shelf as cheese on December 31. The profit falls to $2,209. So the creamery can give about $1.20 more, and then nothing is left.

**Steps 4 and 5.**

| Milk | A tub in the store | The farms together get | The creamery |
| ---: | ---: | ---: | ---: |
| $42 | $5.70 | $456,468 | earns $12,860 |
| $43 | $5.70 | $467,336 | earns $2,209 |
| $50 | $5.70 | $543,415 | loses $72,421 |
| $50 | $6.10 | $543,402 | earns $12,882 |

At $50 the creamery would be gone in a few years, and the farms would have nobody to sell to.

The milk in a tub costs 16.8 cents more, and with the store's 30% that is 24 cents for the shopper. But 24 cents are not enough, because milk is also in the honey yogurt, the berry cups, the strained yogurt and the cheese,
and we raised only the price of plain. It takes about 40 cents. The store gets 12 of them for doing nothing new.

**Step 6.** If a tub costs more, some shoppers buy another one. So the real answer is worse for the creamery than the program says. And in the year of seed 5 the company loses $19,518 with the same two prices. We ran 11 other years: these prices
made a profit in 3 of them, and a loss in 8. With milk at $42 and tubs at $5.70 it was a profit in 9 and a loss in 2.

**Step 7.** At $40 the smallest family has $3,623 left, for a year. One number that we borrowed decides whether the price looks fair.

**Step 8.** There is no single right answer. A good one gives two prices, names who pays, and says which number you would check first.

## What to take away

1. **A price is a decision about who gets what.** The books can say what it costs. They can't say what is fair.
2. **Look from the other side of the table.** The creamery's cost is the farm's pay.
3. A small margin leaves little to share. Being kind for one year and closing in the next helps no farm.
4. When a number about somebody else's life comes from a study, ask who was in the study.

## Questions

1. The stores keep 30%, about $1.71 of each tub. What do they pay with it? Would you ask them to share?
2. The workers get 43 cents of each dollar of sales, and the farms 22. Is either too much?
3. Each farm gets the same price for a hundred pounds. Should the smallest get more? What would the biggest say?
4. The farms sell to one creamery only, and the creamery buys from these three only. Who needs whom more?
5. The creamery could pay $42 and, in a good year, share the profit with the farms. What would each side like about that, and what would worry them?
6. Shoppers may pay more if they know that it goes to the farm. How could a creamery prove that it does?
7. Use the other lessons. Which of these would leave more for the farms: making better use of the milk, or a dearer tub?

## Where the numbers come from

| On the screen | Read from |
| --- | --- |
| pounds of milk, what we pay | `MOVES` (BOUGHT), `PURCHASES` and `SUPPLIERS` |
| sales, pay, profit | `ENTRY_LINES` and `ACCOUNTS` |
| cash it spends | the pounds, times $31.60 or your `--farm-cost`. It is in no table: the creamery doesn't know it |

The books show the profit after business tax, $8,403.

## Where the comparison stops

- **The Vermont farms are not ours.** They feed only grass, which gives less milk from each cow. They are in another climate, and 2025 was a year of drought there. The study is of 31 farms, and says that its results are not those of any single one.
- The program gives every farm the same cost for a hundred pounds. A small farm usually spends more.
- A creamery doesn't lose its whole profit to one price and stand still. It would change what it makes.
- Shoppers and stores buy the same at any price, and farms send the same milk at any price. In life both would change.
- When the price of a tub changes, a few stores reach their credit limit on other days, and then the luck of the year is a little different too.
- Nobody has tested whether this lesson teaches the idea well.

## Proof Links

- `proof.lesson.what_do_we_pay_the_farmers`: the runs of the program, its tests, and the 11 other years
- `labtalk/labs/what_do_we_pay_the_farmers/milk_price.py`
- `dottalkpp/data/systems/long_tom_creamery/README.md`: the company, and what is simplified
- The lesson before this one: `labtalk/lessons/student/how_much_should_we_make_v0.md`

## Credits

- **Derald**, the project owner: the creamery, the yes to its lessons, and the idea behind this one, that a business should support workers and investors and make something of value for the community.
- **Claude** (Anthropic, `member.ai.claude`): the company's data, the lesson, the program and its tests.
- The farm's costs are from Heather Darby, Sara Ziegler, Avery Anderson (University of Vermont) and Sarah Flack, 2025. Claude found the study, and read it through a tool that sums up a page.

## Instructor Notes

- Allow about 60 minutes (an estimate, not yet timed with a class). It works well with roles: three farms, the owner, a worker, a store, a shopper.
- Some students may have a farm in the family. Let them speak if they want to, and don't ask.
- Step 3: 1,086,829 / 100 is $10,868. $12,860 divided by that is about $1.18, or $1.21 with the program's sum.
- Step 5: $8 / 100 x 2.1 is 16.8 cents. Divided by 0.7 it is 24.
- Question 2: the shares are from `BOOKS.md`.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps were run on Linux only; the lab's tests passed on Windows too.
