# Oregon Rain Forest LLC: the books for 2025

Written by `scripts/orf_books.py` from the journal; do not edit by hand. The company is fictional, and every
price, wage and volume is an estimate. What is still missing from these books: `BOOKS_PLAN.md`.

**To see the entries behind any line:** `python -I scripts/orf_books.py --line "Sales"`, with the line's name.
Dollars and cents. Brackets mean minus.

## What the books say

- **To the people who work here:** pay, payroll taxes and benefits cost $844,890, 31 cents of each sales dollar.
  After paying suppliers, landlords and carriers, $1,149,899 was left to share: 73% went to workers and 27% to the owners.
  Who they are, and how an hour becomes pay: `PEOPLE.md`.
- **To the owners and investors:** the company earned $305,009 on the $573,753 they had in it, 53%.
  That is too good: these books have no wear on equipment, no loan and no business tax yet.
- **To whoever runs it:** the bank grew by $449,184, 1.5 times the profit. The rest comes from
  using up stock, bills not paid yet, and sales and payroll taxes not paid over. It is not extra earnings.
- **To customers and the states:** $93,020 of the cash is not ours. It is deposits on boats not delivered and sales tax.
  No sales tax was paid over all year.
- **Season:** 4 months lose money (Jan, Oct, Nov, Dec). Spring has to carry them.

## Did we make money? (profit and loss)

| Line | Amount | Accounts |
|---|---:|---|
| Sales | 2,712,509.30 | 400000 |
| Shipping paid by customers | 2,831.00 | 401000 |
| Cost of what we sold | (1,685,252.97) | 500000 |
| Paid above or below the planned part price | (862.70) | 530000 |
| Built above or below the planned cost | (5,135.43) | 540000 |
| Pay for hours worked | (648,690.57) | 620000 |
| Paid days off | (40,653.08) | 623000 |
| Payroll taxes and required insurance | (82,946.23) | 621000 |
| Health insurance | (72,600.00) | 622000 |
| Wages already counted in the boats, less parts in unfinished builds | 367,309.24 | 510000, 520000 |
| Rent, power, insurance | (238,892.33) | 610000 |
| Parcel carrier | (2,607.50) | 630000 |
| **Profit** | **305,008.73** | |

**Why wages appear twice.** All pay is on the four lines for people. The hours spent building are also part of what each boat costs,
so they would count twice when the boat is sold. 376,109.18 of labor went into builds, and that much is taken back out.
The same line still holds 8,799.94 of parts in builds that were open on December 31. Those parts were not used up,
so the true profit is that much higher. An account for unfinished boats would fix it (`BOOKS_PLAN.md`).

### What earns it

| What we sell | Sales | Cost | Left | Of each dollar |
|---|---:|---:|---:|---:|
| Boats we build | 1,709,002.50 | 916,142.77 | 792,859.73 | 46 cents |
| Trailers, resold | 389,000.00 | 312,650.00 | 76,350.00 | 20 cents |
| Motors, resold | 379,400.00 | 313,600.00 | 65,800.00 | 17 cents |
| Gear, resold | 135,716.80 | 91,596.00 | 44,120.80 | 33 cents |
| Boat options | 99,390.00 | 51,264.20 | 48,125.80 | 48 cents |

The cost of a boat holds its parts and the hours to build it. Rent and office pay are not in these costs.

## What do we own, and whose is it? (balance sheet)

| | 2025-01-01 | 2025-12-31 | Accounts |
|---|---:|---:|---|
| Cash in the bank | 350,000.00 | 799,183.62 | 110000 |
| Customers owe us | 0.00 | 74,967.72 | 121000 |
| Parts to build with | 70,903.00 | 42,650.25 | 140000 |
| Hulls, seats and kits | 116,026.42 | 101,997.43 | 141000 |
| Finished boats and options | 3,340.40 | 11,730.98 | 142000 |
| Goods to resell | 91,184.00 | 39,860.00 | 143000 |
| **We own** | **631,453.82** | **1,070,390.00** | |
| Owed to suppliers | 0.00 | 56,687.12 | 211000 |
| Received, supplier's invoice not in yet | 0.00 | 16,925.80 | 219000 |
| Customer deposits on boats not delivered | 57,700.80 | 54,513.90 | 212000 |
| Sales tax collected, not yet paid over | 0.00 | 38,505.87 | 220000 |
| Payroll taxes and benefits owed | 0.00 | 24,995.56 | 221000 |
| **We owe** | **57,700.80** | **191,628.25** | |
| Owners' money at the start | 573,753.02 | 573,753.02 | 300000, 399999 |
| Profit of the year | 0.00 | 305,008.73 | |
| **The owners' share** | **573,753.02** | **878,761.75** | |

What we own equals what we owe plus the owners' share, on both days.

## Where did the cash go? (cash by month)

