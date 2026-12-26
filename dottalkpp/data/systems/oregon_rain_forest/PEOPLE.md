# Oregon Rain Forest LLC: people and pay, 2025

Written by `scripts/orf_payslip.py page`; do not edit by hand. Status: review-needed.

The company and **everyone in it are made up**, and every rate of pay is an estimate. The tax rates are the real ones
for 2025, simplified for teaching. **This is not tax advice.** Not affiliated with or endorsed by SAP SE.

## What the year says

- **21 people work here**, 18 all year and 3 for the busy season. The plan's four other office and shop people come with the last three boats.
- **People cost $1,273,570.** $1,030,237 of it is their pay. The rest is taxes and insurance the company pays on top.
- **Of their pay, people took home $787,993**, 76 cents of each dollar. The rest was held back for their own taxes.
- **An hour of building really costs $42.22, not $35.** The builders spent 14,353 hours on runs. They were here for 18,194
  and had 1,096 paid hours off. Cleaning, waiting and learning are paid too, but no boat is charged for them.
- **Extra hours: 274**, 216 of them in Medford. The most were in October: 73 hours, when 7 of the builders had vacation.

## Who works here

| | Name | Job | Where | Reports to | Trained for |
|---|---|---|---|---|---|
| P01 | Maren Quillfen | General manager | Bend | - | - |
| P02 | Tobias Dunlark | Controller | Bend | General manager | - |
| P03 | Odessa Fernlow | Sales manager | Bend | General manager | - |
| P04 | Ruben Marrowby | Planner | Bend | General manager | - |
| P05 | Lena Hasprill | Warehouse lead, Medford | Medford | Planner | - |
| P06 | Idris Colvane | Warehouse lead, Portland | Portland | Planner | CHECK |
| P07 | Greta Stonwick | Welding lead, Medford | Medford | General manager | WELD, CUT, CHECK |
| P08 | Anselm Brightmoor | Assembly lead, Medford | Medford | General manager | FIT, COAT, SEAT, CHECK |
| P09 | Noor Tamsett | Cutter and seat maker | Medford | Welding lead, Medford | CUT, SEAT, COAT, FIT, WELD, CHECK |
| P10 | Halden Wrenfield | Welding lead, Portland | Portland | General manager | WELD, CUT, TEST, CHECK |
| P11 | Callista Rowmere | Rigging lead, Portland | Portland | General manager | FIT, COAT, TEST, CUT, WELD, CHECK |
| P12 | Joss Penhallet | Seasonal welder (02-17 to 06-27) | Medford | Welding lead, Medford | WELD, CUT |
| P13 | Mirela Ashcombe | Seasonal boat fitter (03-03 to 05-30) | Medford | Assembly lead, Medford | FIT, COAT, SEAT |
| P14 | Emeric Sallowfield | Seasonal boat fitter (03-17 to 09-12) | Portland | Rigging lead, Portland | FIT, COAT, CUT, TEST |
| P15 | Tavish Cedarholt | Wooden boat builder | Medford | General manager | WOOD, COAT, FIT, SEAT |
| P16 | Wilma Thornbeck | Welder | Portland | Welding lead, Portland | WELD, CUT, CHECK, FIT |
| P17 | Oswin Larkmere | Boat rigger | Portland | Rigging lead, Portland | FIT, COAT, TEST, CHECK |
| P18 | Fenna Millrose | Bookkeeper | Bend | Controller | - |
| P19 | Corwin Ashdell | Buyer | Bend | Planner | - |
| P20 | Zelda Marchbank | Orders and online store | Bend | Sales manager | - |
| P21 | Bram Hollowell | Shop helper and driver | Medford | Planner | FIT, SEAT |

The table shows no pay. That is on purpose: see the privacy section.

**Rules the shop keeps.** A person needs a signed-off skill for each kind of Erg. Nobody checks a hull they welded or a boat
they fitted. A builder's vacation is granted when the others can cover the work. That is why several people have more than one skill.

**What the first try taught.** With each person trained for only one or two Ergs, the year could not be built: one week of
vacation left nobody to weld or to check. Training people for more than one Erg fixed it.

