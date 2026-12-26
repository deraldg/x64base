# Long Tom Creamery: the books for 2025

Written by `scripts/ltc_books.py` from the entries; do not edit by hand. The company is made up. Its prices rest on published figures or are
guesses, and `scripts/ltc_company.py` says which. Not affiliated with or endorsed by SAP SE, or by any real creamery.

**To see the entries behind any line:** `python -I scripts/ltc_books.py --line "Sales"`, with the line's name. Dollars and cents. Brackets mean minus.

## What the books say

- **To the people who work here:** pay, payroll taxes and health insurance cost $893,257, 43 cents of each sales dollar. How an hour becomes pay: `PEOPLE.md`.
- **To the three farms:** their milk bills came to $451,213, 22 cents of each sales dollar.
- **To the owners:** the company earned $8,403 with $725,374 of theirs in it.
- **To whoever runs it:** what we made and wasted cost $40,173.
- **To the bank:** cash went from $150,000 to $149,489, and was never under $87,570 at the end of a month.
- **Season:** 6 months lose money (Jan, Mar, Apr, Jun, Jul, Nov).

## Did we make money? (profit and loss)

| Line | Amount | Accounts |
|---|---:|---|
| Sales | 2,090,069.46 | 400000 |
| Cost of what we sold | (1,005,764.46) | 500000 |
| Paid above or below the planned price | (3,547.50) | 530000 |
| Built above or below the planned cost | (17,313.61) | 540000 |
| Pay for hours worked | (666,085.48) | 620000 |
| Paid days off | (47,859.60) | 623000 |
| Payroll taxes and required insurance | (86,912.29) | 621000 |
| Health insurance | (92,400.00) | 622000 |
| Wages already counted in the products | 188,696.30 | 510000, 520000, 545000 |
| Rent, power, insurance | (231,956.75) | 610000 |
| Wear on equipment | (71,000.00) | 640000 |
| ERP service (PSAP) | (3,600.00) | 680000 |
| Interest on the bank loan | (14,234.37) | 650000 |
| Business tax | (4,456.90) | 660000 |
| Milk, yogurt and cheese thrown out | (3,593.34) | 550000 |
| Credits for tubs that expired in a store | (21,638.79) | 410000 |
| **Profit** | **8,402.67** | |

**Why wages appear twice.** All pay is on the four lines for people. The hours spent on a vat are also part of what each tub costs, so they would count twice
when the tub is sold. 188,696.30 of labor went into vats, and that much is taken back out.

## What was wasted?

| What happened | Plain | Honey | Berry cup | Strained | Cheese | Cost | Where it is in the books |
|---|---:|---:|---:|---:|---:|---:|---|
| Lost in the making | 4,431 | 1,119 | 4,223 | 212 | 47 | 14,948.25 | in "Built above or below the planned cost" |
| Failed the lab's test | 0 | 1,489 | 0 | 0 | 0 | 3,573.60 | in "Milk, yogurt and cheese thrown out" |
| Too old to send | 0 | 5 | 0 | 0 | 0 | 12.00 | in "Milk, yogurt and cheese thrown out" |
| Expired in a store, credited | 3,238 | 771 | 2,979 | 157 | 0 | 21,638.79 | "Credits for tubs that expired in a store" |
| **Together** | **7,669** | **3,384** | **7,202** | **369** | **47** | **40,172.64** | |
| Of all we filled | 2.5% | 4.5% | 2.5% | 2.4% | 1.2% | | |

Tubs of 32 ounces, cups of 6, and wheels of 2 pounds. A tub we lose costs us what it took to make. A tub that expires in a store costs more: we had already sent it, and give back its price.
The first three lines are tubs at their planned cost. Some of that is wages, which are paid whether a tub is wasted or not.

## What pays the rent?

| | Made | Sales | Cost of what was sold | Wasted | Left for pay, rent and the rest | Left from each sales dollar |
|---|---:|---:|---:|---:|---:|---:|
| Plain | 305,200 | $1,201,501 | $544,514 | $20,895 | $636,091 | 53 cents |
| Honey | 75,000 | $339,143 | $174,413 | $9,887 | $154,843 | 46 cents |
| Berry cup | 284,000 | $390,911 | $170,955 | $6,747 | $213,209 | 55 cents |
| Strained | 15,600 | $90,811 | $80,119 | $2,037 | $8,654 | 10 cents |
| Cheese | 3,888 | $66,074 | $34,133 | $606 | $31,335 | 47 cents |

The cost is milk, packing and the hours on the vat, as planned.
Honey is wasted most, 4.5% of what was filled, against 2.4% for strained. A whole vat is made at once, however few the stores want, and it must leave us within 14 days.
Cheese is made only from milk the yogurt does not need, and may be sold after 90 days. On December 31 there were 1,195 wheels on the shelves, $15,416 spent and not earned back yet.

