# Build Boats, Run a Company v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.build_boats_run_a_company

## Purpose

This is a learning module: ten stops through one small company, from its story to its books. You will see
how it is organized, take a boat apart, sell one, build it, get paid, and follow the money. At the end you give the owners
one piece of advice, and show the numbers behind it.

The question behind every stop: **why does a company need a database at all?** The project owner's answer:

> "the reasons we have have databases and erp systems in the first place, to build thriving business
> that support workers and investors that make products of value for the community at large."
>
> -- Derald, 2026-12-25

An ERP system is that database plus the programs that keep it true: one record of orders, stock, work, people and money.

## Source story

The company is Oregon Rain Forest LLC. It builds small boats for Oregon's rivers, lakes and bays, with an office in Bend and
plants in Medford and Portland. **It is fictional, and so are its people, customers and suppliers.** So is PSAP, the firm in
Eugene that runs its ERP system. Its prices, hours and volumes are estimates. Not affiliated with or endorsed by SAP SE.

## The ten stops

| Stop | You find out | The fundamental idea |
| --- | --- | --- |
| 1. The company | what it sells, and to whom | one fact, many readers |
| 2. The people | who answers to whom | a tree |
| 3. The recipe | what a boat is made of, and where | a structure inside a structure |
| 4. The data | where all of this is stored | tables, keys and links |
| 5. One boat | an order becomes a boat and then cash | state, and all-or-nothing changes |
| 6. An hour of work | how an hour becomes pay, and who may see it | who may read what |
| 7. The books | whether the company made money | two paths to one number |
| 8. Two decisions | what to charge, and who holds up the boats | a cause is not a coincidence |
| 9. Other names | what a big ERP system calls these things | a map between two models |
| 10. Your advice | what you would change, and who pays for it | evidence |

Stops 1 to 5 build on each other. After that, take 6 to 9 in any order. Allow about four hours in all, in two or three
sittings. That is an estimate: nobody has timed it.

## Apps, data and safety

- Python 3. Nothing else to install, and no internet needed.
- DotTalk++, the command program of x64base, for the second half of stop 4. Without it you can still do the rest.
- Data: one invented business year, 2025, and in stop 5 the first days of 2026.

**Safety.** The year is made on your own computer, in a folder that git ignores. Stop 5 is the first one that changes
data, and it changes only your copy, `y2025/my_company.sqlite`. If anything goes wrong, do the setup again.

## Setup

Open a terminal in the top folder of the project. On Windows, in PowerShell, this makes `python` mean the project's own Python:

    Set-Alias python (Resolve-Path .venv312\Scripts\python.exe)

Then go to the company's folder. Every command in this module is typed there:

    cd dottalkpp/data/systems/oregon_rain_forest

Make the year, and then your own copy of it:

```sh
python -I scripts/generate_orf.py --out y2025
```

```sh
python -c "import shutil; shutil.copy('y2025/sqlite/s4style_erp.sqlite', 'y2025/my_company.sqlite')"
```

The first command prints one long line of table names and row counts. The second prints nothing.

## Student Path

Keep a notebook. Each stop ends with something to write down, and stop 10 uses all of it.

### Stop 1. The company

Open the [sales catalog](../../../dottalkpp/data/systems/oregon_rain_forest/catalog/index.html) in a browser and read it as a customer would.
Choose the boat you would buy, and write down its price with everything you need to use it.

Then read ["What is here"](../../../dottalkpp/data/systems/oregon_rain_forest/README.md) in the company's README. Four of the six boats are
aluminum and built all year. The two wooden ones are built only when someone orders one.

The catalog takes its prices from the same file that the order desk uses. **Write down:** what could go wrong if each had its own price
list?

### Stop 2. The people and the places