## From an hour to the books

1. A step of a run is done. `RUN_STEPS` has the minutes, as before, and `RUN_CREW` says who did it.
2. Each day has a time card (`TIMECARDS`): work, extra hours, holiday, vacation or sick time.
3. Twice a month a pay run (`PAYRUNS`) turns cards and rates into pay slips (`PAYLINES`).
4. Each pay run is one journal entry. A builder's pay goes to the Ergs where they finished steps in those two weeks.
5. Taxes and insurance are owed until the 15th of the next month. December's are still owed on the last day of the year.

| Account | What | The year |
|---|---|---:|
| 620000 | Pay for hours worked | 967,355.41 |
| 623000 | Paid days off | 62,881.94 |
| 621000 | Payroll taxes and required insurance | 124,533.07 |
| 622000 | Health insurance | 118,800.00 |
| | **All that people cost** | **1,273,570.42** |
| 221000 | Still owed on December 31 | 38,944.55 |

**The $35.** Derald decided that $35 is the full cost of an hour, not the pay. Boats are still charged $35 for each hour, so their
cost did not move. The builders' normal pay averages $25.00 an hour, near the $25.69 the books plan worked out.

## A pay slip

Shown with the permission of a made-up person:

```
Noor Tamsett, Cutter and seat maker
2025-07-01 to 2025-07-15, paid 2025-07-15

  Extra hours, at time and a half              4.00 h      144.00
  Holiday                                      8.00 h      192.00
  Sick time                                    8.00 h      192.00
  Hours worked                                72.00 h    1,728.00
  Pay before taxes                                       2,256.00

  Federal income tax                                      -228.78
  Oregon income tax                                       -143.45
  Social Security                                         -139.87
  Medicare                                                 -32.71
  Oregon statewide transit tax                              -2.26
  Paid Leave Oregon                                        -13.54
  Workers' Benefit Fund, half                               -0.76
  Money to the bank                                      1,694.63

  What the company pays on top:
  Social Security, company's half                          139.87
  Medicare, company's half                                  32.71
  Oregon unemployment tax, new employer                     54.14
  Workers' Benefit Fund, half                                0.76
  Injury insurance, shop floor                              67.68
  Health insurance                                         275.00
  What this person costs in all                          2,826.16
```

## Who may see what

| | You, about yourself | Your boss | Controller, general manager | Everyone here |
|---|---|---|---|---|
| Name, job, plant, skills | yes | yes | yes | yes |
| Who built a boat | yes | yes | yes | yes |
| Your time card | yes | yes | yes | no |
| Your rate, tax choices and pay slip | yes | **no** | yes | no |

That is why pay sits in its own tables, `PAYRATES` and `PAYLINES`, apart from `PEOPLE`. Three things to talk about in class:

- **A total can give someone away.** A total over fewer than 3 people is close to a pay slip. The books charge pay to cost centers, and
  "Management" has one person in it. So anyone who can read that line in the journal can read the general manager's pay.
  Who should be allowed to open the books by cost center?
