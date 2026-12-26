# Long Tom Creamery: people and pay, 2025

Written by `scripts/ltc_payslip.py page`; do not edit by hand. The company and **everyone in it are made up**, and none is based on a real person.
Rates of pay are guesses held against published wages for Eugene. The tax rates are the real ones for 2025, simplified. **This is not tax advice.**
Not affiliated with or endorsed by SAP SE, or by any real creamery.

## What the year says

- **14 people work here, and cost $893,257.** $713,945 of it is their pay. The rest is taxes and insurance the company pays on top.
- **They took home $551,496**, 77 cents of each dollar of pay. The rest was held back for their own taxes.
- **Extra hours: 21.** Sick days: 51.

## Who works here

| | Name | Job | Reports to | Trained for |
|---|---|---|---|---|
| P01 | Clara Belle Hazelwood | Owner and general manager | - | - |
| P02 | Casper Lindqvist | Bookkeeper | Owner and general manager | - |
| P03 | Renata Oakes | Milk and supplies buyer | Owner and general manager | - |
| P04 | Tobias Fenn | Delivery lead | Owner and general manager | - |
| P05 | Ingrid Vale | Quality manager | Owner and general manager | CHECK |
| P06 | Marcus Tull | Lead yogurt maker | Owner and general manager | MAKE, FILL, CHECK |
| P07 | Delia Rourke | Yogurt maker | Lead yogurt maker | MAKE, FILL |
| P08 | Hollis Brandt | Yogurt maker | Lead yogurt maker | MAKE, PACK, CHECK |
| P09 | Priya Sandoval | Filling lead | Owner and general manager | FILL, PACK, CHECK |
| P10 | Jonah Whitlock | Filler | Filling lead | FILL, PACK |
| P11 | Mavis Teller | Packer | Filling lead | FILL, PACK |
| P12 | Anton Greaves | Packer and cleaner | Filling lead | PACK |
| P13 | Lucia Penrose | Driver | Delivery lead | - |
| P14 | Wendell Askew | Driver | Delivery lead | - |

The table shows no pay. That is on purpose: pay is in its own tables, `PAYRATES` and `PAYLINES`, and a slip is for the person it belongs to, the bookkeeper and the
general manager. A boss does not see it. Nobody checks a vat they made.

## From an hour to the books

1. A step of a vat is done. `RUN_STEPS` has the minutes, and `RUN_CREW` says who did it.
2. Each day has a time card (`TIMECARDS`): work, extra hours, holiday, vacation or sick time.
3. Twice a month a pay run (`PAYRUNS`) turns cards and rates into pay slips (`PAYLINES`), and into one entry in the books.
4. Taxes and insurance are owed until the 15th of the next month.

## A pay slip

Shown with the permission of a made-up person:

```
Jonah Whitlock, Filler
2025-07-01 to 2025-07-15, paid 2025-07-15

  Holiday                                      8.00 h      164.00
  Vacation                                    40.00 h      820.00
  Hours worked                                40.00 h      820.00
  Pay before taxes                                       1,804.00

  Federal income tax                                      -174.54
  Oregon income tax                                       -119.31
  Social Security                                         -111.85
  Medicare                                                 -26.16
  Oregon statewide transit tax                              -1.80
  Paid Leave Oregon                                        -10.82
  Workers' Benefit Fund, half                               -0.40
  Money to the bank                                      1,359.12

  What the company pays on top:
  Social Security, company's half                          111.85
  Medicare, company's half                                  26.16
  Oregon unemployment tax, new employer                     43.30
  Workers' Benefit Fund, half                                0.40
  Injury insurance, plant and trucks                        54.12
  Health insurance                                         275.00
  What this person costs in all                          2,314.83
```

Where each tax rate comes from: `PAYRULES.SOURCE`. The rates are the same as Oregon Rain Forest's, whose `PEOPLE.md` explains them.

People, pages and wording: Claude (Anthropic).
