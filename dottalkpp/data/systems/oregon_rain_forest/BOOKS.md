# Oregon Rain Forest LLC: the books for 2025

Written by `scripts/orf_books.py` from the journal; do not edit by hand. The company is fictional, and every
price, wage and volume is an estimate. What is still missing from these books: `BOOKS_PLAN.md`. PSAP (PseudoSAP) is fictional too.
Not affiliated with or endorsed by SAP SE.

**To see the entries behind any line:** `python -I scripts/orf_books.py --line "Sales"`, with the line's name.
Dollars and cents. Brackets mean minus.

## What the books say

- **To the people who work here:** pay, payroll taxes and benefits cost $844,890, 31 cents of each sales dollar.
  After paying everyone else, $1,076,355 was left to share: 78% went to workers and 22% to the owners.
  Who they are, and how an hour becomes pay: `PEOPLE.md`.
- **To the owners and investors:** the company earned $231,465 on the $683,753 they had in it, 34%.
  That is still too good: the owners pay income tax on it themselves, and our customers never react to a price.
- **To whoever runs it:** the bank grew by $359,578, 1.6 times the profit. The rest comes from
  using up stock, bills and taxes not paid yet, and wear on equipment, which costs no cash. It is not extra earnings.
- **To customers and the states:** $55,469 of the cash is not ours. It is deposits on boats not delivered and sales tax.
  The states got $37,550 of sales tax in the year, each on its own due days.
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
| Wages already counted in the boats | 376,109.18 | 510000, 520000, 545000 |
| Rent, power, insurance | (238,892.33) | 610000 |
| Parcel carrier | (2,607.50) | 630000 |
| Wear on equipment | (26,000.00) | 640000 |
| Set aside for warranty repairs | (17,090.04) | 670000 |
| ERP service (PSAP) | (24,000.00) | 680000 |
| Interest on the bank loan | (11,398.02) | 650000 |
| Oregon business tax | (3,855.76) | 660000 |
| **Profit** | **231,464.85** | |

**Why wages appear twice.** All pay is on the four lines for people. The hours spent building are also part of what each boat costs,
so they would count twice when the boat is sold. 376,109.18 of labor went into builds, and that much is taken back out.
What went into builds that were open on December 31, 8,799.94, is not used up. It is in what we own, as unfinished boats.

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
| Cash in the bank | 350,000.00 | 709,577.99 | 110000 |
| Customers owe us | 0.00 | 74,967.72 | 121000 |
| Parts to build with | 70,903.00 | 42,650.25 | 140000 |
| Hulls, seats and kits | 116,026.42 | 101,997.43 | 141000 |
| Unfinished boats | 0.00 | 8,799.94 | 144000 |
| Finished boats and options | 3,340.40 | 11,730.98 | 142000 |
| Goods to resell | 91,184.00 | 39,860.00 | 143000 |
| Equipment, less its wear | 260,000.00 | 234,000.00 | 160000, 161000 |
| **We own** | **891,453.82** | **1,223,584.31** | |
| Owed to suppliers | 0.00 | 56,687.12 | 211000 |
| Received, supplier's invoice not in yet | 0.00 | 16,925.80 | 219000 |
| Customer deposits on boats not delivered | 57,700.80 | 54,513.90 | 212000 |
| Sales tax collected, not yet paid over | 0.00 | 955.40 | 220000 |
| Payroll taxes and benefits owed | 0.00 | 24,995.56 | 221000 |
| Oregon business tax, due in April | 0.00 | 3,855.76 | 222000 |
| Warranty repairs we may have to do | 0.00 | 17,090.04 | 213000 |
| Bank loan | 150,000.00 | 133,342.86 | 230000 |
| **We owe** | **207,700.80** | **308,366.44** | |
| What the owners put in | 250,000.00 | 250,000.00 | 300000 |
| Profit kept from earlier years | 433,753.02 | 433,753.02 | 301000 |
| Profit of the year | 0.00 | 231,464.85 | |
| **The owners' share** | **683,753.02** | **915,217.87** | |

