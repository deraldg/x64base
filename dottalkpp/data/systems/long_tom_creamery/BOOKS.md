# Long Tom Creamery: the books for 2025

Written by `scripts/ltc_books.py` from the entries; do not edit by hand. The company is made up. Its prices rest on published figures or are
guesses, and `scripts/ltc_company.py` says which. Not affiliated with or endorsed by SAP SE, or by any real creamery.

**To see the entries behind any line:** `python -I scripts/ltc_books.py --line "Sales"`, with the line's name. Dollars and cents. Brackets mean minus.

## What the books say

- **To the people who work here:** pay, payroll taxes and health insurance cost $893,203, 43 cents of each sales dollar. How an hour becomes pay: `PEOPLE.md`.
- **To the three farms:** their milk bills came to $448,946, 22 cents of each sales dollar.
- **To the owners:** the company lost $12,441 with $675,965 of theirs in it.
- **To whoever runs it:** yogurt that was paid for and earned nothing cost $72,184, more than the whole loss. Waste decides whether this company lives.
- **To the bank:** cash went from $150,000 to $123,565, and was never under $92,265 at the end of a month.
- **Season:** 6 months lose money (Jun, Jul, Aug, Sep, Nov, Dec).

## Did we make money? (profit and loss)

| Line | Amount | Accounts |
|---|---:|---|
| Sales | 2,086,646.58 | 400000 |
| Cost of what we sold | (999,542.34) | 500000 |
| Paid above or below the planned price | (3,765.10) | 530000 |
| Built above or below the planned cost | (18,444.74) | 540000 |
| Pay for hours worked | (666,037.29) | 620000 |
| Paid days off | (47,859.60) | 623000 |
| Payroll taxes and required insurance | (86,906.27) | 621000 |
| Health insurance | (92,400.00) | 622000 |
| Wages already counted in the products | 190,054.05 | 510000, 520000, 545000 |
| Rent, power, insurance | (230,161.93) | 610000 |
| Wear on equipment | (65,500.00) | 640000 |
| ERP service (PSAP) | (3,600.00) | 680000 |
| Interest on the bank loan | (14,234.37) | 650000 |
| Business tax | (4,449.80) | 660000 |
| Milk and yogurt thrown out | (33,269.91) | 550000 |
| Credits for tubs that expired in a store | (22,970.06) | 410000 |
| **Profit** | **(12,440.78)** | |

**Why wages appear twice.** All pay is on the four lines for people. The hours spent on a vat are also part of what each tub costs, so they would count twice
when the tub is sold. 190,054.05 of labor went into vats, and that much is taken back out.

## What was wasted?

| What happened | Plain | Honey | Berry cup | Strained | Cost | Where it is in the books |
|---|---:|---:|---:|---:|---:|---|
| Lost in filling | 4,902 | 1,242 | 4,522 | 262 | 15,943.56 | in "Built above or below the planned cost" |
| Failed the lab's test | 1,377 | 0 | 3,973 | 293 | 6,446.24 | in "Milk and yogurt thrown out" |
| Too old to send | 869 | 5,521 | 10,201 | 1,098 | 26,823.67 | in "Milk and yogurt thrown out" |
| Expired in a store, credited | 3,330 | 874 | 3,119 | 205 | 22,970.06 | "Credits for tubs that expired in a store" |
| **Together** | **10,478** | **7,637** | **21,815** | **1,858** | **72,183.53** | |
| Of all we filled | 3.2% | 9.3% | 7.1% | 10.9% | | |

Tubs of 32 ounces, and cups of 6. A tub we lose costs us what it took to make. A tub that expires in a store costs more: we had already sent it, and give back its price.
The first three lines are tubs at their planned cost. Some of that is wages, which are paid whether a tub is wasted or not.

## Which yogurt pays the rent?

| | Filled | Sales | Cost of what was sold | Wasted | Left for pay, rent and the rest | Left from each sales dollar |
|---|---:|---:|---:|---:|---:|---:|
| Plain | 324,800 | $1,249,500 | $565,715 | $26,153 | $657,633 | 53 cents |
| Honey | 82,500 | $350,737 | $180,101 | $20,330 | $150,306 | 43 cents |
| Berry cup | 308,000 | $395,884 | $173,001 | $15,771 | $207,112 | 52 cents |
| Strained | 17,100 | $90,526 | $80,726 | $9,929 | loses $129 | 0 cents |

