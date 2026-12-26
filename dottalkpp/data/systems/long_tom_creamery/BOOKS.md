# Long Tom Creamery: the books for 2025

Written by `scripts/ltc_books.py` from the entries; do not edit by hand. The company is made up. Its prices rest on published figures or are
guesses, and `scripts/ltc_company.py` says which. Not affiliated with or endorsed by SAP SE, or by any real creamery.

**To see the entries behind any line:** `python -I scripts/ltc_books.py --line "Sales"`, with the line's name. Dollars and cents. Brackets mean minus.

## What the books say

- **To the people who work here:** pay, payroll taxes and health insurance cost $892,847, 46 cents of each sales dollar. How an hour becomes pay: `PEOPLE.md`.
- **To the three farms:** their milk bills came to $450,266, 23 cents of each sales dollar.
- **To the owners:** the company lost $33,040 with $606,838 of theirs in it.
- **To whoever runs it:** 24,983 tubs were paid for and earned nothing. They cost $56,053, more than the whole loss. Waste decides whether this company lives.
- **To the bank:** cash went from $150,000 to $89,144, and was never under $87,509 at the end of a month.
- **Season:** 8 months lose money (Jan, Feb, Jun, Jul, Aug, Sep, Nov, Dec).

## Did we make money? (profit and loss)

| Line | Amount | Accounts |
|---|---:|---|
| Sales | 1,951,516.98 | 400000 |
| Cost of what we sold | (883,116.00) | 500000 |
| Paid above or below the planned price | (2,767.20) | 530000 |
| Built above or below the planned cost | (20,292.75) | 540000 |
| Pay for hours worked | (665,723.96) | 620000 |
| Paid days off | (47,859.60) | 623000 |
| Payroll taxes and required insurance | (86,863.82) | 621000 |
| Health insurance | (92,400.00) | 622000 |
| Wages already counted in the products | 168,187.95 | 510000, 520000, 545000 |
| Rent, power, insurance | (229,818.35) | 610000 |
| Wear on equipment | (60,000.00) | 640000 |
| ERP service (PSAP) | (3,600.00) | 680000 |
| Interest on the bank loan | (14,234.37) | 650000 |
| Business tax | (3,892.42) | 660000 |
| Milk and yogurt thrown out | (21,983.40) | 550000 |
| Credits for tubs that expired in a store | (20,193.39) | 410000 |
| **Profit** | **(33,040.33)** | |

**Why wages appear twice.** All pay is on the four lines for people. The hours spent on a vat are also part of what each tub costs, so they would count twice
when the tub is sold. 168,187.95 of labor went into vats, and that much is taken back out.

## What was wasted?

| What happened | Tubs | Of all we filled | Cost | Where it is in the books |
|---|---:|---:|---:|---|
| Lost in filling | 7,709 | 1.5% | 13,876.20 | in "Built above or below the planned cost" |
| Failed the lab's test | 8,290 | 1.6% | 14,922.00 | in "Milk and yogurt thrown out" |
| Too old to send | 3,923 | 0.8% | 7,061.40 | in "Milk and yogurt thrown out" |
| Expired in a store, credited | 5,061 | 1.0% | 20,193.39 | "Credits for tubs that expired in a store" |
| **Together** | **24,983** | **4.8%** | **56,052.99** | |

A tub we lose costs us what it took to make. A tub that expires in a store costs more: we had already sent it, and give back its price.
The first three lines are tubs at their planned cost. Some of that is wages, which are paid whether a tub is wasted or not.

## What do we own, and whose is it? (balance sheet)

| | 2025-01-01 | 2025-12-31 | Accounts |
|---|---:|---:|---|
| Cash in the bank | 150,000.00 | 89,143.71 | 110000 |
| Customers owe us | 0.00 | 143,999.10 | 121000 |
| Milk, culture and tubs | 40,638.00 | 29,886.48 | 140000 |
| Yogurt being made | 0.00 | 4,165.56 | 144000 |
| Yogurt | 16,200.00 | 29,624.40 | 142000 |
| Equipment, less its wear | 600,000.00 | 540,000.00 | 160000, 161000 |
| **We own** | **806,838.00** | **836,819.25** | |
| Owed to suppliers | 0.00 | 45,692.76 | 211000 |
| Received, supplier's invoice not in yet | 0.00 | 6,816.18 | 219000 |
| Payroll taxes and benefits owed | 0.00 | 29,197.77 | 221000 |
| Business tax, due next year | 0.00 | 3,892.42 | 222000 |
| Bank loan | 200,000.00 | 177,422.45 | 230000 |
| **We owe** | **200,000.00** | **263,021.58** | |
| What the owners put in | 300,000.00 | 300,000.00 | 300000 |
| Profit kept from earlier years | 306,838.00 | 306,838.00 | 301000 |
| Profit of the year | 0.00 | (33,040.33) | |
| **The owners' share** | **606,838.00** | **573,797.67** | |

What we own equals what we owe plus the owners' share, on both days.

**Not in these books yet:** money set aside on December 31 for tubs that stores will ask credit for in January.

## Where did the cash go? (cash by month)