## What does whey cost?

A vat of cheese costs $1,884 in milk, packing and hours, and gives 144 wheels and 2,664 pounds of whey. How much of that did the whey cost? Nobody can measure it. Somebody has to decide, and here are three ways:

| The whey carries | Of the vat's cost | So a wheel costs | The cheese | The whey | The vat |
|---|---:|---:|---|---|---|
| What it brings in (ours) | $27 | $12.90 | earns $1,771 | comes out even | earns $1,771 |
| Nothing, it is only left over | $0 | $13.09 | earns $1,745 | earns $27 | earns $1,771 |
| By weight: a pound is a pound | $1,700 | $1.28 | earns $3,445 | loses $1,674 | earns $1,771 |

The last column never changes. By weight the whey looks like a disaster and the cheese like a gold mine, and it is the same vat. We use the first way, which is usual for something small that comes out beside the main thing.
All the whey of the year, from cheese and strained yogurt, brought in $1,630.

## What do we own, and whose is it? (balance sheet)

| | 2025-01-01 | 2025-12-31 | Accounts |
|---|---:|---:|---|
| Cash in the bank | 150,000.00 | 149,488.55 | 110000 |
| Customers owe us | 0.00 | 152,793.10 | 121000 |
| Milk, culture and tubs | 47,443.00 | 39,214.22 | 140000 |
| Yogurt and cheese being made | 0.00 | 3,517.22 | 144000 |
| Yogurt, cheese and whey | 17,931.00 | 29,311.43 | 142000 |
| Equipment, less its wear | 710,000.00 | 639,000.00 | 160000, 161000 |
| **We own** | **925,374.00** | **1,013,324.52** | |
| Owed to suppliers | 0.00 | 62,305.06 | 211000 |
| Received, supplier's invoice not in yet | 0.00 | 6,164.46 | 219000 |
| Payroll taxes and benefits owed | 0.00 | 29,198.98 | 221000 |
| Business tax, due next year | 0.00 | 4,456.90 | 222000 |
| Bank loan | 200,000.00 | 177,422.45 | 230000 |
| **We owe** | **200,000.00** | **279,547.85** | |
| What the owners put in | 300,000.00 | 300,000.00 | 300000 |
| Profit kept from earlier years | 425,374.00 | 425,374.00 | 301000 |
| Profit of the year | 0.00 | 8,402.67 | |
| **The owners' share** | **725,374.00** | **733,776.67** | |

What we own equals what we owe plus the owners' share, on both days.

**Not in these books yet:** money set aside on December 31 for tubs that stores will ask credit for in January.

## Where did the cash go? (cash by month)

| | Year | Jan | Feb | Mar | Apr | May | Jun | Jul | Aug | Sep | Oct | Nov | Dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Cash at the start | 150,000 | 150,000 | 87,570 | 101,205 | 110,439 | 110,066 | 103,385 | 100,095 | 93,049 | 109,633 | 113,325 | 126,544 | 131,645 |
| From customers, invoices | 1,915,638 | 21,234 | 144,554 | 183,584 | 167,908 | 172,615 | 169,912 | 166,629 | 164,840 | 176,249 | 185,847 | 174,970 | 187,295 |
| To suppliers | (779,722) | (13,092) | (34,452) | (79,173) | (71,291) | (82,054) | (77,545) | (73,686) | (51,132) | (75,397) | (74,186) | (74,899) | (72,814) |
| People: pay, taxes and benefits | (864,058) | (47,896) | (73,348) | (72,187) | (74,152) | (74,941) | (73,456) | (75,906) | (74,353) | (74,151) | (76,365) | (72,603) | (74,701) |
| Rent, power, insurance | (231,957) | (19,308) | (19,752) | (19,622) | (19,471) | (18,932) | (18,834) | (20,715) | (19,405) | (19,640) | (18,709) | (18,999) | (18,570) |
| ERP service (PSAP) | (3,600) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) | (300) |
| Bank loan: interest and paying it back | (36,812) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) | (3,068) |
| **Cash at the end** | **149,489** | **87,570** | **101,205** | **110,439** | **110,066** | **103,385** | **100,095** | **93,049** | **109,633** | **113,325** | **126,544** | **131,645** | **149,489** |
| Profit, to compare | 8,403 | (4,525) | 3,129 | (215) | (4,319) | 381 | (636) | (4,258) | 2,113 | 9,705 | 16,365 | (9,721) | 385 |

Whole dollars, so a column can be off by one or two. Oregon's business tax is not here because it is paid the next spring.

### From profit to cash

