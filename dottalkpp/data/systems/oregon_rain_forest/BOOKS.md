# Oregon Rain Forest LLC: the books for 2025

Written by `scripts/orf_books.py` from the journal; do not edit by hand. The company is fictional, and every
price, wage and volume is an estimate. What is still missing from these books: `BOOKS_PLAN.md`. PSAP (PseudoSAP) is fictional too.
Not affiliated with or endorsed by SAP SE.

**To see the entries behind any line:** `python -I scripts/orf_books.py --line "Sales"`, with the line's name.
Dollars and cents. Brackets mean minus.

## What the books say

- **To the people who work here:** pay, payroll taxes and benefits cost $1,273,570, 31 cents of each sales dollar.
  After paying everyone else, $1,652,187 was left to share: 77% went to workers and 23% to the owners.
  Who they are, and how an hour becomes pay: `PEOPLE.md`.
- **To the owners and investors:** the company earned $378,616 on the $827,733 they had in it, 46%.
  That is still too good: the owners pay income tax on it themselves, and our customers never react to a price.
- **To whoever runs it:** the bank grew by $724,321, 1.9 times the profit. The rest comes from
  using up stock, bills and taxes not paid yet, and wear on equipment, which costs no cash. It is not extra earnings.
- **To customers and the states:** $105,630 of the cash is not ours. It is deposits on boats not delivered and sales tax.
  The states got $77,769 of sales tax in the year, each on its own due days.
- **Season:** 4 months lose money (Jan, Sep, Nov, Dec). Spring has to carry them.

## Did we make money? (profit and loss)

| Line | Amount | Accounts |
|---|---:|---|
| Sales | 4,152,597.80 | 400000 |
| Shipping paid by customers | 2,840.50 | 401000 |
| Cost of what we sold | (2,529,887.91) | 500000 |
| Paid above or below the planned part price | (1,054.65) | 530000 |
| Built above or below the planned cost | (6,472.06) | 540000 |
| Pay for hours worked | (967,355.41) | 620000 |
| Paid days off | (62,881.94) | 623000 |
| Payroll taxes and required insurance | (124,533.07) | 621000 |
| Health insurance | (118,800.00) | 622000 |
| Wages already counted in the boats | 536,197.06 | 510000, 520000, 545000 |
| Rent, power, insurance | (400,319.93) | 610000 |
| Parcel carrier | (2,616.25) | 630000 |
| Wear on equipment | (30,000.00) | 640000 |
| Set aside for warranty repairs | (25,456.31) | 670000 |
| ERP service (PSAP) | (24,000.00) | 680000 |
| Interest on the bank loan | (11,398.02) | 650000 |
| Oregon business tax | (8,243.53) | 660000 |
| **Profit** | **378,616.28** | |

**Why wages appear twice.** All pay is on the four lines for people. The hours spent building are also part of what each boat costs,
so they would count twice when the boat is sold. 536,197.06 of labor went into builds, and that much is taken back out.
What went into builds that were open on December 31, 11,306.44, is not used up. It is in what we own, as unfinished boats.

### What earns it

| What we sell | Sales | Cost | Left | Of each dollar |
|---|---:|---:|---:|---:|
| Boats we build | 2,545,630.00 | 1,277,718.11 | 1,267,911.89 | 50 cents |
| Motors, resold | 829,800.00 | 684,600.00 | 145,200.00 | 17 cents |
| Trailers, resold | 508,000.00 | 409,200.00 | 98,800.00 | 19 cents |
| Gear, resold | 141,177.80 | 94,305.00 | 46,872.80 | 33 cents |
| Boat options | 127,990.00 | 64,064.80 | 63,925.20 | 50 cents |

The cost of a boat holds its parts and the hours to build it. Rent and office pay are not in these costs.

## What do we own, and whose is it? (balance sheet)

