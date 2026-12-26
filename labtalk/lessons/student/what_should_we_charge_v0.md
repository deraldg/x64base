# What Should We Charge? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.what_should_we_charge

## Purpose

You run a small boat shop. A customer who buys a boat usually wants a trailer to carry it. You
buy trailers from a supplier and sell them on. What do you charge?

You will make that decision first, on paper. Then you will rebuild a whole year of the company's
orders and accounts with your price, and see what it did.

A company keeps orders, stock and accounts in one system, called an ERP system, so that it can see
what its decisions do. The point is larger than profit. A business that lasts pays its workers,
gives its owners a fair return, and makes things its community values. So the lesson ends by asking
who your price helps, and who pays for it.

## Source story

The company is Oregon Rain Forest LLC, a boat builder with an office in Bend, Oregon. **It is
fictional, and so are its customers and suppliers.** Its prices, costs and volumes are estimates.

This lesson comes from a real mistake in building it. We guessed that a drift boat trailer would
sell for $4,600 and that we would pay $3,700 for it. Then we looked at what real sellers charge.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Price | what the customer pays us | first guess: $4,600 |
| Cost | what we pay for the thing we sell | first guess: $3,700 |
| Margin | price minus cost, for one | $4,600 - $3,700 = $900 |
| Market price | what other sellers ask for the same kind of thing | you look at five in step 2 |
| Overhead | what must be paid even if nothing sells: rent, power, office salaries | paid out of the margins |
| Profit | what is left of all sales after all costs | the last line the program prints |

## App, data and command

- Python 3. Nothing else to install, and no internet needed.
- One command: `labtalk/labs/what_should_we_charge/trailer_price.py`
- Data: one invented business year, 2025. The company sells 90 drift boats with 78 trailers, two other kinds
  of boat, and gear.

**Safety.** The program works in a temporary folder and deletes it afterwards. It changes no project
file, so you can try any price, as often as you like.

## Student Path

Open a terminal in the top folder of the project. On Windows, if `python` is not found, type
`.venv312\Scripts\python.exe` in its place.

**1. Decide first.** You pay $3,700 for a trailer. Write down your price, your margin on one
trailer, and one sentence saying why customers would pay it.

**2. Look at the market.** These are prices real sellers asked for new trailers for boats like ours.
Compare them with your price, and with your cost.

| Trailer | Price asked | Where it was |
| --- | --- | --- |
| Galvanized steel | $2,750 | a boat maker's price list, January 2022 [1] |
| Galvanized steel, 2024 model, for a 14 ft boat | $2,750 | a dealer on the Oregon coast [2] |
| Galvanized steel | from $2,995 | another boat maker's stock page [3] |
| Aluminum | $3,245 | the same January 2022 price list [1] |
| Aluminum | $3,995 | the same stock page [3] |

**3. Run the first guess.** Predict the profit on trailers for the year: margin times 78. Then run:

    python labtalk/labs/what_should_we_charge/trailer_price.py --price 4600 --cost 3700

**4. Meet the market.** Now charge $3,000 and still pay $3,700. Predict the trailer line and the
company's profit before you run it.

    python labtalk/labs/what_should_we_charge/trailer_price.py --price 3000 --cost 3700

**5. Find a way out.** Here are three. Choose one and defend it.

- **Buy cheaper.** What is the most you could pay for a trailer and still sell it at $3,000? Pick a
  cost, then run it. This example leaves a fifth of the price. Our $2,400 is an estimate; no
  supplier has quoted it:

      python labtalk/labs/what_should_we_charge/trailer_price.py --price 3000 --cost 2400

- **Lose on the trailer to sell the boat.** Look at the boat line. How much does one boat leave,
  and how much is left after a $700 loss on its trailer?
- **Stop selling trailers.** Then trailers earn nothing and lose nothing. Work out the company's
  profit by hand. (Setting the price equal to the cost checks your answer.)

**6. Try to break it.** Charge $9,000.

    python labtalk/labs/what_should_we_charge/trailer_price.py --price 9000 --cost 3700

Before you order champagne, look at the `sold` column in every run. What is wrong?

**7. Ask who pays.** For your choice in step 5, fill in one line for each: the customer, the
workers, the owners, the trailer supplier, and the town. Who is better off? Who is worse off? Then
write your final price, and say whether it changed since step 1.

## Expected Observations

The company's data is still growing, so **your last line, the profit, may differ from the one printed
here.** These runs use the data as it stood on 2026-12-26 (UTC), with the equipment, the loan and the warranty in it. Oregon's business tax is left out, because it moves a little with the sales. Compare the trailer line, and how much the profit changes from one run to the next. Those should match.

**Step 3.** 78 times $900 is $70,200, and the program agrees:

    Trailer price 4,600.00, our cost 3,700.00
                          sold         sales          cost     left over
    drift boat trailers     78    358,800.00    288,600.00     70,200.00
    drift boats             90    576,000.00    343,565.10    232,434.90
    Whole company, profit before business tax: 258,720.61

**Step 4.** Every trailer now loses $700. The company still makes a profit, but $124,800 less than in
step 3:

    Trailer price 3,000.00, our cost 3,700.00
                          sold         sales          cost     left over
    drift boat trailers     78    234,000.00    288,600.00    -54,600.00
    drift boats             90    576,000.00    343,565.10    232,434.90
    Whole company, profit before business tax: 133,920.61

The rest of the company is paying for the trailers. Look only at the last line and you might never
notice.

**Step 5.** At a cost of $2,400 the trailers earn again:

    Trailer price 3,000.00, our cost 2,400.00
                          sold         sales          cost     left over
    drift boat trailers     78    234,000.00    187,200.00     46,800.00
    drift boats             90    576,000.00    343,565.10    232,434.90
    Whole company, profit before business tax: 235,320.61

