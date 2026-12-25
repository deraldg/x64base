# Oregon Rain Forest LLC: the books for 2025

Written by `scripts/orf_books.py` from the journal; do not edit by hand. The company is fictional, and every
price, wage and volume is an estimate. What is still missing from these books: `BOOKS_PLAN.md`.

**To see the entries behind any line:** `python -I scripts/orf_books.py --line "Sales"`, with the line's name.
Dollars and cents. Brackets mean minus.

## What the books say

- **To the people who work here:** pay, payroll taxes and benefits cost $845,864, 33 cents of each sales dollar.
  After paying suppliers, landlords and carriers, $957,908 was left to share: 88% went to workers and 12% to the owners.
  Who they are, and how an hour becomes pay: `PEOPLE.md`.
- **To the owners and investors:** the company earned $112,045 on the $581,997 they had in it, 19%.
  That is too good: these books have no wear on equipment, no loan and no business tax yet.
- **To whoever runs it:** the bank grew by $277,031, 2.5 times the profit. The rest comes from
  using up stock, bills not paid yet, and sales and payroll taxes not paid over. It is not extra earnings.
- **To customers and the states:** $90,029 of the cash is not ours. It is deposits on boats not delivered and sales tax.
  No sales tax was paid over all year.
- **Season:** 5 months lose money (Jan, Sep, Oct, Nov, Dec). Spring has to carry them.

## Did we make money? (profit and loss)

| Line | Amount | Accounts |
|---|---:|---|
| Sales | 2,585,669.30 | 400000 |
| Shipping paid by customers | 2,831.00 | 401000 |
| Cost of what we sold | (1,742,348.97) | 500000 |
| Paid above or below the planned part price | (959.70) | 530000 |
| Built above or below the planned cost | (4,693.10) | 540000 |
| Pay for hours worked | (649,571.64) | 620000 |
| Paid days off | (40,653.08) | 623000 |
| Payroll taxes and required insurance | (83,039.24) | 621000 |
| Health insurance | (72,600.00) | 622000 |
| Wages already counted in the boats, less parts in unfinished builds | 359,613.87 | 510000, 520000 |
| Rent, power, insurance | (239,596.40) | 610000 |
| Parcel carrier | (2,607.50) | 630000 |
| **Profit** | **112,044.54** | |

**Why wages appear twice.** All pay is on the four lines for people. The hours spent building are also part of what each boat costs,
so they would count twice when the boat is sold. 375,666.85 of labor went into builds, and that much is taken back out.
The same line still holds 16,052.98 of parts in builds that were open on December 31. Those parts were not used up,
so the true profit is that much higher. An account for unfinished boats would fix it (`BOOKS_PLAN.md`).

### What earns it

| What we sell | Sales | Cost | Left | Of each dollar |
|---|---:|---:|---:|---:|
| Boats we build | 1,521,822.50 | 916,142.77 | 605,679.73 | 40 cents |
| Motors, resold | 424,900.00 | 354,550.00 | 70,350.00 | 17 cents |
| Trailers, resold | 412,200.00 | 330,050.00 | 82,150.00 | 20 cents |
| Gear, resold | 135,716.80 | 91,596.00 | 44,120.80 | 33 cents |
| Boat options | 91,030.00 | 50,010.20 | 41,019.80 | 45 cents |

The cost of a boat holds its parts and the hours to build it. Rent and office pay are not in these costs.

## What do we own, and whose is it? (balance sheet)

| | 2025-01-01 | 2025-12-31 | Accounts |
|---|---:|---:|---|
| Cash in the bank | 350,000.00 | 627,031.44 | 110000 |
| Customers owe us | 0.00 | 62,162.60 | 121000 |
| Parts to build with | 70,738.00 | 40,490.65 | 140000 |
| Hulls, seats and kits | 116,026.42 | 97,408.99 | 141000 |
| Finished boats and options | 3,175.40 | 11,499.98 | 142000 |
| Goods to resell | 98,084.00 | 42,710.00 | 143000 |
| **We own** | **638,023.82** | **881,303.66** | |
| Owed to suppliers | 0.00 | 55,882.50 | 211000 |
| Received, supplier's invoice not in yet | 0.00 | 16,521.80 | 219000 |
| Customer deposits on boats not delivered | 56,026.80 | 52,419.90 | 212000 |
| Sales tax collected, not yet paid over | 0.00 | 37,608.87 | 220000 |
| Payroll taxes and benefits owed | 0.00 | 24,829.03 | 221000 |
| **We owe** | **56,026.80** | **187,262.10** | |
| Owners' money at the start | 581,997.02 | 581,997.02 | 300000, 399999 |
| Profit of the year | 0.00 | 112,044.54 | |
| **The owners' share** | **581,997.02** | **694,041.56** | |

What we own equals what we owe plus the owners' share, on both days.

## Where did the cash go? (cash by month)

