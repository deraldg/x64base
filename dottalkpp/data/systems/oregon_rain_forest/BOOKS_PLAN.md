# What Oregon Rain Forest's books still need

Status: proposal, review-needed. Started 2026-12-25 by member.ai.claude.
The books as they stand: `BOOKS.md`. Everything here is for a fictional shop of about 20 people. Nothing in this
file is in the data yet. **Not affiliated with or endorsed by SAP SE.** This is not tax advice.

The books balance, and every number leads back to its entries. But they are a list of what the generator
does, and it leaves out things every real shop has. So the profit of $128,909 is not one to trust yet.

## 1. What is missing, in the order to add it

**First: things the data already knows.** No new estimates are needed.

| Add | Why | Effect on 2025 |
|---|---|---|
| Unfinished boats | Parts in builds still open on December 31 count as used up today | Profit up $16,053 |
| Paying over the sales tax | $37,609 was collected for Washington, Idaho and California, and never sent | Cash down, profit unchanged |
| The owners' money as one account | It sits in two: cash brought in, and "initial stock entry offset" | None |
| Last year's profit kept apart from what the owners put in | Owners want to see which is which | None |

**Second: what it costs to have a shop.** These are our estimates, with no source.

| Add | Estimate | A year |
|---|---|---:|
| Equipment (welders, plate shear and brake, forklifts, coating booth, truck) and its wear | $260,000, worn out evenly over 10 years | $26,000 |
| A bank loan for part of it, and the interest | $150,000 at 8% | $12,000 in the first year |
| PSAP, the ERP service. The client never pays for it today | $2,000 a month | $24,000 |
| Repairs under warranty, set aside when a boat is sold | 1% of boat sales | $15,200 |

**Third: people and taxes.** See section 2 for the wages.

| Add | What is known | A year |
|---|---|---:|
| Wages split into pay, payroll taxes, health insurance and paid leave | One line of $829,000 today | No change in total |
| Oregon's Corporate Activity Tax | [$250 plus 0.57%](https://www.oregon.gov/dor/programs/businesses/Pages/corporate-activity-tax.aspx) of Oregon sales over $1 million, after subtracting 35% of the larger of labor or cost of goods | About $3,200 |
| Payments to the owners | None are recorded | Not a cost; it lowers the owners' share |

The tax estimate: $1,990,337 of the year's invoices went to Oregon customers, 77% of all. 35% of that share of the cost of
goods is about $469,000. That leaves $1,522,000, so $522,000 is over the first million.

**Together, the shop would earn about $65,000, not $129,000:** 128,909 + 16,053 - 26,000 - 12,000 - 24,000 - 15,200 -
3,200 = 64,562. That is about 2.5 cents of each sales dollar.

**Left out on purpose**

- *Income tax.* An LLC with two or more members is [taxed as a partnership](https://www.irs.gov/businesses/small-businesses-self-employed/limited-liability-company-llc)
  unless it chooses otherwise. The members pay the tax on their shares, not the company. We assume that here.
- *A pay slip for each worker.* That belongs with a people area: workers, skills, schedules and pay.
- *Card fees, bad debts and returned goods.* Real, small, and better added when the app can post an entry.

## 2. What $35 an hour means

**Decided by Derald, 2026-12-25: it is the full cost of an hour,** not the pay. Office people at $80,000 and helpers at
$60,000 are read the same way. The company's total does not change; the one line of $829,000 splits into four.

| Part | Of $35 | Of $829,000 |
|---|---:|---:|
| Pay for hours worked | $25.69 | $608,500 |
| Payroll taxes and required insurance | $2.82 | $66,900 |
| Health and other insurance | $3.63 | $85,900 |
| Paid leave | $2.86 | $67,700 |

How the numbers were made. In US manufacturing, for each $30.94 of pay, employers also spent [$3.40 on required taxes and
insurance, $4.37 on insurance such as health, and $3.44 on paid leave](https://www.bls.gov/news.release/archives/ecec_09122025.htm)
(June 2025). We split our $35 the same way. The pay it gives is close to the middle wage for welders in the US,
[$25.84 in May 2025](https://www.bls.gov/OOH/production/welders-cutters-solderers-and-brazers.htm). These are national
figures. No Oregon wage was found, and retirement pay is left out.

**A lesson for later.** If $35 were the pay itself, taxes and required insurance would add about $91,000, and the $65,000
profit would become a loss of about $27,000. To pay $35, what would a boat have to cost, and would people still buy it?

**One more thing to look at.** The shop is paid for 11,000 hours and spends about 10,730 of them building. That leaves
2% for cleaning, training and waiting. A real shop has far more hours like that. Either the paid hours go
up or the plan needs fewer boats.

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
| 620000 | Pay for hours worked (now all people costs) | Salaries and wages |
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
| Grok (xAI) | Researched the boat and trailer prices that the sales figures rest on. What was used of it, and what was checked: build history, section 9 |

The facts belong to the pages linked beside them. An AI is credited for finding them, not as proof that they are right.