The cost is milk, packing and the hours on the vat, as planned.
Strained is wasted most, 10.9% of what was filled, against 3.2% for plain. A whole vat is made at once, however few the stores want, and it must leave us within 14 days.

## What do we own, and whose is it? (balance sheet)

| | 2025-01-01 | 2025-12-31 | Accounts |
|---|---:|---:|---|
| Cash in the bank | 150,000.00 | 123,565.10 | 110000 |
| Customers owe us | 0.00 | 161,453.94 | 121000 |
| Milk, culture and tubs | 53,015.80 | 38,276.08 | 140000 |
| Yogurt being made | 0.00 | 4,353.87 | 144000 |
| Yogurt | 17,949.00 | 29,830.19 | 142000 |
| Equipment, less its wear | 655,000.00 | 589,500.00 | 160000, 161000 |
| **We own** | **875,964.80** | **946,979.18** | |
| Owed to suppliers | 0.00 | 65,993.38 | 211000 |
| Received, supplier's invoice not in yet | 0.00 | 6,390.30 | 219000 |
| Payroll taxes and benefits owed | 0.00 | 29,199.23 | 221000 |
| Business tax, due next year | 0.00 | 4,449.80 | 222000 |
| Bank loan | 200,000.00 | 177,422.45 | 230000 |
| **We owe** | **200,000.00** | **283,455.16** | |
| What the owners put in | 300,000.00 | 300,000.00 | 300000 |
| Profit kept from earlier years | 375,964.80 | 375,964.80 | 301000 |
| Profit of the year | 0.00 | (12,440.78) | |
| **The owners' share** | **675,964.80** | **663,524.02** | |

What we own equals what we owe plus the owners' share, on both days.

**Not in these books yet:** money set aside on December 31 for tubs that stores will ask credit for in January.

## Where did the cash go? (cash by month)

| | Year | Jan | Feb | Mar | Apr | May | Jun | Jul | Aug | Sep | Oct | Nov | Dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Cash at the start | 150,000 | 150,000 | 92,265 | 109,488 | 120,191 | 122,676 | 129,530 | 124,265 | 131,853 | 112,666 | 121,883 | 109,414 | 115,898 |
| From customers, invoices | 1,902,223 | 23,934 | 150,747 | 179,218 | 178,758 | 178,428 | 170,990 | 164,708 | 157,496 | 174,233 | 178,263 | 161,354 | 184,094 |
| To suppliers | (794,080) | (11,556) | (38,125) | (73,626) | (80,102) | (73,690) | (80,244) | (59,298) | (79,335) | (68,153) | (91,640) | (59,542) | (78,768) |
| People: pay, taxes and benefits | (864,004) | (47,870) | (73,205) | (72,191) | (74,192) | (74,941) | (73,456) | (75,950) | (74,378) | (74,151) | (76,365) | (72,603) | (74,701) |
| Rent, power, insurance | (230,162) | (18,875) | (18,826) | (19,330) | (18,612) | (19,575) | (19,188) | (18,504) | (19,602) | (19,345) | (19,359) | (19,357) | (19,590) |
| ERP service (PSAP) | (3,600) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) |
| Bank loan: interest and paying it back | (36,812) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) |
| **Cash at the end** | **123,565** | **92,265** | **109,488** | **120,191** | **122,676** | **129,530** | **124,265** | **131,853** | **112,666** | **121,883** | **109,414** | **115,898** | **123,565** |
| Profit, to compare | (12,441) | 3,848 | 1,625 | 431 | 4,571 | 5,828 | (5,861) | (1,374) | (12,049) | (3,967) | 8,682 | (11,220) | (2,955) |

Whole dollars, so a column can be off by one or two. Oregon's business tax is not here because it is paid the next spring.

### From profit to cash