What we own equals what we owe plus the owners' share, on both days.

The set-aside for warranty repairs is 1% of each boat's price. It only grows, because the data has no repairs yet.
The bank loan was $150,000 at 8% a year. Paying it back is not a cost; only the interest is.
What the equipment is worth, the loan, the ERP fee and the warranty share are our estimates, with no source.

## Where did the cash go? (cash by month)

| | Year | Jan | Feb | Mar | Apr | May | Jun | Jul | Aug | Sep | Oct | Nov | Dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Cash at the start | 350,000 | 350,000 | 377,936 | 503,058 | 595,552 | 706,810 | 764,645 | 791,714 | 770,244 | 784,426 | 788,797 | 824,209 | 758,656 |
| From customers, deposits and online orders | 705,915 | 61,648 | 110,053 | 79,369 | 122,044 | 81,995 | 50,860 | 41,759 | 59,968 | 11,498 | 35,949 | 16,196 | 34,575 |
| From customers, invoices | 1,969,777 | 33,402 | 106,167 | 204,607 | 270,351 | 299,535 | 281,777 | 149,517 | 208,691 | 143,480 | 160,286 | 57,797 | 54,166 |
| To suppliers | (1,165,114) | 0 | 0 | (91,999) | (173,420) | (217,533) | (205,512) | (107,826) | (157,410) | (54,089) | (64,132) | (46,031) | (47,161) |
| People: pay, taxes and benefits | (819,894) | (42,473) | (66,226) | (70,881) | (76,879) | (78,284) | (73,991) | (72,119) | (70,103) | (68,825) | (68,139) | (65,977) | (65,999) |
| Rent, power, insurance | (238,892) | (20,198) | (19,457) | (20,003) | (19,952) | (19,725) | (20,584) | (19,653) | (19,915) | (19,902) | (19,903) | (19,616) | (19,985) |
| Parcel carrier | (2,608) | (105) | (96) | (192) | (236) | (271) | (332) | (332) | (236) | (158) | (140) | (175) | (332) |
| Sales tax to the states | (37,550) | 0 | (982) | (4,068) | (6,312) | (3,544) | (810) | (8,477) | (2,475) | (3,297) | (4,171) | (3,411) | (4) |
| ERP service (PSAP) | (24,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) | (2,000) |
| Bank loan: interest and paying it back | (28,055) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) | (2,338) |
| **Cash at the end** | **709,578** | **377,936** | **503,058** | **595,552** | **706,810** | **764,645** | **791,714** | **770,244** | **784,426** | **788,797** | **824,209** | **758,656** | **709,578** |
| Profit, to compare | 231,465 | (73,530) | 14,390 | 53,388 | 60,964 | 95,284 | 87,228 | 34,403 | 34,974 | 7,881 | (20,608) | (28,505) | (34,405) |

Whole dollars, so a column can be off by one or two. Oregon's business tax is not here because it is paid in April. No owner payment appears because none was made.

### From profit to cash

| | Amount |
|---|---:|
| Profit | 231,464.85 |
| Customers owe us: more than at the start | (74,967.72) |
| Parts to build with: less than at the start | 28,252.75 |
| Hulls, seats and kits: less than at the start | 14,028.99 |
| Unfinished boats: more than at the start | (8,799.94) |
| Finished boats and options: more than at the start | (8,390.58) |
| Goods to resell: less than at the start | 51,324.00 |
| Equipment, less its wear: less than at the start | 26,000.00 |
| Owed to suppliers: more than at the start | 56,687.12 |
| Received, supplier's invoice not in yet: more than at the start | 16,925.80 |
| Customer deposits on boats not delivered: less than at the start | (3,186.90) |
| Sales tax collected, not yet paid over: more than at the start | 955.40 |
| Payroll taxes and benefits owed: more than at the start | 24,995.56 |
| Oregon business tax, due in April: more than at the start | 3,855.76 |
| Warranty repairs we may have to do: more than at the start | 17,090.04 |
| Bank loan: less than at the start | (16,657.14) |
| **Cash grew by** | **359,577.99** |