One boat leaves about $2,583, so a boat and a trailer sold at a $700 loss still leave about $1,883
together. With no trailers at all, the profit is step 3's profit minus $70,200. Here that is
$188,520.61.

**Step 6.** The best year yet, and it is nonsense:

    Trailer price 9,000.00, our cost 3,700.00
                          sold         sales          cost     left over
    drift boat trailers     78    702,000.00    288,600.00    413,400.00
    drift boats             90    576,000.00    343,565.10    232,434.90
    Whole company, profit before business tax: 601,920.61

The program sold 78 trailers at every price. The 78 comes from an assumption: nine customers in ten
buy a trailer, whatever it costs. The data records what the company charged. It does not know what
customers would have done at another price.

**Step 7.** There is no single right answer.

## What to take away

1. Your cost tells you the lowest price you can live with. The market tells you the highest price
   customers are likely to accept. If the first is above the second, changing the price can't fix
   it. Something else has to change.
2. Selling more does not repair a loss on each one. It makes the loss bigger.
3. A system can add up your assumptions perfectly and still be wrong. **The $4,600 guess looks better
   in our books than the $3,000 price does, because the books never saw a customer walk away.** The
   project checks this company's records automatically, and every check passes on the year in step 4,
   when every trailer loses money. The records are correct. The decision was wrong.

## Questions

1. At $3,000 and a cost of $2,400 the trailers leave $46,800. At $4,600 and a cost of $3,700 each one
   leaves $900. How many must you sell at $4,600 to do as well? How many of the 78 customers could
   you lose?
2. The five market prices do not agree. Which would you compare yourself with, and what would you ask
   each seller first? (Think about year, size, material, and what is included.)
3. A trailer waits on the lot until a boat goes out. What does it cost to keep it there?
4. Your supplier must also earn a living. What might happen if you push them down to $2,400?
5. Paying the workers less would also raise the profit. What would that cost the company later?
6. How could a real shop find out what customers would do at $3,500?

## Where the numbers come from

The program reads these tables after the year has run. `ACDOCA` is named after a table in the
ERP system SAP S/4HANA, which many companies use. The others are the company's own names.

| On the screen | Read from |
| --- | --- |
| sold | `INVOICES`, each for one order, and `ORDER_LINES`, what the order was for |
| sales | `ACDOCA`, the journal, account 400000 (revenue) |
| cost | `ACDOCA`, account 500000 (cost of goods sold) |
| profit | `ACDOCA`, every income and expense account together, without 660000 (Oregon's business tax) |

## Where the comparison stops

- The numbers cover three kinds of boat, with an estimated 60% of the company's office costs. The
  first two lines on the screen are the drift boat and its trailer; the profit is for everything. They are no forecast for a real boat shop.
- The program uses the SQLite copy of the year. Asking the same questions in DotTalk++ is a later
  version of this lesson.
- "Left over" on the trailer line counts only what we pay the supplier. Storing, selling and
  delivering a trailer cost money too.
- Two of the prices are from 2022. Prices may have gone up since. Tax and fees are extra.
- Nobody has tested whether this lesson teaches pricing well.

## Proof Links

- `proof.lesson.what_should_we_charge`: the five runs of the program and its tests
- `labtalk/labs/what_should_we_charge/trailer_price.py`
- `dottalkpp/data/systems/oregon_rain_forest/README.md`: the company, and what is simplified

## Sources

All read on 2026-12-25. They are cited for their prices only. None of these businesses has any part in
this lesson or in the fictional company.

1. Willie Boats, *Drift Boat Pricing*, "updated 01/22":
   <https://www.willieboats.com/wp-content/uploads/2015/07/Drift-Boat-Pricing-1-22-a.pdf>.
   Found by Grok, which cited it for a boat price. Claude read the trailer prices in it.
2. Coos Bay Marine, listing of a 2024 galvanized 14 x 48 drift boat trailer. The copy we read has no date:
   <https://boats.iboats.com/2024-rd-baker-trailers-14x48db-48/2347874.html>.
   Found by Claude.
3. Koffler Boats, trailer stock. The copy we read was saved on 2026-10-28:
   <https://kofflerboats.com/all-inventory/boat-trailer-inventory/>.
   Grok pointed to this maker's site, citing its boat page. Claude found the trailer page.

Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.

## Credits

- **Derald**, the project owner: the idea that these pricing choices are business lessons, and the
  view of why companies keep such systems that opens and closes this one.
- **Grok** (xAI, `member.ai.grok.xai`): leads to sources 1 and 3, given on the project's message board
  on 2026-12-25 (post 1269) and in a longer answer the same day.
- **Claude** (Anthropic, `member.ai.claude`): source 2, reading and checking all three sources, the
  lesson, the program and its tests. Claude also built the company's data, so the wrong first guess of
  $4,600 and $3,700 was Claude's, and so is the $2,400 estimate.

## Instructor Notes

- Allow about 40 minutes (an estimate, not yet timed with a class). Steps 5 and 7 work well in groups.
- Collect the step 1 prices before showing step 2. Many students may add a margin to the cost without
  asking what others charge. That is the mistake we made.
- Question 1: $46,800 / $900 is 52, so losing up to 26 of the 78 leaves you no worse off. The program
  can't do this one, because it always sells 78.
- Step 5: with no trailers, take the $70,200 out of the profit in step 3.
- Step 7 has no key. Look for someone who is worse off in every plan, and ask whether the student
  noticed.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps
were run on Linux only.
