# Oregon Rain Forest LLC: the books for 2025

Written by `scripts/orf_books.py` from the journal; do not edit by hand. The company is fictional, and every
price, wage and volume is an estimate. What is still missing from these books: `BOOKS_PLAN.md`. PSAP (PseudoSAP) is fictional too.
Not affiliated with or endorsed by SAP SE.

**To see the entries behind any line:** `python -I scripts/orf_books.py --line "Sales"`, with the line's name.
Dollars and cents. Brackets mean minus.

## What the books say

- **To the people who work here:** pay, payroll taxes and benefits cost $1,271,597, 30 cents of each sales dollar.
  After paying everyone else, $1,652,258 was left to share: 77% went to workers and 23% to the owners.
  Who they are, and how an hour becomes pay: `PEOPLE.md`.
- **To the owners and investors:** the company earned $380,661 on the $827,082 they had in it, 46%.
  That is still too good: the owners pay income tax on it themselves, and our customers never react to a price.
- **To whoever runs it:** the bank grew by $668,063, 1.8 times the profit. The rest comes from
  using up stock, bills and taxes not paid yet, and wear on equipment, which costs no cash. It is not extra earnings.
- **To customers and the states:** $101,686 of the cash is not ours. It is deposits on boats not delivered and sales tax.
  The states got $77,769 of sales tax in the year, each on its own due days.
- **Season:** 5 months lose money (Jan, Sep, Oct, Nov, Dec). Spring has to carry them.

## Did we make money? (profit and loss)

| Line | Amount | Accounts |
|---|---:|---|
| Sales | 4,166,410.80 | 400000 |
| Shipping paid by customers | 2,821.50 | 401000 |
| Cost of what we sold | (2,537,184.56) | 500000 |
| Paid above or below the planned part price | (787.95) | 530000 |
| Built above or below the planned cost | (4,761.02) | 540000 |
| Pay for hours worked | (965,635.30) | 620000 |
| Paid days off | (62,831.94) | 623000 |
| Payroll taxes and required insurance | (124,330.08) | 621000 |
| Health insurance | (118,800.00) | 622000 |
| Wages already counted in the boats | 528,816.02 | 510000, 520000, 545000 |
| Rent, power, insurance | (401,213.73) | 610000 |
| Parcel carrier | (2,616.25) | 630000 |
| Wear on equipment | (30,000.00) | 640000 |
| Set aside for warranty repairs | (25,521.31) | 670000 |
| ERP service (PSAP) | (24,000.00) | 680000 |
| Interest on the bank loan | (11,398.02) | 650000 |
| Oregon business tax | (8,307.64) | 660000 |
| **Profit** | **380,660.52** | |

**Why wages appear twice.** All pay is on the four lines for people. The hours spent building are also part of what each boat costs,
so they would count twice when the boat is sold. 528,816.02 of labor went into builds, and that much is taken back out.
What went into builds that were open on December 31, 24,062.32, is not used up. It is in what we own, as unfinished boats.

### What earns it

| What we sell | Sales | Cost | Left | Of each dollar |
|---|---:|---:|---:|---:|
| Boats we build | 2,552,130.00 | 1,279,212.96 | 1,272,917.04 | 50 cents |
| Motors, resold | 835,800.00 | 689,500.00 | 146,300.00 | 18 cents |
| Trailers, resold | 509,000.00 | 410,000.00 | 99,000.00 | 19 cents |
| Gear, resold | 140,960.80 | 94,327.00 | 46,633.80 | 33 cents |
| Boat options | 128,520.00 | 64,144.60 | 64,375.40 | 50 cents |

The cost of a boat holds its parts and the hours to build it. Rent and office pay are not in these costs.

## What do we own, and whose is it? (balance sheet)