| | Year | Jan | Feb | Mar | Apr | May | Jun | Jul | Aug | Sep | Oct | Nov | Dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Cash at the start | 350,000 | 350,000 | 382,274 | 512,715 | 613,616 | 735,524 | 801,241 | 833,457 | 824,802 | 845,797 | 857,803 | 901,725 | 843,920 |
| From customers, deposits and online orders | 705,915 | 61,648 | 110,053 | 79,369 | 122,044 | 81,995 | 50,860 | 41,759 | 59,968 | 11,498 | 35,949 | 16,196 | 34,575 |
| From customers, invoices | 1,969,777 | 33,402 | 106,167 | 204,607 | 270,351 | 299,535 | 281,777 | 149,517 | 208,691 | 143,480 | 160,286 | 57,797 | 54,166 |
| To suppliers | (1,165,114) | 0 | 0 | (91,999) | (173,420) | (217,533) | (205,512) | (107,826) | (157,410) | (54,089) | (64,132) | (46,031) | (47,161) |
| People: pay, taxes and benefits | (819,894) | (42,473) | (66,226) | (70,881) | (76,879) | (78,284) | (73,991) | (72,119) | (70,103) | (68,825) | (68,139) | (65,977) | (65,999) |
| Rent, power, insurance | (238,892) | (20,198) | (19,457) | (20,003) | (19,952) | (19,725) | (20,584) | (19,653) | (19,915) | (19,902) | (19,903) | (19,616) | (19,985) |
| Parcel carrier | (2,608) | (105) | (96) | (192) | (236) | (271) | (332) | (332) | (236) | (158) | (140) | (175) | (332) |
| **Cash at the end** | **799,184** | **382,274** | **512,715** | **613,616** | **735,524** | **801,241** | **833,457** | **824,802** | **845,797** | **857,803** | **901,725** | **843,920** | **799,184** |
| Profit, to compare | 305,009 | (86,044) | 7,420 | 68,832 | 50,604 | 117,787 | 100,965 | 37,875 | 55,619 | 4,711 | (18,948) | (4,694) | (29,117) |

Whole dollars, so a column can be off by one or two. No sales tax, tax, loan or owner payment appears because none was made.

### From profit to cash

| | Amount |
|---|---:|
| Profit | 305,008.73 |
| Customers owe us: more than at the start | (74,967.72) |
| Parts to build with: less than at the start | 28,252.75 |
| Hulls, seats and kits: less than at the start | 14,028.99 |
| Finished boats and options: more than at the start | (8,390.58) |
| Goods to resell: less than at the start | 51,324.00 |
| Owed to suppliers: more than at the start | 56,687.12 |
| Received, supplier's invoice not in yet: more than at the start | 16,925.80 |
| Customer deposits on boats not delivered: less than at the start | (3,186.90) |
| Sales tax collected, not yet paid over: more than at the start | 38,505.87 |
| Payroll taxes and benefits owed: more than at the start | 24,995.56 |
| **Cash grew by** | **449,183.62** |

## Every account (trial balance)

Plus is a debit, brackets a credit. The column adds up to zero.

| Account | Name in the data | Balance | Where it goes |
|---|---|---:|---|
| 110000 | Bank account | 799,183.62 | Cash in the bank |
| 121000 | Receivables domestic (reconciliation) | 74,967.72 | Customers owe us |
| 140000 | Inventory raw materials | 42,650.25 | Parts to build with |
| 141000 | Inventory hulls and seats | 101,997.43 | Hulls, seats and kits |
| 142000 | Inventory boats and options | 11,730.98 | Finished boats and options |
| 143000 | Inventory trading goods | 39,860.00 | Goods to resell |
| 211000 | Payables domestic (reconciliation) | (56,687.12) | Owed to suppliers |
| 212000 | Customer deposits and prepayments | (54,513.90) | Customer deposits on boats not delivered |
| 219000 | GR/IR clearing | (16,925.80) | Received, supplier's invoice not in yet |
| 220000 | Sales tax payable | (38,505.87) | Sales tax collected, not yet paid over |
| 221000 | Payroll taxes and benefits owed | (24,995.56) | Payroll taxes and benefits owed |
| 300000 | Retained earnings / opening balance | (292,299.20) | Owners' money at the start |
| 399999 | Initial stock entry offset | (281,453.82) | Owners' money at the start |
| 400000 | Revenue product sales | (2,712,509.30) | Sales |
| 401000 | Shipping charged to customers | (2,831.00) | Shipping paid by customers |
| 500000 | Cost of goods sold | 1,685,252.97 | Cost of what we sold |
| 510000 | Consumption of parts (production) | 1,170,296.39 | Wages already counted in the boats, less parts in unfinished builds |
| 520000 | Production output (inventory change) | (1,537,605.63) | Wages already counted in the boats, less parts in unfinished builds |
| 530000 | Purchase price variance | 862.70 | Paid above or below the planned part price |
| 540000 | Production variance (settled runs) | 5,135.43 | Built above or below the planned cost |
| 610000 | Rent, power, insurance | 238,892.33 | Rent, power, insurance |
| 620000 | Pay for hours worked | 648,690.57 | Pay for hours worked |
| 621000 | Payroll taxes and required insurance | 82,946.23 | Payroll taxes and required insurance |
| 622000 | Health insurance | 72,600.00 | Health insurance |
| 623000 | Paid days off | 40,653.08 | Paid days off |
| 630000 | Parcel carrier | 2,607.50 | Parcel carrier |
| 940000 | Labor charged to production runs | 0.00 | Shop hours moved from Ergs to runs (always zero) |
| | **Together** | **0.00** | |

Statements and wording: Claude (Anthropic). Who found the facts behind them: `BOOKS_PLAN.md`, section 5.