| | 2025-01-01 | 2025-12-31 | Accounts |
|---|---:|---:|---|
| Cash in the bank | 350,000.00 | 1,074,320.86 | 110000 |
| Customers owe us | 0.00 | 15,571.32 | 121000 |
| Parts to build with | 99,478.00 | 54,241.85 | 140000 |
| Hulls, seats and kits | 154,570.64 | 132,623.96 | 141000 |
| Unfinished boats | 0.00 | 11,306.44 | 144000 |
| Finished boats and options | 4,570.40 | 17,639.88 | 142000 |
| Goods to resell | 173,684.00 | 64,839.00 | 143000 |
| Equipment, less its wear | 300,000.00 | 270,000.00 | 160000, 161000 |
| **We own** | **1,082,303.04** | **1,640,543.31** | |
| Owed to suppliers | 0.00 | 106,571.26 | 211000 |
| Received, supplier's invoice not in yet | 0.00 | 16,006.04 | 219000 |
| Customer deposits on boats not delivered | 104,570.40 | 104,038.60 | 212000 |
| Sales tax collected, not yet paid over | 0.00 | 1,591.24 | 220000 |
| Payroll taxes and benefits owed | 0.00 | 38,944.55 | 221000 |
| Oregon business tax, due in April | 0.00 | 8,243.53 | 222000 |
| Warranty repairs we may have to do | 0.00 | 25,456.31 | 213000 |
| Bank loan | 150,000.00 | 133,342.86 | 230000 |
| **We owe** | **254,570.40** | **434,194.39** | |
| What the owners put in | 250,000.00 | 250,000.00 | 300000 |
| Profit kept from earlier years | 577,732.64 | 577,732.64 | 301000 |
| Profit of the year | 0.00 | 378,616.28 | |
| **The owners' share** | **827,732.64** | **1,206,348.92** | |

What we own equals what we owe plus the owners' share, on both days.

The set-aside for warranty repairs is 1% of each boat's price. It only grows, because the data has no repairs yet.
The bank loan was $150,000 at 8% a year. Paying it back is not a cost; only the interest is.
What the equipment is worth, the loan, the ERP fee and the warranty share are our estimates, with no source.

## Where did the cash go? (cash by month)

| | Year | Jan | Feb | Mar | Apr | May | Jun | Jul | Aug | Sep | Oct | Nov | Dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Cash at the start | 350,000 | 350,000 | 442,525 | 703,974 | 854,441 | 1,051,374 | 1,131,164 | 1,111,800 | 1,148,360 | 1,228,974 | 1,142,768 | 1,161,170 | 1,049,151 |
| From customers, deposits and online orders | 1,145,849 | 119,239 | 182,011 | 106,771 | 200,068 | 101,318 | 91,248 | 85,223 | 72,467 | 41,141 | 54,468 | 11,738 | 80,158 |
| From customers, invoices | 3,072,846 | 75,163 | 222,183 | 304,390 | 476,086 | 399,901 | 327,031 | 306,130 | 374,188 | 180,659 | 212,800 | 76,707 | 117,608 |
| To suppliers | (1,726,988) | 0 | 0 | (112,658) | (319,313) | (260,391) | (288,940) | (186,757) | (210,408) | (155,305) | (102,227) | (57,248) | (33,741) |
| People: pay, taxes and benefits | (1,234,626) | (64,683) | (101,697) | (107,736) | (113,573) | (114,259) | (109,490) | (107,510) | (105,002) | (103,680) | (105,260) | (100,702) | (101,034) |
| Rent, power, insurance | (400,320) | (32,751) | (33,997) | (33,429) | (32,814) | (33,038) | (33,306) | (34,083) | (33,411) | (33,149) | (33,347) | (33,835) | (33,159) |
| Parcel carrier | (2,616) | (105) | (96) | (184) | (245) | (280) | (350) | (289) | (236) | (184) | (88) | (254) | (306) |
| Sales tax to the states | (77,769) | 0 | (2,615) | (2,349) | (8,939) | (9,123) | (1,219) | (21,816) | (12,645) | (11,351) | (3,606) | (4,087) | (18) |
| ERP service (PSAP) | (24,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) |
| Bank loan: interest and paying it back | (28,055) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) |
| **Cash at the end** | **1,074,321** | **442,525** | **703,974** | **854,441** | **1,051,374** | **1,131,164** | **1,111,800** | **1,148,360** | **1,228,974** | **1,142,768** | **1,161,170** | **1,049,151** | **1,074,321** |
| Profit, to compare | 378,616 | (67,958) | 21,020 | 106,874 | 102,416 | 144,740 | 112,607 | 74,459 | 29,704 | (28,719) | 3,642 | (49,361) | (70,808) |

Whole dollars, so a column can be off by one or two. Oregon's business tax is not here because it is paid in April. No owner payment appears because none was made.

### From profit to cash