| | Amount |
|---|---:|
| Profit | 8,402.67 |
| Customers owe us: more than at the start | (152,793.10) |
| Milk, culture and tubs: less than at the start | 8,228.78 |
| Yogurt and cheese being made: more than at the start | (3,517.22) |
| Yogurt, cheese and whey: more than at the start | (11,380.43) |
| Equipment, less its wear: less than at the start | 71,000.00 |
| Owed to suppliers: more than at the start | 62,305.06 |
| Received, supplier's invoice not in yet: more than at the start | 6,164.46 |
| Payroll taxes and benefits owed: more than at the start | 29,198.98 |
| Business tax, due next year: more than at the start | 4,456.90 |
| Bank loan: less than at the start | (22,577.55) |
| **Cash grew by** | **(511.45)** |

## Every account (trial balance)

Plus is a debit, brackets a credit. The column adds up to zero.

| Account | Name in the data | Balance | Where it goes |
|---|---|---:|---|
| 110000 | Bank account | 149,488.55 | Cash in the bank |
| 121000 | Customers owe us | 152,793.10 | Customers owe us |
| 140000 | Milk, culture and tubs | 39,214.22 | Milk, culture and tubs |
| 141000 | Parts we made ourselves | 0.00 | Parts we made ourselves |
| 142000 | Yogurt, cheese and whey | 29,311.43 | Yogurt, cheese and whey |
| 143000 | Goods to resell | 0.00 | Goods to resell |
| 144000 | Yogurt and cheese being made | 3,517.22 | Yogurt and cheese being made |
| 160000 | Equipment | 710,000.00 | Equipment, less its wear |
| 161000 | Equipment, worn off so far | (71,000.00) | Equipment, less its wear |
| 211000 | Owed to suppliers | (62,305.06) | Owed to suppliers |
| 212000 | Customer deposits on orders not delivered | 0.00 | Customer deposits on orders not delivered |
| 213000 | Warranty repairs we may have to do | 0.00 | Warranty repairs we may have to do |
| 219000 | Received, supplier's bill not in yet | (6,164.46) | Received, supplier's invoice not in yet |
| 220000 | Sales tax owed to the states | 0.00 | Sales tax collected, not yet paid over |
| 221000 | Payroll taxes and benefits owed | (29,198.98) | Payroll taxes and benefits owed |
| 222000 | Oregon business tax owed | (4,456.90) | Business tax, due next year |
| 230000 | Bank loan | (177,422.45) | Bank loan |
| 300000 | What the owners put in | (300,000.00) | What the owners put in |
| 301000 | Profit kept from earlier years | (425,374.00) | Profit kept from earlier years |
| 400000 | Sales | (2,090,069.46) | Sales |
| 401000 | Shipping paid by customers | 0.00 | Shipping paid by customers |
| 410000 | Credits for goods gone bad at a customer | 21,638.79 | Credits for tubs that expired in a store |
| 500000 | Cost of what we sold | 1,005,764.46 | Cost of what we sold |
| 510000 | Parts used in builds | 852,872.76 | Wages already counted in the products |
| 520000 | Builds put on the shelf | (1,038,051.84) | Wages already counted in the products |
| 530000 | Paid above or below the planned part price | 3,547.50 | Paid above or below the planned price |
| 540000 | Made above or below the planned cost | 17,313.61 | Built above or below the planned cost |
| 545000 | Change in yogurt and cheese being made | (3,517.22) | Wages already counted in the products |
| 550000 | Milk, yogurt and cheese thrown out | 3,593.34 | Milk, yogurt and cheese thrown out |
| 610000 | Rent, power, insurance | 231,956.75 | Rent, power, insurance |
| 620000 | Pay for hours worked | 666,085.48 | Pay for hours worked |
| 621000 | Payroll taxes and required insurance | 86,912.29 | Payroll taxes and required insurance |
| 622000 | Health insurance | 92,400.00 | Health insurance |
| 623000 | Paid days off | 47,859.60 | Paid days off |
| 630000 | Parcel carrier | 0.00 | Parcel carrier |
| 640000 | Wear on equipment | 71,000.00 | Wear on equipment |
| 650000 | Interest on the loan | 14,234.37 | Interest on the bank loan |
| 660000 | Oregon business tax | 4,456.90 | Business tax |
| 670000 | Set aside for warranty repairs | 0.00 | Set aside for warranty repairs |
| 680000 | ERP service (PSAP) | 3,600.00 | ERP service (PSAP) |
| 940000 | Shop hours moved from Ergs to runs | 0.00 | Shop hours moved from Ergs to runs (always zero) |
| | **Together** | **0.00** | |

Statements and wording: Claude (Anthropic).