| | 2025-01-01 | 2025-12-31 | Accounts |
|---|---:|---:|---|
| Cash in the bank | 350,000.00 | 1,018,062.99 | 110000 |
| Customers owe us | 0.00 | 85,010.10 | 121000 |
| Parts to build with | 101,477.00 | 58,396.95 | 140000 |
| Hulls, seats and kits | 154,570.64 | 123,814.41 | 141000 |
| Unfinished boats | 0.00 | 24,062.32 | 144000 |
| Finished boats and options | 4,570.40 | 3,304.80 | 142000 |
| Goods to resell | 171,034.00 | 75,739.00 | 143000 |
| Equipment, less its wear | 300,000.00 | 270,000.00 | 160000, 161000 |
| **We own** | **1,081,652.04** | **1,658,390.57** | |
| Owed to suppliers | 0.00 | 132,903.90 | 211000 |
| Received, supplier's invoice not in yet | 0.00 | 9,826.88 | 219000 |
| Customer deposits on boats not delivered | 104,570.40 | 100,105.46 | 212000 |
| Sales tax collected, not yet paid over | 0.00 | 1,580.08 | 220000 |
| Payroll taxes and benefits owed | 0.00 | 39,060.28 | 221000 |
| Oregon business tax, due in April | 0.00 | 8,307.64 | 222000 |
| Warranty repairs we may have to do | 0.00 | 25,521.31 | 213000 |
| Bank loan | 150,000.00 | 133,342.86 | 230000 |
| **We owe** | **254,570.40** | **450,648.41** | |
| What the owners put in | 250,000.00 | 250,000.00 | 300000 |
| Profit kept from earlier years | 577,081.64 | 577,081.64 | 301000 |
| Profit of the year | 0.00 | 380,660.52 | |
| **The owners' share** | **827,081.64** | **1,207,742.16** | |

What we own equals what we owe plus the owners' share, on both days.

The set-aside for warranty repairs is 1% of each boat's price. It only grows, because the data has no repairs yet.
The bank loan was $150,000 at 8% a year. Paying it back is not a cost; only the interest is.
What the equipment is worth, the loan, the ERP fee and the warranty share are our estimates, with no source.

## Where did the cash go? (cash by month)

| | Year | Jan | Feb | Mar | Apr | May | Jun | Jul | Aug | Sep | Oct | Nov | Dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Cash at the start | 350,000 | 350,000 | 451,926 | 698,794 | 706,874 | 1,006,378 | 1,160,757 | 1,092,110 | 1,172,296 | 1,199,640 | 1,145,187 | 1,150,243 | 1,076,446 |
| From customers, deposits and online orders | 1,145,849 | 123,026 | 175,132 | 107,042 | 174,325 | 129,882 | 91,248 | 85,223 | 72,467 | 45,411 | 50,198 | 11,738 | 80,158 |
| From customers, invoices | 3,013,257 | 82,454 | 215,059 | 266,686 | 513,577 | 425,241 | 302,617 | 361,846 | 250,119 | 220,450 | 203,881 | 127,486 | 43,842 |
| To suppliers | (1,724,852) | 0 | 0 | (218,213) | (228,852) | (239,131) | (311,976) | (201,155) | (140,248) | (167,432) | (103,297) | (71,518) | (43,030) |
| People: pay, taxes and benefits | (1,232,537) | (65,798) | (102,392) | (106,717) | (112,991) | (114,259) | (109,416) | (107,549) | (104,794) | (103,561) | (104,139) | (99,807) | (101,115) |
| Rent, power, insurance | (401,214) | (33,313) | (33,897) | (33,833) | (33,034) | (33,613) | (33,328) | (33,619) | (32,979) | (33,448) | (33,530) | (33,044) | (33,575) |
| Parcel carrier | (2,616) | (105) | (96) | (184) | (245) | (280) | (350) | (289) | (236) | (184) | (114) | (228) | (306) |
| Sales tax to the states | (77,769) | 0 | (2,600) | (2,365) | (8,939) | (9,123) | (3,102) | (19,933) | (12,645) | (11,351) | (3,606) | (4,087) | (18) |
| ERP service (PSAP) | (24,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) |
| Bank loan: interest and paying it back | (28,055) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) |
| **Cash at the end** | **1,018,063** | **451,926** | **698,794** | **706,874** | **1,006,378** | **1,160,757** | **1,092,110** | **1,172,296** | **1,199,640** | **1,145,187** | **1,150,243** | **1,076,446** | **1,018,063** |
| Profit, to compare | 380,661 | (69,490) | 18,259 | 69,512 | 143,682 | 167,205 | 72,205 | 89,620 | 26,665 | (10,841) | (8,189) | (60,557) | (57,410) |

Whole dollars, so a column can be off by one or two. Oregon's business tax is not here because it is paid in April. No owner payment appears because none was made.

### From profit to cash