- **Privacy is not a gag.** In Oregon an employer [may not punish people for asking about or sharing pay](https://oregon.public.law/statutes/ors_659A.355).
  The exception is for people who see others' pay through their job. The controller may not pass it on.
- **A rule is not a lock.** The viewer asks who you are and refuses others, but anyone who can open the file can read the table.

There are no Social Security numbers, bank numbers, birth dates or addresses. Data you do not keep cannot leak.

## The rates

| Rule | Who pays | Rate | Stops at, a year | For | Source |
|---|---|---|---:|---|---|
| Federal income tax | The person | by formula | - | Everyone | irs.gov Publication 15-T, 2025, standard withholding |
| Oregon income tax | The person | by formula | - | Everyone | oregon.gov/dor withholding-tax-formulas_206-436_2025.pdf |
| Social Security | The person | 6.2% of pay | 176,100 | Everyone | irs.gov/pub/irs-prior/p15--2025.pdf |
| Medicare | The person | 1.45% of pay | - | Everyone | irs.gov/pub/irs-prior/p15--2025.pdf |
| Oregon statewide transit tax | The person | 0.1% of pay | - | Everyone | oregon.gov/dor combined-payroll_211-155-2_2025.pdf |
| Paid Leave Oregon | The person | 0.6% of pay | 176,100 | Everyone | oregon.gov/dor combined-payroll_211-155-2_2025.pdf |
| Workers' Benefit Fund, half | The person | $0.01 an hour | - | Everyone | oregon.gov/dor combined-payroll_211-155-2_2025.pdf |
| Social Security, company's half | The company | 6.2% of pay | 176,100 | Everyone | irs.gov/pub/irs-prior/p15--2025.pdf |
| Medicare, company's half | The company | 1.45% of pay | - | Everyone | irs.gov/pub/irs-prior/p15--2025.pdf |
| Federal unemployment tax | The company | 0.6% of pay | 7,000 | Everyone | irs.gov Topic 759 |
| Oregon unemployment tax, new employer | The company | 2.4% of pay | 54,300 | Everyone | Oregon Employment Dept press release, 2024-11-15 |
| TriMet transit tax, Portland | The company | 0.8237% of pay | - | Portland | oregon.gov/dor combined-payroll_211-155-2_2025.pdf |
| Workers' Benefit Fund, half | The company | $0.01 an hour | - | Everyone | oregon.gov/dor combined-payroll_211-155-2_2025.pdf |
| Injury insurance, shop floor | The company | 3% of pay | - | Shop floor | Our estimate |
| Injury insurance, office | The company | 0.2% of pay | - | Office | Our estimate |
| Health insurance | The company | $550 a month | - | People who stay all year | Our estimate |

- The company is treated as a new employer for Oregon unemployment tax. Its real rate would follow its own record.
- With fewer than 25 people, it does [not owe the employer's part of Paid Leave Oregon](https://paidleave.oregon.gov/employers/small-employers.html), 0.4% of pay. What would the 25th person cost?
- Extra hours stop at 54 a week. Oregon's limit in a factory is [55 without written consent](https://www.oregon.gov/boli/employers/Pages/overtime-manufacturing-and-canneries.aspx).
- Sick time follows [Oregon's 40 hours a year](https://www.oregon.gov/boli/workers/pages/sick-time.aspx).

## Simplified, or left out

- Every extra hour pays time and a half. The law counts by the week and the day; this is a little more generous.
- All taxes are paid over once a month. In real life each has its own calendar and form.
- No W-2 or quarterly reports, retirement plan, pay for unused vacation, or employee share of health insurance.
- Everyone lives in Oregon. Local income taxes in Portland are left out.
- Each step has one person. A real crew often shares a weld or a fitting.
- Steps are reported on a run's last day, so pay lands on an Erg in the pay run when the step was reported.
- Not here yet: hiring, reviews, injuries, and the four people who come with the jet sled and the wooden boats.

## Who made this

- **Derald** asked for it, and decided that $35 is the full cost of an hour. The Erg is Derald's idea.
- **Claude, an AI model made by Anthropic** (`member.ai.claude`), looked up the rates and rules, invented the people, chose the
  estimates, and wrote the scripts and this page. SAP's names for these tables come from Claude's general knowledge, unchecked.
- **Claude, in the thread that built the books,** worked out the $25.69 and proposed the account numbers.
- **The official sources** are named beside each rate. Claude read them through a web tool in which an AI model summarizes each page,
  so a person should compare the rates with the originals. The federal table was read from
  [a copy of Publication 15-T](https://trs.ky.gov/wp-content/uploads/2020/03/2025-Publication-15-T.pdf) on a Kentucky state site, not at irs.gov.
- No other AI's information was used on this page.

## Read it yourself

    python -I scripts/orf_payslip.py slip P09 2025-07A --as P09
    python -I scripts/orf_payslip.py slip P09 2025-07A --as P07      (their boss: refused)
    python -I scripts/orf_payslip.py crew 000001000100

What each table is called in SAP: `SAP_NAMES.md`.