## Every account (trial balance)

Plus is a debit, brackets a credit. The column adds up to zero.

| Account | Name in the data | Balance | Where it goes |
|---|---|---:|---|
| 110000 | Bank account | 709,577.99 | Cash in the bank |
| 121000 | Receivables domestic (reconciliation) | 74,967.72 | Customers owe us |
| 140000 | Inventory raw materials | 42,650.25 | Parts to build with |
| 141000 | Inventory hulls and seats | 101,997.43 | Hulls, seats and kits |
| 142000 | Inventory boats and options | 11,730.98 | Finished boats and options |
| 143000 | Inventory trading goods | 39,860.00 | Goods to resell |
| 144000 | Unfinished boats | 8,799.94 | Unfinished boats |
| 160000 | Equipment | 260,000.00 | Equipment, less its wear |
| 161000 | Equipment, worn off so far | (26,000.00) | Equipment, less its wear |
| 211000 | Payables domestic (reconciliation) | (56,687.12) | Owed to suppliers |
| 212000 | Customer deposits and prepayments | (54,513.90) | Customer deposits on boats not delivered |
| 213000 | Set aside for warranty repairs | (17,090.04) | Warranty repairs we may have to do |
| 219000 | GR/IR clearing | (16,925.80) | Received, supplier's invoice not in yet |
| 220000 | Sales tax payable | (955.40) | Sales tax collected, not yet paid over |
| 221000 | Payroll taxes and benefits owed | (24,995.56) | Payroll taxes and benefits owed |
| 222000 | Oregon business tax owed | (3,855.76) | Oregon business tax, due in April |
| 230000 | Bank loan | (133,342.86) | Bank loan |
| 300000 | What the owners put in | (250,000.00) | What the owners put in |
| 301000 | Profit kept from earlier years | (433,753.02) | Profit kept from earlier years |
| 400000 | Revenue product sales | (2,712,509.30) | Sales |
| 401000 | Shipping charged to customers | (2,831.00) | Shipping paid by customers |
| 500000 | Cost of goods sold | 1,685,252.97 | Cost of what we sold |
| 510000 | Consumption of parts (production) | 1,170,296.39 | Wages already counted in the boats |
| 520000 | Production output (inventory change) | (1,537,605.63) | Wages already counted in the boats |
| 530000 | Purchase price variance | 862.70 | Paid above or below the planned part price |
| 540000 | Production variance (settled runs) | 5,135.43 | Built above or below the planned cost |
| 545000 | Change in unfinished boats | (8,799.94) | Wages already counted in the boats |
| 610000 | Rent, power, insurance | 238,892.33 | Rent, power, insurance |
| 620000 | Pay for hours worked | 648,690.57 | Pay for hours worked |
| 621000 | Payroll taxes and required insurance | 82,946.23 | Payroll taxes and required insurance |
| 622000 | Health insurance | 72,600.00 | Health insurance |
| 623000 | Paid days off | 40,653.08 | Paid days off |
| 630000 | Parcel carrier | 2,607.50 | Parcel carrier |
| 640000 | Wear on equipment | 26,000.00 | Wear on equipment |
| 650000 | Interest on the loan | 11,398.02 | Interest on the bank loan |
| 660000 | Oregon Corporate Activity Tax | 3,855.76 | Oregon business tax |
| 670000 | Warranty repairs | 17,090.04 | Set aside for warranty repairs |
| 680000 | ERP service (PSAP) | 24,000.00 | ERP service (PSAP) |
| 940000 | Labor charged to production runs | 0.00 | Shop hours moved from Ergs to runs (always zero) |
| | **Together** | **0.00** | |

Statements and wording: Claude (Anthropic). Who found the facts behind them: `BOOKS_PLAN.md`, section 5.