| | Amount |
|---|---:|
| Profit | 380,660.52 |
| Customers owe us: more than at the start | (85,010.10) |
| Parts to build with: less than at the start | 43,080.05 |
| Hulls, seats and kits: less than at the start | 30,756.23 |
| Unfinished boats: more than at the start | (24,062.32) |
| Finished boats and options: less than at the start | 1,265.60 |
| Goods to resell: less than at the start | 95,295.00 |
| Equipment, less its wear: less than at the start | 30,000.00 |
| Owed to suppliers: more than at the start | 132,903.90 |
| Received, supplier's invoice not in yet: more than at the start | 9,826.88 |
| Customer deposits on boats not delivered: less than at the start | (4,464.94) |
| Sales tax collected, not yet paid over: more than at the start | 1,580.08 |
| Payroll taxes and benefits owed: more than at the start | 39,060.28 |
| Oregon business tax, due in April: more than at the start | 8,307.64 |
| Warranty repairs we may have to do: more than at the start | 25,521.31 |
| Bank loan: less than at the start | (16,657.14) |
| **Cash grew by** | **668,062.99** |

## Every account (trial balance)

Plus is a debit, brackets a credit. The column adds up to zero.

| Account | Name in the data | Balance | Where it goes |
|---|---|---:|---|
| 110000 | Bank account | 1,018,062.99 | Cash in the bank |
| 121000 | Customers owe us | 85,010.10 | Customers owe us |
| 140000 | Parts to build with | 58,396.95 | Parts to build with |
| 141000 | Hulls, seats and kits | 123,814.41 | Hulls, seats and kits |
| 142000 | Finished boats and options | 3,304.80 | Finished boats and options |
| 143000 | Goods to resell | 75,739.00 | Goods to resell |
| 144000 | Unfinished boats | 24,062.32 | Unfinished boats |
| 160000 | Equipment | 300,000.00 | Equipment, less its wear |
| 161000 | Equipment, worn off so far | (30,000.00) | Equipment, less its wear |
| 211000 | Owed to suppliers | (132,903.90) | Owed to suppliers |
| 212000 | Customer deposits on boats not delivered | (100,105.46) | Customer deposits on boats not delivered |
| 213000 | Warranty repairs we may have to do | (25,521.31) | Warranty repairs we may have to do |
| 219000 | Received, supplier's bill not in yet | (9,826.88) | Received, supplier's invoice not in yet |
| 220000 | Sales tax owed to the states | (1,580.08) | Sales tax collected, not yet paid over |
| 221000 | Payroll taxes and benefits owed | (39,060.28) | Payroll taxes and benefits owed |
| 222000 | Oregon business tax owed | (8,307.64) | Oregon business tax, due in April |
| 230000 | Bank loan | (133,342.86) | Bank loan |
| 300000 | What the owners put in | (250,000.00) | What the owners put in |
| 301000 | Profit kept from earlier years | (577,081.64) | Profit kept from earlier years |
| 400000 | Sales | (4,166,410.80) | Sales |
| 401000 | Shipping paid by customers | (2,821.50) | Shipping paid by customers |
| 500000 | Cost of what we sold | 2,537,184.56 | Cost of what we sold |
| 510000 | Parts used in builds | 1,537,154.33 | Wages already counted in the boats |
| 520000 | Builds put on the shelf | (2,041,908.03) | Wages already counted in the boats |
| 530000 | Paid above or below the planned part price | 787.95 | Paid above or below the planned part price |
| 540000 | Built above or below the planned cost | 4,761.02 | Built above or below the planned cost |
| 545000 | Change in unfinished boats | (24,062.32) | Wages already counted in the boats |
| 610000 | Rent, power, insurance | 401,213.73 | Rent, power, insurance |
| 620000 | Pay for hours worked | 965,635.30 | Pay for hours worked |
| 621000 | Payroll taxes and required insurance | 124,330.08 | Payroll taxes and required insurance |
| 622000 | Health insurance | 118,800.00 | Health insurance |
| 623000 | Paid days off | 62,831.94 | Paid days off |
| 630000 | Parcel carrier | 2,616.25 | Parcel carrier |
| 640000 | Wear on equipment | 30,000.00 | Wear on equipment |
| 650000 | Interest on the loan | 11,398.02 | Interest on the bank loan |
| 660000 | Oregon business tax | 8,307.64 | Oregon business tax |
| 670000 | Set aside for warranty repairs | 25,521.31 | Set aside for warranty repairs |
| 680000 | ERP service (PSAP) | 24,000.00 | ERP service (PSAP) |
| 940000 | Shop hours moved from Ergs to runs | 0.00 | Shop hours moved from Ergs to runs (always zero) |
| | **Together** | **0.00** | |

Statements and wording: Claude (Anthropic). Who found the facts behind them: `BOOKS_PLAN.md`, section 5.