| | Amount |
|---|---:|
| Profit | 378,616.28 |
| Customers owe us: more than at the start | (15,571.32) |
| Parts to build with: less than at the start | 45,236.15 |
| Hulls, seats and kits: less than at the start | 21,946.68 |
| Unfinished boats: more than at the start | (11,306.44) |
| Finished boats and options: more than at the start | (13,069.48) |
| Goods to resell: less than at the start | 108,845.00 |
| Equipment, less its wear: less than at the start | 30,000.00 |
| Owed to suppliers: more than at the start | 106,571.26 |
| Received, supplier's invoice not in yet: more than at the start | 16,006.04 |
| Customer deposits on boats not delivered: less than at the start | (531.80) |
| Sales tax collected, not yet paid over: more than at the start | 1,591.24 |
| Payroll taxes and benefits owed: more than at the start | 38,944.55 |
| Oregon business tax, due in April: more than at the start | 8,243.53 |
| Warranty repairs we may have to do: more than at the start | 25,456.31 |
| Bank loan: less than at the start | (16,657.14) |
| **Cash grew by** | **724,320.86** |

## Every account (trial balance)

Plus is a debit, brackets a credit. The column adds up to zero.

| Account | Name in the data | Balance | Where it goes |
|---|---|---:|---|
| 110000 | Bank account | 1,074,320.86 | Cash in the bank |
| 121000 | Customers owe us | 15,571.32 | Customers owe us |
| 140000 | Parts to build with | 54,241.85 | Parts to build with |
| 141000 | Hulls, seats and kits | 132,623.96 | Hulls, seats and kits |
| 142000 | Finished boats and options | 17,639.88 | Finished boats and options |
| 143000 | Goods to resell | 64,839.00 | Goods to resell |
| 144000 | Unfinished boats | 11,306.44 | Unfinished boats |
| 160000 | Equipment | 300,000.00 | Equipment, less its wear |
| 161000 | Equipment, worn off so far | (30,000.00) | Equipment, less its wear |
| 211000 | Owed to suppliers | (106,571.26) | Owed to suppliers |
| 212000 | Customer deposits on boats not delivered | (104,038.60) | Customer deposits on boats not delivered |
| 213000 | Warranty repairs we may have to do | (25,456.31) | Warranty repairs we may have to do |
| 219000 | Received, supplier's bill not in yet | (16,006.04) | Received, supplier's invoice not in yet |
| 220000 | Sales tax owed to the states | (1,591.24) | Sales tax collected, not yet paid over |
| 221000 | Payroll taxes and benefits owed | (38,944.55) | Payroll taxes and benefits owed |
| 222000 | Oregon business tax owed | (8,243.53) | Oregon business tax, due in April |
| 230000 | Bank loan | (133,342.86) | Bank loan |
| 300000 | What the owners put in | (250,000.00) | What the owners put in |
| 301000 | Profit kept from earlier years | (577,732.64) | Profit kept from earlier years |
| 400000 | Sales | (4,152,597.80) | Sales |
| 401000 | Shipping paid by customers | (2,840.50) | Shipping paid by customers |
| 500000 | Cost of what we sold | 2,529,887.91 | Cost of what we sold |
| 510000 | Parts used in builds | 1,539,868.43 | Wages already counted in the boats |
| 520000 | Builds put on the shelf | (2,064,759.05) | Wages already counted in the boats |
| 530000 | Paid above or below the planned part price | 1,054.65 | Paid above or below the planned part price |
| 540000 | Built above or below the planned cost | 6,472.06 | Built above or below the planned cost |
| 545000 | Change in unfinished boats | (11,306.44) | Wages already counted in the boats |
| 610000 | Rent, power, insurance | 400,319.93 | Rent, power, insurance |
| 620000 | Pay for hours worked | 967,355.41 | Pay for hours worked |
| 621000 | Payroll taxes and required insurance | 124,533.07 | Payroll taxes and required insurance |
| 622000 | Health insurance | 118,800.00 | Health insurance |
| 623000 | Paid days off | 62,881.94 | Paid days off |
| 630000 | Parcel carrier | 2,616.25 | Parcel carrier |
| 640000 | Wear on equipment | 30,000.00 | Wear on equipment |
| 650000 | Interest on the loan | 11,398.02 | Interest on the bank loan |
| 660000 | Oregon business tax | 8,243.53 | Oregon business tax |
| 670000 | Set aside for warranty repairs | 25,456.31 | Set aside for warranty repairs |
| 680000 | ERP service (PSAP) | 24,000.00 | ERP service (PSAP) |
| 940000 | Shop hours moved from Ergs to runs | 0.00 | Shop hours moved from Ergs to runs (always zero) |
| | **Together** | **0.00** | |

Statements and wording: Claude (Anthropic). Who found the facts behind them: `BOOKS_PLAN.md`, section 5.
