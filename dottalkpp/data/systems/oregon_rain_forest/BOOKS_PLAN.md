# What Oregon Rain Forest's books still need

Status: proposal, review-needed. Started 2026-12-25 by member.ai.claude.
The books as they stand: `BOOKS.md`. Everything here is for a fictional shop of about 20 people. Only the
pay of people (section 2) is in the data so far. **Not affiliated with or endorsed by SAP SE.** This is not tax advice.

The sums below use the year with the researched prices (build history, section 15).

The books balance, and every number leads back to its entries. But they are a list of what the generator
does, and it leaves out things every real shop has. So the profit of $231,465 is not one to trust yet.

## 1. What is missing, in the order to add it

**First: things the data already knows.** No new estimates are needed.

| Add | Why | Effect on 2025 |
|---|---|---|
| Unfinished boats | **Done.** What is in a build at a month end is something we own, not used up | Profit up $8,800, to $313,809 |
| Paying over the sales tax | **Done.** Each state gets it on its own due days (build history, section 16) | $37,550 paid of $38,506 collected; the rest is due in January. Profit unchanged |
| The owners' money as one account | **Done.** It sat in two: cash brought in, and "initial stock entry offset" | None |
| Last year's profit kept apart from what the owners put in | **Done.** Owners want to see which is which | None. $250,000 put in is an estimate; the other $323,753 is profit kept |

**Second: what it costs to have a shop. All done.** These are our estimates, with no source.

| Add | Estimate | A year |
|---|---|---:|
| Equipment (welders, plate shear and brake, forklifts, coating booth, truck) and its wear | $260,000, worn out evenly over 10 years. **Done:** nine items in the table `EQUIPMENT` | $26,000 |
| A bank loan for part of it, and the interest | $150,000 at 8%. **Done:** paid back over 7 years, $2,337.93 a month | $11,398 of interest, and $16,657 paid back, which is not a cost |
| PSAP, the ERP service. | $2,000 a month. **Done** | $24,000 |
| Repairs under warranty, set aside when a boat is sold | 1% of boat sales. **Done.** It only grows: the data has no repairs yet | $17,090 |

**Third: people and taxes.** See section 2 for the wages.

| Add | What is known | A year |
|---|---|---:|
| Wages split into pay, payroll taxes, health insurance and paid days off | **Done:** `PEOPLE.md` | $844,890 in all, $15,890 more than the one line before |
| Oregon's Corporate Activity Tax | [$250 plus 0.57%](https://www.oregon.gov/dor/programs/businesses/Pages/corporate-activity-tax.aspx) of Oregon sales over $1 million, after subtracting 35% of the larger of labor or cost of goods. **Done** | $3,856, due in April |
| Payments to the owners | None are recorded | Not a cost; it lowers the owners' share |

How the tax comes about: $2,085,642 of the year's invoices went to Oregon customers, 77% of all. 35% of that share of the cost of
goods is about $453,000. That leaves $1,633,000, so $633,000 is over the first million.

**With all of this in the books, the shop earns $231,465,** about 8.5 cents of each sales dollar. Before the second and third
tables were in, it was $313,809. Only payments to the owners are left.

**Why this is still too rosy.** With our first prices the same sum came to about $48,000. The prices went up and the year
sold exactly as many boats, because the generator does not let customers react to a price. Real customers would, so
some of this profit would not be there.

**Left out on purpose**