Open the [drawings](../../../dottalkpp/data/systems/oregon_rain_forest/diagrams/index.html). Look at three sheets: how the company is
[put together](../../../dottalkpp/data/systems/oregon_rain_forest/diagrams/index.html#sheet-1), [who answers to whom](../../../dottalkpp/data/systems/oregon_rain_forest/diagrams/index.html#sheet-2), and who it [buys from and sells to](../../../dottalkpp/data/systems/oregon_rain_forest/diagrams/index.html#sheet-3).

Follow one line upward from Noor Tamsett, cutter and seat maker, to the general manager. A tree like this can be stored as a table in
which each person's row names one other person. **Write down:** what does the top person's row say?

### Stop 3. The recipe

A BOM, a bill of materials, says what one thing is made of and the steps that make it. Before you run this, guess what share of a drift boat's cost
is its welded hull.

```sh
python -I scripts/orf_bom.py y2025/sqlite/s4style_erp.sqlite cost FG-DB16
```

```text
  2,407.05  1 EA 16 ft drift boat hull, welded
    113.22  1 EA Rower's seat
    253.12  1 EA Front bench
    248.40  60 LB Aluminum diamond plate, floor
...
    490.00  Labor, 14 hours: MED-COAT -> MED-FIT -> MED-CHECK
  3,817.39  16 ft drift boat, complete, version 1, about 449 lb
```

The hull is a line in the boat's BOM, and it has a BOM of its own:

```sh
python -I scripts/orf_bom.py y2025/sqlite/s4style_erp.sqlite cost SF-DB16-HULL
```

```text
  1,041.25  245 LB 5052 aluminum plate, hull
...
  1,050.00  Labor, 30 hours: MED-CUT -> MED-WELD -> MED-CHECK
  2,407.05  16 ft drift boat hull, welded, version 1, about 305 lb
```

`MED-CUT`, `MED-WELD` and the others are **Ergs**. An Erg is a place where a crew turns inputs into an output, and that output is what the
next Erg takes in. So a boat is a chain of Ergs. The [build sheets](../../../dottalkpp/data/systems/oregon_rain_forest/BUILD_SHEETS.md) list every
Erg, with its tools and skills.

Now ask the question the other way round. Which boats does the aluminum plate go into?

```sh
python -I scripts/orf_bom.py y2025/sqlite/s4style_erp.sqlite used RM-AL-PLATE
```

```text
17 ft bay skiff hull, welded (SF-BS17-HULL, plant 1100): 385 LB
...
16 ft drift boat hull, welded (SF-DB16-HULL, plant 1000): 245 LB
...
14 ft lake boat hull, welded (SF-LB14-HULL, plant 1000): 170 LB
```

**Write down:** aluminum plate goes up by 10%. What does one drift boat cost now, and which other boats change?

### Stop 4. The data

Go back to the drawings, to [the heart of the data](../../../dottalkpp/data/systems/oregon_rain_forest/diagrams/index.html#sheet-4). Find the table that holds the BOMs, the one that holds their lines, and the link between them.
Then follow the links from a customer's order to a run in the shop. The other sheets hold the rest of the tables.

**With x64base.** The rest of this stop needs the year built as x64base tables. On Windows, from the top folder of the project:

    pwsh -NoProfile -File .\dottalkpp\data\systems\oregon_rain_forest\scripts\run_orf.ps1
    .\datarun.ps1

The first line builds and checks everything. The second starts DotTalk++. Type these at its prompt, one line at a time. The first opens
all the tables and prints a lot:

```x64base
DOTSCRIPT systems/oregon_rain_forest/y2025/scripts/open.dts
SELECT PARTS
SEEK FG-DB16
DISPLAY
SQLSEL KIND, COUNT(*), SUM(QTY), SUM(VALUE) FROM MOVES GROUP BY KIND
SQLSEL DAY, KIND, PART, QTY, VALUE FROM MOVES WHERE RUN = '000001000137'
SQLSEL s.WORK, s.ERG, s.MAKES FROM BOM_STEPS AS s JOIN BOMS AS b ON b.BOM = s.BOM WHERE b.PART = 'SF-DB16-HULL'
```

```text
Found at 3.
Record 3
  PART = FG-DB16
  NAME = 16 ft drift boat, complete
...
KIND | COUNT(*) | SUM(QTY) | SUM(VALUE)
OPENING | 89 | 26193.000 | 431652.04
USED | 3867 | -187676.750 | -1537154.33
SHIPPED | 2143 | -5340.000 | -2537184.56
BUILT | 543 | 1143.000 | 2037147.01
BOUGHT | 515 | 181605.000 | 1866795.00
TRUCKED | 122 | 0.000 | 0.00
...
DAY | KIND | PART | QTY | VALUE
20250321 | USED | RM-AL-SHEET | -144.000 | -475.20
20250321 | USED | RM-SEAT-ROPE | -400.000 | -72.00
20250321 | USED | RM-FAST-SEAT | -10.000 | -60.00
20250326 | BUILT | SF-SEAT-ROW | 10.000 | 1132.20
...
s.WORK | s.ERG | s.MAKES
Cut and form plate | MED-CUT | Cut hull panels
Weld hull | MED-WELD | Welded hull, not tested
Leak test and inspect | MED-CHECK | 16 ft drift boat hull, welded
```

`SEEK` walks to one record and stands on it, as a clerk does with a card file. `SQLSEL` asks a question about a whole table, or several, and gets a table back.
They answer different questions.

`MOVES` holds every part that went on or off a shelf. The third question shows one run: three kinds of material went in, and ten rower's seats came out. The last
question joins two tables and shows the hull's chain of Ergs, with what each one hands on.

**Write down:** the ten seats are worth $1,132.20, and their materials cost $607.20. What is the rest? And why must `TRUCKED` add up to zero?

### Stop 5. One boat, from order to payment

Now you run the company. This takes one order on your copy through every step:

```sh
python -I scripts/orf_loop.py demo --sqlite y2025/my_company.sqlite
```

```text
  Order 926: 16 ft drift boat, complete for Ivan Fischer, $6,400.00, wanted by 2026-02-13
...
  $1,920.00 in the bank. We owe the customer a boat for it
...
  Traveler 1000557, from recipe B012 version 1: MED-COAT -> MED-FIT -> MED-CHECK
...
  Finished: hull number 0RF00232A626. It cost $3,817.39, planned $3,817.39
...
  Invoice 90000904: $6,400.00 and $512.00 sales tax. The $1,920.00 deposit is used up, so $4,992.00 is left to pay
...
    nothing is owed
```

Under each step it says which tables were written. A step is written to all of them or to none. A **traveler** is one recipe being made for one
order. Read the output again and find the moment when the company owned more than before, but owed more too. (There are two. The buyer lives in California, so one
amount belongs to that state.)

Now you take the next order yourself. It gets the number 927:

```sh
python -I scripts/orf_loop.py order FG-DB16 --sqlite y2025/my_company.sqlite
```

Try to start work at once. The program refuses, and says why:

```sh fails
python -I scripts/orf_loop.py work 927 --sqlite y2025/my_company.sqlite
```

```text
Not done: There is no traveler yet.
```

Do it in the right order:

```sh
python -I scripts/orf_loop.py deposit 927 --sqlite y2025/my_company.sqlite
```

```sh
python -I scripts/orf_loop.py check 927 --sqlite y2025/my_company.sqlite
```

```text
SHORT Hull number plate, blank: needs 2 EA, 0 on the shelf, 6 promised to others
        20 more on purchase 4500000267, due 2026-01-02
```

A part that costs $4 is missing. Open the traveler anyway and work until the shop stops:

```sh
python -I scripts/orf_loop.py open 927 --sqlite y2025/my_company.sqlite
```

```sh
python -I scripts/orf_loop.py work 927 --sqlite y2025/my_company.sqlite
```

```sh fails
python -I scripts/orf_loop.py work 927 --sqlite y2025/my_company.sqlite
```

```text
Not done: Hull number plate, blank: 2 EA needed and 0 on the shelf.
```

**You finish it.** The commands left are `receive`, with the purchase number, then `work`, `deliver`, `invoice` and `collect`, with the order
number. `show 927` tells you where it stands. Your order is done when it says `nothing is owed`.

**Write down:** which steps moved cash, which moved parts, and which moved neither? Why would half a step be worse than no step?

### Stop 6. An hour of work

An hour in the shop becomes a time card, then a pay slip, then a line in the books.
Read [People and pay](../../../dottalkpp/data/systems/oregon_rain_forest/PEOPLE.md) up to "From an hour to the books". Then open one pay slip,
as the person it belongs to:

```sh
python -I scripts/orf_payslip.py slip P09 2025-07A --as P09
```

```text
Noor Tamsett, Cutter and seat maker
...
  Pay before taxes                                       2,256.00
...
  Money to the bank                                      1,694.63
...
  What this person costs in all                          2,826.16
```

Now ask as `P07`, Noor's boss:

```sh fails
python -I scripts/orf_payslip.py slip P09 2025-07A --as P07
```

```text
STOP: a pay slip is for the person it belongs to, the controller and the general manager.
```

That refusal teaches the rule. It is not a lock: anyone who can open the file can read the table.

**Write down:** three amounts belong to these two weeks: what the company paid, what the pay slip says, and what reached the bank. Who received each difference? And
should a boss see it?

### Stop 7. The books

Read [the books for 2025](../../../dottalkpp/data/systems/oregon_rain_forest/BOOKS.md) from the top to "What earns it". Every line there can be
traced to its entries. Look behind one:

```sh
python -I scripts/orf_books.py --line "Bank loan"
```

Now check the books against the shop. This adds up all the parts and boats that left for customers in the year, from the stock
records alone:

```sh
python -c "import sqlite3; print(sqlite3.connect('y2025/sqlite/s4style_erp.sqlite').execute('SELECT ROUND(SUM(VALUE), 2) FROM MOVES WHERE KIND = ?', ['SHIPPED']).fetchone())"
```

```text
(-2537184.56,)
```

Find that number in the books. The storekeeper's records and the accountant's journal are two sets of tables. When they agree, each is evidence for the other.

**Write down:** the bank grew by more than the profit. Give two reasons, in your own words. Then read what the
[plan for the books](../../../dottalkpp/data/systems/oregon_rain_forest/BOOKS_PLAN.md) says under "Why this is still too rosy".

### Stop 8. Two decisions

Two lessons use this company to make a decision, get it wrong first, and look again. Each has its own program and takes about an hour. Go back to the top
folder of the project for them:

1. [What Should We Charge?](what_should_we_charge_v0.md) You set the price of a boat trailer.
2. [Who Holds Up the Boats?](who_holds_up_the_boats_v0.md) 30 boat orders left late. You find out why.

**Write down:** for each, what you decided first, and what changed your mind.

### Stop 9. Other names

Large companies often run SAP S/4HANA. Our company uses plain names of its own, and
[Our names and SAP's](../../../dottalkpp/data/systems/oregon_rain_forest/SAP_NAMES.md) maps one to the other. Look up `PARTS`, `ERGS` and `MOVES`.

One of our `STOCK` rows holds what SAP keeps in three tables. SAP allows several storage places and prices for one part in a plant, and
our company has one of each. **Write down:** when would three tables be the better design?

### Stop 10. Your advice

Write one page to the owners.

1. **One change** you would make. Say what it costs and what it brings.
2. **Three numbers** behind it. For each, name the stop, the command or table it came from, and one thing it does not tell you.
3. **Who pays, and who gains?** One line each for the workers, the owners, the customers, the suppliers and the town.
4. **What would prove you wrong?**

If you have no idea of your own yet, start here: the shop loses money in January and from September to December. What could a boat company do in winter?

## Expected Observations

- **Stop 2.** The top row names nobody. A tree stored this way has one row without a parent.
- **Stop 3.** The hull is $2,407.05 of $3,817.39, about 63%. Plate at 10% more adds $104.13 (10% of $1,041.25), so the
  boat costs about $3,921.52. Every welded boat uses the plate, so all of them change.
- **Stop 4.** The other $525.00 is work: 15 planned hours at $35. What the truck takes from Medford's shelf it puts on Portland's, so the two lines cancel.
- **Stop 5.** Only the deposit and the last payment brought in cash. The two moments with a new debt are the deposit, which we owe as a boat, and the invoice, whose $512 we owe to California. `receive`, `work` and `deliver` moved parts or the boat. `check` only reads. With order 927 finished
  you see this:

      Order 927, wanted by 2026-02-18: 16 ft drift boat, complete
        deposit: entry 1400001087
        traveler 1000558, recipe B012: MED-COAT done, MED-FIT done, MED-CHECK done. Hull 0RF00233A626
        delivery: move 4900002311, invoice: 90000905
        nothing is owed

- **Stop 6.** The company paid $2,826.16, the slip says $2,256.00, and $1,694.63 reached the bank.
- **Stop 7.** The number is "Cost of what we sold", 2,537,184.56, with the sign turned round.

The company is still growing, so your numbers may differ later. These were printed on 2026-12-26 (UTC). The checking program at the end of this page
says which ones have moved.

## What to take away

1. A company is made of things that must agree: the catalog and the order desk, the shelf and the books, the hours and the pay.
2. A database earns its place by keeping each fact once and letting everyone read it.
3. Records can be right and a decision still wrong. The numbers tell you what happened. They don't tell you what customers would have done.
4. Every number has people behind it. Ask who gains and who pays.

## Where it stops

- One year, and customers who buy the same number of boats at any price. The profit is no forecast.
- The tables have plain names of our own. If you will work with SAP, `SAP_NAMES.md` in the company's folder says what each one is called there.
- Stop 5 runs on a SQLite copy, so that you need only Python. The same program can also write to the x64base tables: see "Run the company" in the README.
- The tax rules are simplified. Nothing here is tax advice.
- Nobody has tested whether this module teaches well.

## Proof Links

- `proof.lesson.build_boats_run_a_company`: every command on this page, run, with what it printed
- `labtalk/labs/build_boats_run_a_company/check_module.py`: runs them again and says what changed
- How and why the company was built, with what went wrong: `docs/maintenance/lanes/pseudo_sap_erp/PSEUDO_SAP_BUILD_HISTORY_V1.md`

SAP and S/4HANA are trademarks of SAP SE.

## Credits

- **Derald**, the project owner: the company, the Erg, the plain names, the purpose quoted at the top, and the request for one module.
- **Claude** (Anthropic, `member.ai.claude`): this page, its checking program, and the company's data, scripts, catalog, drawings and two lessons.
- **Grok** (xAI) and **Codex** (OpenAI): leads and a second count behind the boats' prices and costs. What each gave is listed under "Who found what" in the build history.

## Instructor Notes

- Stops 1 to 3 make a first session, 4 and 5 a second. Give each group one of stops 6 to 9 and let them teach it to the others.
- Stop 5 is the heart. Let students meet the missing part on their own. Then ask why the program let them open the traveler when it already
  knew a part was short. There is no single right answer: starting early finds other problems, and ties up a hull worth $2,407.05.
- Stop 5, half a step: if the parts leave the shelf and the books don't hear of it, the two records disagree, and nobody knows which one to believe.
- Stop 6: most students will have a view on whether a boss should see pay. Ask what the boss needs it for, and whether a total would do.
- Stop 9: several prices make sense when the same part is bought and made, or valued by batch.
- Stop 10 has no key. Mark the evidence, not the idea.
- No student data is collected. Everyone in the company is made up.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps were run on Linux only.