| | Year | Jan | Feb | Mar | Apr | May | Jun | Jul | Aug | Sep | Oct | Nov | Dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Cash at the start | 150,000 | 150,000 | 89,090 | 94,225 | 114,071 | 107,790 | 108,740 | 107,738 | 87,509 | 96,658 | 88,155 | 97,094 | 90,870 |
| From customers, invoices | 1,787,324 | 19,176 | 139,482 | 180,049 | 162,305 | 165,924 | 160,845 | 152,897 | 141,246 | 161,244 | 176,075 | 157,824 | 170,257 |
| To suppliers | (714,301) | (9,535) | (38,393) | (65,286) | (71,837) | (67,697) | (66,017) | (74,444) | (35,238) | (72,416) | (68,382) | (69,384) | (75,674) |
| People: pay, taxes and benefits | (863,650) | (47,922) | (73,264) | (72,134) | (74,152) | (74,941) | (73,456) | (75,705) | (74,255) | (74,151) | (76,365) | (72,603) | (74,701) |
| Rent, power, insurance | (229,818) | (19,261) | (19,323) | (19,415) | (19,230) | (18,968) | (19,006) | (19,608) | (19,237) | (19,813) | (19,021) | (18,694) | (18,242) |
| ERP service (PSAP) | (3,600) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) |
| Bank loan: interest and paying it back | (36,812) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) |
| **Cash at the end** | **89,144** | **89,090** | **94,225** | **114,071** | **107,790** | **108,740** | **107,738** | **87,509** | **96,658** | **88,155** | **97,094** | **90,870** | **89,144** |
| Profit, to compare | (33,040) | (5,103) | (276) | 2,696 | 2,619 | 1,264 | (6,966) | (3,982) | (14,741) | (6,096) | 11,437 | (7,284) | (6,607) |

Whole dollars, so a column can be off by one or two. Oregon's business tax is not here because it is paid the next spring.

### From profit to cash

| | Amount |
|---|---:|
| Profit | (33,040.33) |
| Customers owe us: more than at the start | (143,999.10) |
| Milk, culture and tubs: less than at the start | 10,751.52 |
| Yogurt being made: more than at the start | (4,165.56) |
| Yogurt: more than at the start | (13,424.40) |
| Equipment, less its wear: less than at the start | 60,000.00 |
| Owed to suppliers: more than at the start | 45,692.76 |
| Received, supplier's invoice not in yet: more than at the start | 6,816.18 |
| Payroll taxes and benefits owed: more than at the start | 29,197.77 |
| Business tax, due next year: more than at the start | 3,892.42 |
| Bank loan: less than at the start | (22,577.55) |
| **Cash grew by** | **(60,856.29)** |

## Every account (trial balance)

Plus is a debit, brackets a credit. The column adds up to zero.

| Account | Name in the data | Balance | Where it goes |
|---|---|---:|---|
| 110000 | Bank account | 89,143.71 | Cash in the bank |
| 121000 | Customers owe us | 143,999.10 | Customers owe us |
| 140000 | Milk, culture and tubs | 29,886.48 | Milk, culture and tubs |
| 141000 | Parts we made ourselves | 0.00 | Parts we made ourselves |
| 142000 | Yogurt | 29,624.40 | Yogurt |
| 143000 | Goods to resell | 0.00 | Goods to resell |
| 144000 | Yogurt being made | 4,165.56 | Yogurt being made |
| 160000 | Equipment | 600,000.00 | Equipment, less its wear |
| 161000 | Equipment, worn off so far | (60,000.00) | Equipment, less its wear |
| 211000 | Owed to suppliers | (45,692.76) | Owed to suppliers |
| 212000 | Customer deposits on orders not delivered | 0.00 | Customer deposits on orders not delivered |
| 213000 | Warranty repairs we may have to do | 0.00 | Warranty repairs we may have to do |
| 219000 | Received, supplier's bill not in yet | (6,816.18) | Received, supplier's invoice not in yet |
| 220000 | Sales tax owed to the states | 0.00 | Sales tax collected, not yet paid over |
| 221000 | Payroll taxes and benefits owed | (29,197.77) | Payroll taxes and benefits owed |
| 222000 | Oregon business tax owed | (3,892.42) | Business tax, due next year |
| 230000 | Bank loan | (177,422.45) | Bank loan |
| 300000 | What the owners put in | (300,000.00) | What the owners put in |
| 301000 | Profit kept from earlier years | (306,838.00) | Profit kept from earlier years |
| 400000 | Sales | (1,951,516.98) | Sales |
| 401000 | Shipping paid by customers | 0.00 | Shipping paid by customers |
| 410000 | Credits for goods gone bad at a customer | 20,193.39 | Credits for tubs that expired in a store |
| 500000 | Cost of what we sold | 883,116.00 | Cost of what we sold |
| 510000 | Parts used in builds | 774,794.16 | Wages already counted in the products |
| 520000 | Builds put on the shelf | (938,816.55) | Wages already counted in the products |
| 530000 | Paid above or below the planned part price | 2,767.20 | Paid above or below the planned price |
| 540000 | Made above or below the planned cost | 20,292.75 | Built above or below the planned cost |
| 545000 | Change in yogurt being made | (4,165.56) | Wages already counted in the products |
| 550000 | Milk and yogurt thrown out | 21,983.40 | Milk and yogurt thrown out |
| 610000 | Rent, power, insurance | 229,818.35 | Rent, power, insurance |
| 620000 | Pay for hours worked | 665,723.96 | Pay for hours worked |
| 621000 | Payroll taxes and required insurance | 86,863.82 | Payroll taxes and required insurance |
| 622000 | Health insurance | 92,400.00 | Health insurance |
| 623000 | Paid days off | 47,859.60 | Paid days off |
| 630000 | Parcel carrier | 0.00 | Parcel carrier |
| 640000 | Wear on equipment | 60,000.00 | Wear on equipment |
| 650000 | Interest on the loan | 14,234.37 | Interest on the bank loan |
| 660000 | Oregon business tax | 3,892.42 | Business tax |
| 670000 | Set aside for warranty repairs | 0.00 | Set aside for warranty repairs |
| 680000 | ERP service (PSAP) | 3,600.00 | ERP service (PSAP) |
| 940000 | Shop hours moved from Ergs to runs | 0.00 | Shop hours moved from Ergs to runs (always zero) |
| | **Together** | **0.00** | |

Statements and wording: Claude (Anthropic).