| | Year | Jan | Feb | Mar | Apr | May | Jun | Jul | Aug | Sep | Oct | Nov | Dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Cash at the start | 350,000 | 350,000 | 380,003 | 504,350 | 594,691 | 695,025 | 735,472 | 737,803 | 718,818 | 716,755 | 715,652 | 743,477 | 674,483 |
| From customers, deposits and online orders | 683,967 | 60,076 | 106,855 | 76,777 | 117,982 | 79,703 | 49,018 | 40,199 | 58,036 | 11,366 | 34,917 | 15,818 | 33,219 |
| From customers, invoices | 1,876,373 | 32,654 | 103,243 | 198,855 | 260,039 | 287,357 | 268,410 | 143,124 | 198,365 | 132,903 | 147,161 | 45,485 | 58,777 |
| To suppliers | (1,220,069) | 0 | 0 | (94,214) | (180,620) | (228,333) | (220,189) | (110,202) | (168,210) | (56,489) | (64,132) | (43,941) | (53,739) |
| People: pay, taxes and benefits | (821,035) | (42,425) | (66,198) | (70,881) | (76,879) | (78,284) | (73,991) | (72,119) | (70,103) | (68,825) | (69,770) | (66,231) | (65,330) |
| Rent, power, insurance | (239,596) | (20,198) | (19,457) | (20,003) | (19,952) | (19,725) | (20,584) | (19,653) | (19,915) | (19,902) | (20,211) | (19,950) | (20,047) |
| Parcel carrier | (2,608) | (105) | (96) | (192) | (236) | (271) | (332) | (332) | (236) | (158) | (140) | (175) | (332) |
| **Cash at the end** | **627,031** | **380,003** | **504,350** | **594,691** | **695,025** | **735,472** | **737,803** | **718,818** | **716,755** | **715,652** | **743,477** | **674,483** | **627,031** |
| Profit, to compare | 112,045 | (88,892) | 986 | 51,329 | 26,251 | 95,670 | 70,614 | 19,203 | 35,223 | (11,492) | (28,902) | (13,386) | (44,559) |

Whole dollars, so a column can be off by one or two. No sales tax, tax, loan or owner payment appears because none was made.

### From profit to cash

| | Amount |
|---|---:|
| Profit | 112,044.54 |
| Customers owe us: more than at the start | (62,162.60) |
| Parts to build with: less than at the start | 30,247.35 |
| Hulls, seats and kits: less than at the start | 18,617.43 |
| Finished boats and options: more than at the start | (8,324.58) |
| Goods to resell: less than at the start | 55,374.00 |
| Owed to suppliers: more than at the start | 55,882.50 |
| Received, supplier's invoice not in yet: more than at the start | 16,521.80 |
| Customer deposits on boats not delivered: less than at the start | (3,606.90) |
| Sales tax collected, not yet paid over: more than at the start | 37,608.87 |
| Payroll taxes and benefits owed: more than at the start | 24,829.03 |
| **Cash grew by** | **277,031.44** |

## Every account (trial balance)

Plus is a debit, brackets a credit. The column adds up to zero.

| Account | Name in the data | Balance | Where it goes |
|---|---|---:|---|
| 110000 | Bank account | 627,031.44 | Cash in the bank |
| 121000 | Receivables domestic (reconciliation) | 62,162.60 | Customers owe us |
| 140000 | Inventory raw materials | 40,490.65 | Parts to build with |
| 141000 | Inventory hulls and seats | 97,408.99 | Hulls, seats and kits |
| 142000 | Inventory boats and options | 11,499.98 | Finished boats and options |
| 143000 | Inventory trading goods | 42,710.00 | Goods to resell |
| 211000 | Payables domestic (reconciliation) | (55,882.50) | Owed to suppliers |
| 212000 | Customer deposits and prepayments | (52,419.90) | Customer deposits on boats not delivered |
| 219000 | GR/IR clearing | (16,521.80) | Received, supplier's invoice not in yet |
| 220000 | Sales tax payable | (37,608.87) | Sales tax collected, not yet paid over |
| 221000 | Payroll taxes and benefits owed | (24,829.03) | Payroll taxes and benefits owed |
| 300000 | Retained earnings / opening balance | (293,973.20) | Owners' money at the start |
| 399999 | Initial stock entry offset | (288,023.82) | Owners' money at the start |
| 400000 | Revenue product sales | (2,585,669.30) | Sales |
| 401000 | Shipping charged to customers | (2,831.00) | Shipping paid by customers |
| 500000 | Cost of goods sold | 1,742,348.97 | Cost of what we sold |
| 510000 | Consumption of parts (production) | 1,176,229.43 | Wages already counted in the boats, less parts in unfinished builds |
| 520000 | Production output (inventory change) | (1,535,843.30) | Wages already counted in the boats, less parts in unfinished builds |
| 530000 | Purchase price variance | 959.70 | Paid above or below the planned part price |
| 540000 | Production variance (settled runs) | 4,693.10 | Built above or below the planned cost |
| 610000 | Rent, power, insurance | 239,596.40 | Rent, power, insurance |
| 620000 | Pay for hours worked | 649,571.64 | Pay for hours worked |
| 621000 | Payroll taxes and required insurance | 83,039.24 | Payroll taxes and required insurance |
| 622000 | Health insurance | 72,600.00 | Health insurance |
| 623000 | Paid days off | 40,653.08 | Paid days off |
| 630000 | Parcel carrier | 2,607.50 | Parcel carrier |
| 940000 | Labor charged to production runs | 0.00 | Shop hours moved from Ergs to runs (always zero) |
| | **Together** | **0.00** | |

Statements and wording: Claude (Anthropic). Who found the facts behind them: `BOOKS_PLAN.md`, section 5.