- *Income tax.* An LLC with two or more members is [taxed as a partnership](https://www.irs.gov/businesses/small-businesses-self-employed/limited-liability-company-llc)
  unless it chooses otherwise. The members pay the tax on their shares, not the company. We assume that here.
- *Card fees, bad debts and returned goods.* Real, small, and better added when the app can post an entry.

## 2. What $35 an hour means

**Decided by Derald, 2026-12-25: it is the full cost of an hour,** not the pay. Office people at $80,000 and helpers at
$60,000 are read the same way.

First the $829,000 was split by national shares, as an estimate. Now the data has people, time cards and pay slips, so
the split is worked out from 14 made-up people and the real tax rates (`PEOPLE.md`).

| Part | Estimate: of $35 | Estimate: a year | From the pay slips |
|---|---:|---:|---:|
| Pay for hours worked | $25.69 | $608,500 | $648,691 |
| Payroll taxes and required insurance | $2.82 | $66,900 | $82,946 |
| Health insurance | $3.63 | $85,900 | $72,600 |
| Paid days off | $2.86 | $67,700 | $40,653 |
| **Together** | **$35.00** | **$829,000** | **$844,890** |

Why it is $15,890 more: the builders are here for more hours than the boats use. Boats are still charged $35 an hour, but
with the time between jobs each hour of building costs the shop close to $39.

How the estimate was made. In US manufacturing, for each $30.94 of pay, employers also spent [$3.40 on required taxes and
insurance, $4.37 on insurance such as health, and $3.44 on paid leave](https://www.bls.gov/news.release/archives/ecec_09122025.htm)
(June 2025). We split our $35 the same way. The pay it gives is close to the middle wage for welders in the US,
[$25.84 in May 2025](https://www.bls.gov/OOH/production/welders-cutters-solderers-and-brazers.htm). These are national
figures. No Oregon wage was found, and retirement pay is left out.

**A lesson for later.** If $35 were the pay itself, taxes and required insurance would add about $91,000 a year. With our
first prices that meant a loss of about $43,000. With the researched prices the shop would still earn about $140,000, if just
as many people bought the boats. So can it pay $35? That depends on how many customers a higher price loses.

**One more thing to look at.** The first plan paid the shop for 11,000 hours and used about 10,730 of them to build. That left
2% for cleaning, training and waiting. With real people, vacations and a busy spring, the builders are here for about
12,400 hours. A real shop may well need more.

**And the office.** These three boats carry 60% of the office pay and overhead. The other $456,000 has no one to pay it
until the jet sled and the wooden boats arrive.

## 3. New accounts

The numbers follow the ones in use. SAP's words are for students, from general knowledge, and not checked against a source.

| Number | Our name | In SAP's words |
|---|---|---|
| 144000 | Unfinished boats | Work in process |
| 160000 | Equipment | Fixed assets, acquisition cost |
| 161000 | Equipment, worn off so far | Accumulated depreciation |
| 213000 | Set aside for warranty repairs | Warranty provision |
| 221000 | Payroll taxes and benefits owed | Payroll liabilities |
| 230000 | Bank loan | Long-term debt |
| 300000 | What the owners put in (now also holds 399999) | Paid-in capital |
| 301000 | Profit kept from earlier years | Retained earnings |
| 302000 | Paid to the owners | Distributions |
| 545000 | Change in unfinished boats | Work in process, inventory change |
| 620000 | Pay for hours worked | Salaries and wages |
| 621000 | Payroll taxes and required insurance | Employer social costs |
| 622000 | Health and other insurance | Employee benefits |
| 623000 | Paid leave | Paid absences |
| 640000 | Wear on equipment | Depreciation expense |
| 650000 | Interest on the loan | Interest expense |
| 660000 | Oregon Corporate Activity Tax | Other taxes |
| 670000 | Warranty repairs | Warranty expense |
| 680000 | ERP service (PSAP) | Outside services |

`orf_books.py` stops when an account has no line in the statements. So each new one has to be placed when it arrives.

## 4. Our own names for the tables

The books are area 5 in the company plan's list, so this is a proposal for later. Seven journal fields go because they
are the same on every line or repeat another field: ledger, company, year, month, currency, debit/credit mark, document type.
No name is longer than 10 characters, the limit for field names in a DBF file.

| Our table | Holds | Our columns | SAP's tables |
|---|---|---|---|
| ACCOUNTS | Each account | ACCOUNT, NAME, KIND (own, owe, owners, income, cost) | SKA1, SKAT, SKB1 |
| ENTRIES | One event in the books | ENTRY, DAY, KIND, SOURCE (the document it came from), MADE_BY | BKPF |
| ENTRYLINES | Its lines, which add up to zero | ENTRY, LINE, ACCOUNT, AMOUNT, QTY, COSTCENTER, RUN, PART, PLANT, CUSTOMER, SUPPLIER, PO, POLINE, SALESORDER, SETTLED_BY, SETTLED_ON | ACDOCA |
| COSTCENTER | Each cost center, and who answers for it | COSTCENTER, NAME, LEAD | CSKS |

A plus is a debit and a minus is a credit, as the journal has it now. People who read the statements never see that.

## 5. Who found what

| Who | What |
|---|---|
| Derald (owner) | Asked for the books, gave the purpose they open with, and decided what $35 an hour means |
| Claude (Anthropic, Opus 5.6; the thread that built the books) | Wrote the statements, checks and this plan. Found the wage, benefit and tax sources linked above. Made the equipment, loan, warranty and ERP service estimates, which have no source |
| Claude (Anthropic; the thread that designs the company) | Built the year and its journal, made the wage and cost estimates in `orf_company.py`, and pointed out that parts in unfinished builds count as used up |
| Claude (Anthropic, Opus 5.6; the thread that built people and pay) | Wrote the time cards, pay slips and their checks. Found the 2025 federal and Oregon payroll rates (sources in [PEOPLE.md](PEOPLE.md)). Made the pay rate, health and injury insurance estimates, which have no source |
| Grok (xAI) | Researched the boat and trailer prices that the sales figures rest on. What was used of it, and what was checked: build history, section 9 |

The facts belong to the pages linked beside them. An AI is credited for finding them, not as proof that they are right.