| | Amount |
|---|---:|
| Profit | (12,440.78) |
| Customers owe us: more than at the start | (161,453.94) |
| Milk, culture and tubs: less than at the start | 14,739.72 |
| Yogurt being made: more than at the start | (4,353.87) |
| Yogurt: more than at the start | (11,881.19) |
| Equipment, less its wear: less than at the start | 65,500.00 |
| Owed to suppliers: more than at the start | 65,993.38 |
| Received, supplier's invoice not in yet: more than at the start | 6,390.30 |
| Payroll taxes and benefits owed: more than at the start | 29,199.23 |
| Business tax, due next year: more than at the start | 4,449.80 |
| Bank loan: less than at the start | (22,577.55) |
| **Cash grew by** | **(26,434.90)** |

## Every account (trial balance)

Plus is a debit, brackets a credit. The column adds up to zero.

| Account | Name in the data | Balance | Where it goes |
|---|---|---:|---|
| 110000 | Bank account | 123,565.10 | Cash in the bank |
| 121000 | Customers owe us | 161,453.94 | Customers owe us |
| 140000 | Milk, culture and tubs | 38,276.08 | Milk, culture and tubs |
| 141000 | Parts we made ourselves | 0.00 | Parts we made ourselves |
| 142000 | Yogurt | 29,830.19 | Yogurt |
| 143000 | Goods to resell | 0.00 | Goods to resell |
| 144000 | Yogurt being made | 4,353.87 | Yogurt being made |
| 160000 | Equipment | 655,000.00 | Equipment, less its wear |
| 161000 | Equipment, worn off so far | (65,500.00) | Equipment, less its wear |
| 211000 | Owed to suppliers | (65,993.38) | Owed to suppliers |
| 212000 | Customer deposits on orders not delivered | 0.00 | Customer deposits on orders not delivered |
| 213000 | Warranty repairs we may have to do | 0.00 | Warranty repairs we may have to do |
| 219000 | Received, supplier's bill not in yet | (6,390.30) | Received, supplier's invoice not in yet |
| 220000 | Sales tax owed to the states | 0.00 | Sales tax collected, not yet paid over |
| 221000 | Payroll taxes and benefits owed | (29,199.23) | Payroll taxes and benefits owed |
| 222000 | Oregon business tax owed | (4,449.80) | Business tax, due next year |
| 230000 | Bank loan | (177,422.45) | Bank loan |
| 300000 | What the owners put in | (300,000.00) | What the owners put in |
| 301000 | Profit kept from earlier years | (375,964.80) | Profit kept from earlier years |
| 400000 | Sales | (2,086,646.58) | Sales |
| 401000 | Shipping paid by customers | 0.00 | Shipping paid by customers |
| 410000 | Credits for goods gone bad at a customer | 22,970.06 | Credits for tubs that expired in a store |
| 500000 | Cost of what we sold | 999,542.34 | Cost of what we sold |
| 510000 | Parts used in builds | 877,438.00 | Wages already counted in the products |
| 520000 | Builds put on the shelf | (1,063,138.18) | Wages already counted in the products |
| 530000 | Paid above or below the planned part price | 3,765.10 | Paid above or below the planned price |
| 540000 | Made above or below the planned cost | 18,444.74 | Built above or below the planned cost |
| 545000 | Change in yogurt being made | (4,353.87) | Wages already counted in the products |
| 550000 | Milk and yogurt thrown out | 33,269.91 | Milk and yogurt thrown out |
| 610000 | Rent, power, insurance | 230,161.93 | Rent, power, insurance |
| 620000 | Pay for hours worked | 666,037.29 | Pay for hours worked |
| 621000 | Payroll taxes and required insurance | 86,906.27 | Payroll taxes and required insurance |
| 622000 | Health insurance | 92,400.00 | Health insurance |
| 623000 | Paid days off | 47,859.60 | Paid days off |
| 630000 | Parcel carrier | 0.00 | Parcel carrier |
| 640000 | Wear on equipment | 65,500.00 | Wear on equipment |
| 650000 | Interest on the loan | 14,234.37 | Interest on the bank loan |
| 660000 | Oregon business tax | 4,449.80 | Business tax |
| 670000 | Set aside for warranty repairs | 0.00 | Set aside for warranty repairs |
| 680000 | ERP service (PSAP) | 3,600.00 | ERP service (PSAP) |
| 940000 | Shop hours moved from Ergs to runs | 0.00 | Shop hours moved from Ergs to runs (always zero) |
| | **Together** | **0.00** | |

Statements and wording: Claude (Anthropic).
