# Cascade ERP V2: every module, stubs included

Owner, 2026-12-31: "lets stub in the modules like Production Material Managment Supply
Chain etc, avoid SAP terms vocab when possible but some things are what they are".

    .\house_app.run.ps1 cascade2                              Windows
    dottalkpp/data/apps/start_house_app.sh cascade2           Linux

It opens on **Modules**, a list of the modules and how far each one is. The menu
**Modules** goes to each (Ctrl+1 to Ctrl+9 for the first nine).

| Module | Works on | Stubs |
| --- | --- | --- |
| Sales | customers, quotes, orders, shipments, invoices and their lines, payments, prices, returns, credits | |
| Purchasing | purchase requests, vendors, purchase orders, receiving, invoices, payments, goods sent back, vendors' credits | |
| Material management | items, warehouses, stock levels, movements, bins, lots, stock counts, reasons | serial numbers |
| Supply chain | forecasts, supply plans, planned orders, stock transfers, carriers, loads, and the orders and stock of the others | |
| Production | bills of material, work centers, routings, work orders, shop schedule | engineering changes |
| Quality | tests, results | nonconformances, corrective actions |
| Maintenance | | equipment, maintenance plans, maintenance jobs |
| Human resources (HR) | departments, employees, job history, time cards, time off, training, people's shifts | positions |
| Finance | accounts, journal, entries, months, posting rules | budgets, fixed assets |
| Payroll | pay periods, pay slips and their lines, pay rates, deductions, pay rules, payroll taxes, payroll services | |
| Scheduling | the calendar: shifts of people, times of jobs, training | |
| Projects | | projects, tasks |
| Customer service | | service cases, service contracts |
| Company setup | companies, sites, warehouses, currencies, exchange rates | |
| Bank and sales tax | bank accounts, statements and their lines, tax offices, areas, rates, permits, tax paid over | |
| Roles and approvals | roles, their rights and limits, who has them, what to keep apart, who did what | |

Reports has V1's nine reports, three of them saved copies that say so, and **Supply outlook**: for each item what
is on hand, coming, asked for and planned. **Orders and invoices** has one row for each purchase order: what it cost, what the
goods we accepted are worth, and what was invoiced and paid. **Customers' orders** does the same for sales: ordered, shipped, invoiced and paid. **What became of our quotes** counts them and adds them up: ordered, still waiting, or no, and why. Both say what came or went back, and what was credited.
**Returns and credits to finish** has every return and credit that still waits for somebody, and **Why goods come back** counts them by item and reason.
**Where stock is** has each item in each warehouse: on hand, in bins and lots, not put away, on hold, and when it was counted.
**Bins and lots, in and out** has every movement with its lot, its bin, the paper it was for, and why. **Production runs** has one row for each work order: pieces ordered, good and scrapped, hours and what they cost at the work centers' rates, parts, and the value of what
was made. **Hours and pay** puts each person's hours beside what they were paid, and **Overtime by law** keeps what federal law asks for apart from what only
Oregon asks for. **Entries in the books** has every entry line by line, and **Books and papers**
puts what the books say of purchasing, sales, production, stock differences and payroll beside what their papers add up to, for each company in its own money: the difference must be 0.
**Books of each company** has what each account stands at, **All companies together** adds them up in our money at the newest rate, **Owed in other currencies** says what open foreign invoices
are worth now and what they were booked at, and **Goods between our companies** has what one of them owes another.
**Bank and books** puts each bank account beside the books, and what neither explains must be 0. **Bank and books, what is open** lists what only one of the two has. **Payments, and what they were for** has each
payment with its invoices, and **Sales tax, and the limits** says how near each company is to having to collect somewhere.
**Who may do what** has each person with each right and the limit, and **Two jobs in one hand** who can do two things alone that two people should do.

## Supply chain

The first module that is more than lists (owner "continue", 2026-12-31). Its four steps are buttons on its tabs and
rows of the **Supply chain** menu. Each can be tried first with "Try it, save nothing".

1. **Make a supply plan** reads the stock, the open sales, purchase and work orders, the bills of material and a forecast,
   and lists what to make and buy, when to start, and what will be late. A new plan replaces the one before it.
2. **Order it** turns one planned order into a purchase order, or a work order with its materials and operations.
3. **Send goods** takes goods off one warehouse's stock, with a load when a carrier is named.
4. **They have arrived** puts them on the other warehouse's stock.

The rules are in `scripts/cascade_supply.py`, and its first lines list them all. What it does not do: count a work
center's hours, push an order back when one of its parts is late, put several items on one purchase order, take in part of a
transfer, or write in the books when the goods stay with one company (between two companies it does: see Company setup). It does not use V1's `Qty_Committed` and `Qty_OnOrder`, which do not agree with V1's own orders.

The forecast "Spring 2026", the carriers' rows and the four loads are made up for this app. Change the forecast's lines, make
the plan again, and see what moves.

    python gui/uidef/cascade_supply_test.py <dottalkpp>     its rules, and every form on a copy (about 5 seconds)

## Purchasing

The second one (owner "next", 2026-12-31). Its five steps are buttons on its tabs and rows of the **Purchasing** menu:

1. **Ask for something to be bought**: anybody can, for up to three items.
2. **Approve a request and order it**: somebody else does, up to their limit. It becomes a purchase order for each vendor.
3. **Goods have come in**: against a line of any open order, those of a supply plan too. What is accepted goes on the shelf;
   what is rejected does not. Part of a line can come, and the rest later.
4. **Enter a vendor's invoice**: for an order, due by the vendor's terms, compared with the goods we accepted.
5. **Pay a vendor**: all or part. It refuses to pay for goods that did not come, unless "Pay it anyway" is ticked.

The rules are in `scripts/cascade_purchasing.py`. Goods that go back to the vendor are under Returns and credits below. What it does not do: take in something nobody ordered, send money, or settle a
difference between an invoice and the goods. V1's own rows do not all agree: of the order lines it says were received, 10 and 12 have no receiving row, so
"Orders and invoices" shows their goods as not accepted.

    python gui/uidef/cascade_purchasing_test.py <dottalkpp>     every form on a copy, refusals too (about 10 seconds)

## Sales

The third one (2027-01-01). A sale can start with a quote, and its papers are printed: see Quotes and printed papers below. Its four steps are buttons on its tabs and rows of the **Sales** menu:

1. **Take a customer's order**: up to three items, at the best price the price lists have for that customer and quantity. It refuses an
   order that goes over the credit limit, unless "Take it anyway" is ticked.
2. **Send a customer's goods**: all that is still to go, or a part of one line. Goods come from the shipping dock first and the main warehouse
   next, or from the warehouse you name, and never from the quality hold. What is not on a shelf stays on the order.
3. **Invoice a customer**: what was shipped and not invoiced yet, due by the customer's terms.
4. **A customer has paid**: all or part. An order that is shipped, invoiced and paid is closed.

The rules are in `scripts/cascade_sales.py`. Sales tax, and one payment for several invoices, are under Bank and sales tax below. What it does not do: reserve stock for an order. Goods that come back are under Returns and credits below. V1 invoiced orders 1, 3 and 5 before they were
shipped, so those have nothing to invoice when their goods leave.

    python gui/uidef/cascade_sales_test.py <dottalkpp>     every form on a copy, refusals too (about 10 seconds)

## Quotes and printed papers

A sale has its paper from start to finish (owner "yes", 2027-01-01). Four steps in the **Sales** menu:

1. **Write a quote**: up to three items, at the customer's best price or at one you agreed, good for 30 days or until the day you name. To change one, write another in its place.
   The old one stays as it was sent, marked as replaced. A quote that names no goods takes those of the old one.
2. **The customer said yes**: makes the order, at the quote's prices, also when our lists changed since. They may take less of a line, or leave it out. After its last day
   a quote is refused, unless "Take it anyway" is ticked.
3. **The customer said no**: closes it, with a reason from **Quote reasons**.
4. **Print quotes, invoices, packing slips**: opens the paper as a page again. Print it from there, or save it as a PDF.

A quote, an invoice and a packing slip open by themselves when their step is done. **Send a customer's goods** makes the slip and **Invoice a customer** the invoice.

- **You see what a quote is worth before it goes out.** The step says what is left after what the goods cost, which quantity has a lower price on our lists, and whether a yes would go over the credit limit. None of that is on the paper.
  A price below our cost is refused, unless "Even below our cost" is ticked.
- **The customer sees when it can leave**: from stock, when enough is free that no open order waits for, and otherwise after the item's lead days.
- **An invoice keeps its lines.** V1 kept only an amount. Now each invoice has what it is for, line by line, and so has each credit for goods that came back, so a paper printed again next year says the same.
  The lines of V1's six invoices were made from their orders.
- **An invoice names only the boxes it is for**, with the carrier and the tracking number. It says what is paid and what is left, each sales tax with its rate, and why there is none for a customer who is exempt or buys to sell again.
- **A packing slip has no prices.** It says what is in this box, what comes later, and the lot when there is one, and has a box to tick for whoever unpacks it.
- **The same order is not taken twice.** An order keeps the customer's own number, which is on both papers. The same number from the same customer is refused, unless "Take it anyway" is ticked.

The rules are in `scripts/cascade_quotes.py`, and the papers in `scripts/cascade_papers.py`. What they do not do: confirm an order on paper, print a credit, send mail, put more than three items on a quote, hold stock for a quote, count the time of
the parts in the lead days, or keep the address a paper had: one printed again has the customer's address of today. The two sample quotes and the reasons are made up.

    python gui/uidef/cascade_quotes_test.py <dottalkpp>     every form on a copy, refusals too, and what the pages say (about a minute)

## Production

The fourth (2027-01-01). Its four steps are buttons on its tabs and rows of the **Production** menu. A production run is a work order:

1. **Start a production run** (owner "and production runs", 2027-01-01): what, how many and when, for a customer's order or for stock. It names
   the parts that are missing. **Order it** in Supply chain makes the same kind of run from a plan.
2. **Give a work order its parts**: all it still needs, from the warehouse its materials name. What is not there stays on its list.
3. **Work was done**: somebody's hours on one step, good pieces and scrap. It writes a time card that still has to be approved.
4. **Goods are finished**: what passed the last step goes on the shelf, and scrap is written off. The last piece completes the run.

The rules are in `scripts/cascade_production.py`. What it does not do: make one run of several items, use other parts than the bill of material says, give
back parts, stop a run half way, ask for a quality test before goods go on the shelf, or plan the hours of a work center (Scheduling does). Hours are kept and shown here, and Payroll posts what they were paid.

    python gui/uidef/cascade_production_test.py <dottalkpp>     every form on a copy, refusals too (about 15 seconds)

## Material management

The fifth (owner "yes", 2027-01-01). Its steps are buttons on its tabs and rows of the **Material management** menu:

1. **Start a stock count** of a warehouse: a line for each bin and lot. Goods can go on moving while it is open.
2. **Write down what was counted**, line by line, or something that is not on the list. A difference needs a reason.
3. **Finish a stock count**: somebody else than who counted a difference approves it, up to their limit. It changes the shelf and posts the differences.
4. **Adjust stock**: one item, more or less, with a reason and a name.
5. **Put goods away**: goods that came in get a bin, a lot, or both. A new lot number makes the lot, with the day it expires.
6. **Move goods to another bin**.
7. **Hold a lot, or release it**. Nothing leaves from a lot on hold.

What other ERPs make people type, this works out:

- **A count does not stop the warehouse.** Each line is compared with the books at the moment it is written down, and the difference is what is posted,
  not the counted number. So goods that are sold between the counting and the approval stay right.
- **Every module uses the lots.** When Sales ships, Production takes parts or Supply chain sends goods, they come out of the lot that expires first, then of what has been there longest, and never
  from one that is on hold or has expired. Nobody chooses a lot.
- **A bad lot is followed by itself.** What a production run makes is a lot with the run's number. So holding a lot of motors also says which runs used it, which
  lots came out of them, and which customers have those.

V1 names one bin for each row of its stock, and V2 starts with all goods in them. `Stock_Places` says what is in which bin and lot, and `Stock_Trail` keeps every movement.
`Stock_Levels` is still how many we have; what it has more than the places is "not put away".

The rules are in `scripts/cascade_materials.py`, and what every module shares is in `scripts/cascade_places.py`. What it does not do: follow single units by serial number
(still a stub), let somebody choose the lot when goods leave, read a bar code, put what was made of a bad lot on hold by itself,
or say which items to count first. The lot that leaves is the rule's choice. If somebody takes another one from the shelf, the trail is wrong until it is counted.
Goods that were shipped or used before they were put away have no lot, and cannot be followed.

    python gui/uidef/cascade_materials_test.py <dottalkpp>     every form on a copy, refusals too (about 20 seconds)

## Human resources (HR)

The sixth, with Payroll (owner "we need at least a stub of an HR to connect the employees", 2027-01-01). Its steps are buttons on its tabs and rows of its menu:

1. **Hire somebody**: with a department, a boss, a pay rate and how they are taxed. Less than Oregon's lowest pay is refused.
2. **Change a job or pay**, from a day. The old rate stays, so hours before that day are still paid at it. Nobody approves their own.
3. **Give time off**: sick time, vacation, or without pay, within what a year has.
4. **Write down hours**, or put a card right that is not approved yet. **Work was done** in Production writes the same kind of card.
5. **Approve time cards**: somebody else does. It warns of more than 13 hours in a day and 55 in a week.
6. **Somebody leaves**: their people get another boss, and the next payday pays them until the last day.

**People's shifts** and **training** are written in Scheduling. Time off says which shifts it touches, and who leaves has none after the last day.
No table holds a Social Security or bank number.

## Payroll

The seventh (owner "a payroll module that works independently or interfaces with ADP et al", 2027-01-01). Cascade can do all of it, or a payroll service can pay:

1. **Work out the pay** of a period, from approved time cards, salaries and time off. Do it again as often as you like: nothing is paid or posted.
2. With a service only: **Send the hours to a payroll service** writes a file, in ADP Workforce Now's columns or plain ones, in `payroll/` of the app's own copy.
   **Bring back a service's results** reads its file and compares every figure with Cascade's own.
3. **Approve and pay** works everything out once more, and refuses when a card, a rate or a rule changed since. Then it posts.
4. **Pay a payroll tax**: what each payday owes, to whom and by when. With a service there are none: it takes them with the pay.
5. **Read a pay slip**: every line with its rule, its rate and its time card, and a page to print.

What other payroll programs make people do, this works out:

- **There is one set of hours.** The job, the pay and the books read the same time cards. Hours on a work order are paid into account 5300, where Production takes the work in what it makes.
- **A slip says why.** "Days over 10 hours, week of 2026-03-22: 6.00 hours at 14.50" has the rule and its law behind it.
- **Overtime is split by law.** A factory in Oregon owes the larger of two: over 40 hours in a week (federal), or over 10 in a day (Oregon). The W-2 treats the two
  differently, so they have lines of their own. Let an accountant confirm how they are reported.
- **A service is checked.** What its figures have more or less than ours is a line on the slip. More than a dollar for a person, and somebody must say "Pay it anyway".

The steps are in `scripts/cascade_people.py` and `scripts/cascade_payroll.py`, and the rules of one slip, each with its source, in `scripts/cascade_pay_rules.py`. The rates are those of 2026 and 2027 (looked up on 2027-01-02),
and the year of the payday says which are used: December's second half is paid on January 1, with the rates of 2027. A payday of another year is refused until its rates are added, and so is one of 2027 in a copy whose Pay rules are from before they were.
Oregon's lowest pay for an hour changes each July 1, and the one of July 2027 is not published yet, so add that row when it is. What it does not do: send money, file a return, connect to ADP (files only, and the file of results has our own columns: **neither
was tried with ADP**), print a W-2, pay vacation that is left or a last check on the spot when somebody leaves, take deductions before tax, put days that
are worked and not paid yet in the month's books, know when somebody really came and went (a shift is only a plan), or hide pay from somebody who can open the app.

V1's first payday did not agree with itself: it paid 648 hours and had 41 on time cards, its gross pay was not hours times rate, and some net pay did not add up. **V2 puts that
right in its own copy**: made-up time cards carry the 648 hours, and the slips of March 1 to 15 are worked out again from them. The entry `CATCH-PAY` brings the books to those slips.

    python gui/uidef/cascade_payroll_test.py <dottalkpp>     the rules against worked examples, and every form of both on a copy (about 20 seconds)

## Scheduling

The eighth (owner "there you go!", 2027-01-01, to one scheduling engine and one calendar for people and for production, with separate tables and rules, that meet at the work center and the day).
People's shifts are in `People_Shifts`, and jobs in `Shop_Schedule`. Its steps are buttons on its tabs and rows of its menu:

1. **Show the calendar**: a week of jobs and people side by side, as a page to read or print.
2. **Schedule the jobs** from a day on: each step of each open work order gets its time. The job that is due first goes first.
3. **Move a job**: put one step at a time, and the others go around it. Or let it go again.
4. **Plan shifts** for somebody at a work center, for a day or the weekdays of some weeks.
5. **Take somebody off their shifts**, and 6. **Copy a week of shifts**.
7. **Write down a training**: who may run which work center, from a day on, and maybe until one.

What it tells before somebody works the hours:

- **A machine's hour counts only when somebody trained is there.** The CNC center has 16 hours a day on paper, and 8 with the one person who is trained for it. Who is not trained can be there to learn, but no job counts on it.
- **A shift has a price.** It says what the week costs, and how much of it is overtime, by the rules that Payroll pays by.
- **Oregon's limits for factories are kept when a shift is planned**: 13 hours in any 24, 10 hours of rest after 8 of work, 55 hours in a week, or 60 when the person agreed in writing. It refuses a shift that breaks one
  ([oregon.gov/boli](https://www.oregon.gov/boli/employers/Pages/overtime-manufacturing-and-canneries.aspx)). The numbers are rows of Pay rules. Half an hour for a meal is added from 6 hours on.
- **A change shows what it does.** "Try it, save nothing" says which work orders, and whose sales orders, are ready later or sooner, and how many are late. It draws the week as it would be.

The engine is `scripts/cascade_schedule_rules.py`, with no table in it, and the steps are in `scripts/cascade_scheduling.py`. What it does not do: look for the best order of the jobs, run two jobs at once on a work center, overlap two steps of an order,
move shifts by itself, schedule the jobs again when a shift changes (it says so), count short breaks, or know Oregon's exceptions (repairs, breakdowns, a union's agreement). Parts count from the day after they are expected. Hours already on time cards count
in a week, but a card has no time of day, so the rest after a worked day is not checked. Somebody with a few hours off is counted as away all day. Have an employment adviser confirm the rules before real use. The trainings and the shifts of
April 1 to 17, 2026 are made up. The list **Calendar, by day** begins on the last day that has a time card.

    python gui/uidef/cascade_scheduling_test.py <dottalkpp>     the engine against small cases, and every form on a copy (about 40 seconds)

## Company setup

The ninth (owner "yes, but after company setup", 2027-01-01). Two companies are in the sample: Cascade, whose books are in US dollars, and Cascade Canada, in Canadian dollars, with a warehouse in Vancouver.
Its steps are buttons on its tabs and rows of its menu:

1. **Add a company**, 2. **Add a site**, 3. **Add a warehouse** at a site. What is in a warehouse is its company's.
4. **Write down an exchange rate** of a day, and 5. **Bring in exchange rates** from a file of the European Central Bank, which are free
   ([ecb.europa.eu](https://www.ecb.europa.eu/stats/policy_and_exchange_rates/euro_reference_exchange_rates/html/index.en.html)). You download the file; the app does not go on the network.
6. **Choose a customer or vendor currency**. Their new orders and invoices are in it, and a vendor's prices are put into it.

How it works with the other modules:

- **Nobody is asked whose step it is.** An order says its company when it is written, and the shipments, receipts, invoices and payments after it follow. The warehouse says it for stock. Left empty, it is the first company.
- **Each entry is in the books of one company, in that company's money**, and each company's books balance. All companies share one chart of accounts, and the customers, vendors, items and months.
- **A paper keeps its currency, its rate, and what it was worth in the books.** A rate is the newest one on or before the day. One more than 7 days old is refused, and so is a new one more than a tenth away from the last, unless you say it is right.
- **What a rate does between two days is an entry of its own**: when a euro invoice is paid at another rate than it was written at, the difference goes to account 5500 Exchange Differences in the same step.
- **Goods sent to another company's warehouse are sold to it at standard cost.** They leave the one's books and arrive in the other's, each in its own money, and lots keep their numbers.

The rules of money are in `scripts/cascade_money.py`, and the steps in `scripts/cascade_company.py`. What it does not do: write down that one company paid another, close a month for one company alone, post what open foreign invoices gained or lost before they
are paid (it lists it), use average rates when it adds companies up, keep a price list in another currency, or run production and payroll for a company other than the first. The supply plan looks at all companies' stock together, and what it
orders is the first company's. Have an accountant confirm the choices before real use, above all that goods are valued at the rate of their order's day. The second company, customers 7 and 8 and all rates up to June 26, 2026 are made up.

    python gui/uidef/cascade_company_test.py <dottalkpp>     every form on a copy, and orders in euros, Canadian dollars and yen worked by hand (about 30 seconds)

## Returns and credits

Part of Sales and of Purchasing (owner "yes, but after company setup", 2027-01-01). Their steps are in those two menus.

What customers send back:

1. **Agree to take goods back**: up to three lines of one order, with a reason. The customer gets a credit, or new ones instead.
2. **Returned goods are here**: how many came, and how many of them are good or scrapped. All others go to the quality hold, from which nothing is sold. They can come in parts.
3. **Give a customer credit**: for a return, or an amount off an order whose goods stay where they are. Somebody else approves it than who looked at the goods.
4. **Use a credit, or pay it back**, when some of it is left.

What we send back:

1. **Send goods back to a vendor**: from our stock, from one bin or lot, or those that were rejected at the door. A lot on hold can go.
2. **Enter a vendor's credit**: compared with what they invoiced us for and we did not keep.
3. **Use a vendor's credit** on another invoice of theirs, or write down that they paid it back.

What other ERPs make people type, this works out:

- **A return is of a line of an order**, so its price, currency, cost and lot are known. The credit is the price that customer paid, and the goods come back at the cost they left with, not at today's.
- **A credit pays by itself.** It comes off the open invoices of its own order first. What is left waits in a list until it is used or paid back.
- **New ones instead need no credit and no second invoice.** The order is open again for them, as if the first ones never left.
- **Goods that come back before they were invoiced are left out of the invoice.**
- **A faulty lot is followed.** Goods come back into the lot they left from, and when the reason is a fault it says where else that lot went.

Each reason has its own percent that we keep: **Return reasons** in Sales. The 15 % for goods a customer does not need is made up.

The rules are in `scripts/cascade_returns.py`. What it does not do: print the credit, refuse a return that comes too late, open a case in Quality, take goods off the quality hold (move them in Supply chain, or adjust stock), use one return to a vendor
for several lines, or send money. V1's own list of overdue invoices does not show credits that are not used yet.

    python gui/uidef/cascade_returns_test.py <dottalkpp>     every form on a copy, refusals too, in dollars and euros (about a minute)

## Bank and sales tax

The money side (owner "yes", 2027-01-01, to sales tax, one payment over several invoices, and matching the bank statement).

**Sales tax.** Cascade is in Oregon, which has none, so what counts is where the customer is:

1. **Say how a customer is taxed**: the area they are in, their permit when they buy to sell again, or that they are exempt.
2. **Start to collect sales tax** for a tax office, from a day on, company by company. Until then no tax is asked there, and the sample starts so.
3. **Write down a sales tax rate** when one changes, or that somebody looked and nothing did.
4. **Pay sales tax over** to an office for all days until one: by area and rate, with the day it is due.

- **It says when we must start.** Every sale is counted where the customer is, taxed or not, and each invoice says how near the office's limit is, and warns from 80 % on.
- **An old rate is never used in silence.** An area says until when its rates were looked up. After that day an invoice waits until somebody looks again.
- **Each line says why.** An invoice keeps each tax with its rate, or why there is none: an exempt customer, a permit and its number, or a place we do not collect for.
- **A permit that ran out is noticed.** From the next day on that customer is taxed. Canada's GST is asked from a reseller too, and British Columbia's tax is not.
- **A credit gives its tax back**, at the rates the invoice had.

**One payment over several invoices.** In Sales and in Purchasing:

1. **One payment for several invoices**, from a customer. Name the invoices, or only the amount: it finds the one set of open invoices that comes to exactly that. When there is none, the oldest due ones come first, and it says so.
2. **Use money we keep for a customer**: what came over the invoices can be kept, used later, or paid back. It counts in their credit limit.
3. **Pay a vendor several invoices at once**: those you choose, or all that are due until a day. An invoice for goods that did not come is left out, and it says why.

For a payment in other money, give what the bank has, and the rest is an exchange difference.

**Bank statements.** A file that you downloaded from the bank. The app goes on no network and keeps four digits of an account's number:

1. **Bring in a bank statement**: OFX or QFX, CSV, or camt.053. It is taken whole or not at all: what was there plus the lines must be what the bank has, to the cent. Files may overlap.
2. It matches by itself, and **Match a bank account by itself** does so again: by our check's or the payment's number, by the amount when only one fits, or by one day's money in one deposit.
3. **Say what a bank line is** when the books do not have it: who paid, whom we paid, a charge, or interest. That writes the payment with the bank's day and amount, and matches it in the same commit. Nothing is typed twice.
4. **Match a bank line by hand**, with up to three entries and a small difference, or **undo a match**.
5. **Finish a bank statement**: only when the bank and the books explain each other to the cent. After that it does not change.

- **It never guesses.** When two things fit, it says so and leaves the line to you. For a line that is not in the books it says who it looks like, and for which invoices.
- **A check that was cashed for another amount than we wrote is shown**, and not matched.

The sample `v2/samples/april-2026.ofx` has five lines, and is used when no file is named.

The rules are in `scripts/cascade_tax.py`, `cascade_payments.py`, `cascade_statement.py` (the files) and `cascade_bank.py`. What they do not do: tax some goods otherwise than others, or freight; look an address up; know a county's or a city's limits apart;
work out the tax on what we buy, or take the GST we paid off the GST we owe; file a return; take off a discount for paying early; send money or talk to a bank; keep a bank account in other money than its company's books; or match one entry with several
bank lines. The rates of Washington and British Columbia are real ones of 2026 and of January to March 2027, looked up on 2027-01-01 and 2027-01-02, each with its source in its row. Washington publishes its rates a quarter at a time, so look again before April 1, 2027; **have an accountant confirm the rates, the limits and who must collect before real use**. The two
banks, their balances and the sample statement are made up, and so is that everything before April 1, 2026 is settled at the bank.

    python gui/uidef/cascade_money_test.py <dottalkpp>     every form on a copy, refusals too, and the files that banks send (about 90 seconds)

## Roles and approvals

The app knows who may order, approve and pay, and up to how much (owner "yes start on that", 2027-01-01), and x64base's own security says who somebody is (owner "we have our own role based security system to dogfood", the same day). Ten steps in the **Roles** menu:

0. **Set up sign-in**, once for each copy of the data: say who you are, choose your password, and another one for the owner. In the sample choose Mara Whitcomb, who runs the company.
1. **Sign in** with your password. Every step after that is yours, until you **sign out** or close the app, and the app says what you may do. Without it only the calendar and the printed papers work. **Give somebody a sign-in** gives a setup code, good for 72 hours, with which
   they choose their own password. To look at the app as somebody else, tick "It is the owner's password": the owner can act as anybody, and the step log says so.
2. **What waits for me**: every request, credit, stock count, payday, time card, invoice and payroll tax that waits for a yes, in all modules. Yours first, and for the others it says who can.
3. **Let somebody stand in** for you, for up to 92 days. It ends by itself.
4. **Give somebody a role** or **take a role away**. 5. **Change what a role may do**, and up to how much. 6. **Add a role**.

- **No form asks who approves any more.** It is whoever presses the button. So nobody can choose another name from a list, and the two people a step needs are two who signed in.
- **A role is a set of rights, in plain words.** There are 21 rights, such as "Approve and order" or "Invoice customers". Six have a limit: to order, to pay, to approve a payday, credits and stock differences, and to sell over a credit limit or below
  cost. A limit is in the first company's money, whatever the paper is in. Of several roles the highest limit counts.
- **A large order cut in small ones is still a large one.** What the same person approved for the same vendor or customer in the six days before and after counts too.
- **A refusal says who can do it**: first whoever has the lowest limit that is high enough, and nobody who is off that day.
- **Two people.** Whoever asked for something, or wrote the request down, does not approve it. Whoever entered an invoice does not pay it, whoever worked out the pay does not approve it, whoever looked at returned goods does not credit them, and whoever counted does
  not approve the difference. This holds for the president too. Standing in for somebody does not help with what that person asked for.
- **The app warns when one person could do two things alone that two should do**, when a role is given and not a year later. The pairs, and why, are rows of **Kept apart**. It does not refuse: a small company may have no second person.
- **A boss approves the hours and time off of their own people**, and needs no role for it. Time off says what nobody else can do in those days.
- **Nobody gives a role to themselves**, or more to a role they have. One person who can give roles is always left.
- **Step log** says who did what: for whom, which paper, how much, and when it was really written: by x64base's own clock, kept in UTC and shown in your time zone. It is saved in the same commit as the step, so there is no step without its row. What the bank has already paid is not refused, and the log says that nobody was asked.

**Two lists, and only what both say counts.** x64base's own security (AIF-045, the `USER` commands) holds the people, their passwords, which role each has, who lends one to whom, and what each role may do. Cascade's tables hold the roles too, with what x64base has no place for: the money limits,
the days of the books, and who gave what. Each step signs in to x64base again and asks it. So a role or a right that somebody writes into Cascade's tables by hand gives nobody anything. Giving, lending and taking a role changes both, x64base first.

- **The people are apart from the house's members.** They are in a member list of their own, `data/members` beside this copy of the data. They cannot sign in to the BBS or the SQL server, and nobody here gets a right outside Cascade.
- **Passwords** are in no file, command line or log. The app keeps the one you signed in with in memory, for as long as it runs, and x64base keeps its hash. Microsoft or anybody else is not needed.
- **Whoever gives roles can give a new setup code to anybody who does not**, and could use it themselves. The step log has a row for each code. For somebody who gives roles too, only the owner can.
- **When `data/members` is gone** the app does not start a new one over it: put a backup back (below), or start with a fresh copy of the data.

**The tables are protected in x64base too.** 43 of them ask for a permission whoever changes them, in the app or beside it with x64base's own commands. `USER TABLE SHOW CASCADE_GL_Journal` says so for one.

| Tables | Who may change them |
| --- | --- |
| what each role may do and its limits, the roles, the rights, the pairs kept apart | who gives roles |
| orders, invoices, credits and payments, of customers and of vendors; shipments and goods received | the roles that have a step which writes that table |
| ledger entries and their lines | the roles that have a step which posts |
| stock, lots, movements, counts and transfers; work orders and their materials | the roles that have a step which writes them |
| pay slips, pay periods, payroll taxes | the roles with the payroll steps and the payday |
| employees and their pay rates | who looks after people |
| who has which role, the step log, time cards, work done on an order | anybody signed in |

- **A role gets the tables with its rights.** Change what a role may do, and x64base lets it change the tables of those steps, or no longer. `PROTECTED` and `KEEPS` in `scripts/cascade_rights.py` say which. `OPEN` there has the tables that steps write and that everybody may change. A new step that writes a table in none of them stops with an error, so it cannot be forgotten.
- **The app's window only shows these tables.** Changing one is a step in a menu. That also goes for an employee's phone number, which has no step yet.
- **Still open**, mostly because rows of them are typed by hand in the window: accounts, accounting periods, posting rules, bins, pay rules and deductions, customers, vendors, items, the bank, tax, quotes, requests and plans.
- It starts when the owner sets up sign-in. In a copy from before, **the owner has to sign in once**; until then nobody can do a step.
- **Every program that opens these tables has to know protection**: x64base, the SQL server and the ODBC driver. An older one refuses them, for reading too.

**What it does not stop.** Tables are ordinary files: another program, or an editor, can change or replace them. Anybody can read all of them. **Whoever has the right can also change the rows by hand**, with x64base's commands: who ships goods can write in the ledger, because shipping posts to it, and the limits
and the step log do not see that. Whoever may give roles can change a limit by hand, and anybody signed in can change the step log by hand, because every step of theirs writes to it. Roles also have no begin date in x64base: one that
starts later is there at once, and Cascade holds it back until its day. In the sample the books are in 2026, so a role that ends after five days there ends after five days from today in x64base. Other things it does not do: ask two people for one step, have a limit for each vendor, department or company, or tell somebody by mail that something waits.

The rules are in `scripts/cascade_rights.py`. The other modules call `allowed()` and `two_people()` where they know the amount. The 11 roles, who has them and every limit are made up: **look at them before real use**. In the sample Pavel enters invoices and may pay up to $1,000, but
not the ones they entered.

    python gui/uidef/cascade_roles_test.py <dottalkpp>     who may do what, signing in, refusals, and trying to get around them, in the app and beside it (about 90 seconds)

## Backing up

Protected tables answer only to the member list they were protected with. So the tables and the list are saved together, in one file, and put back together. **Back up** in the Company setup menu does it, for
whoever may set up companies, and the step log says who did. The same without the app, for a scheduled job too:

    python v2/work/backup.py make [folder]       without a folder, in v2/backups
    python v2/work/backup.py check <file>        reads all of it, and says whether it is good
    python v2/work/backup.py restore <file>      close the app first

- **In the file** are all tables, the captions, the member list, and the papers and payroll files. Indexes are not: the launcher makes them again at the next start.
- **It is all of one moment.** No step of the app runs meanwhile. When another program is changing a table, it waits, then refuses and names the table. Every file is read a second time, and if one changed, the copy is made again.
- **A backup that could not be used is refused when it is made**, such as one whose protected tables do not belong to its member list, one that lacks a table of the app, or one with half a member list. `check` asks the same of a file.
- **Putting one back** checks all of it first. No step runs until it is over, and a step that waited meanwhile is not done. What was there is moved to `v2/data.old-<time>`, not deleted. Passwords, roles and limits are then those of that day too: a role that was taken away since is there again.
- **A backup is for the version of the app that made it**, so that version has to be installed, on the same kind of computer (Windows, or Linux). Another one is refused, because the launcher would move it aside and start with new tables. `--anyway` puts it back all the same.
- **Keep the file where nobody else can look, and on another disk.** It holds everybody's pay and the hashes of the passwords, and it is not encrypted. Nothing deletes old backups, and nothing makes one by itself.

The rules are in `../company_kit/backup.py`, for any app that is made this way.

    python gui/uidef/cascade_backup_test.py <dottalkpp>     making one, putting it back, a lost member list, damaged files, and other programs that write meanwhile (about 15 seconds)

**What a stub is.** An empty table with a key and its links to the other tables, and a
tab marked "(stub)". You can add, change and delete rows in it. Nothing else knows about
it: no form does a step with it, no rule checks it, and nothing is posted from it. Its
fields are a first proposal and will change when the module is built.

**V1 is not touched.** `dbf/` stays the sealed 34 tables. The first start builds this app's
own copy in `v2/data/` (git ignores it) from V1's schemas and CSV files. A change to the tables' definitions
makes a new copy and moves the old one aside, as for every house app. The app `cascade` is as it was.

**The books.** Three steps of Purchasing (owner "v1 purchassing post", 2027-01-01), three of Sales, two of Production, two of Material management, two of Payroll, returns and credits, goods between two companies, sales tax and the bank post to the ledger, in the same commit as their papers:

| Step | Debit | Credit | How much |
| --- | --- | --- | --- |
| Goods have come in | 1200 Inventory | 2050 Goods Not Yet Invoiced | what we accepted, at the order's prices |
| Enter a vendor's invoice | 2050 Goods Not Yet Invoiced | 2000 Accounts Payable | what the vendor asks |
| Pay a vendor | 2000 Accounts Payable | 1000 Cash | what we pay |
| Send a customer's goods | 5000 Cost of Goods Sold | 1200 Inventory | the goods at their standard cost |
| Invoice a customer | 1100 Accounts Receivable | 4000 Sales Revenue, and 2200 Sales Tax Owed for the tax | what we ask |
| A customer has paid | 1000 Cash | 1100 Accounts Receivable | what came in |
| Give a work order its parts | 1300 Work In Process | 1200 Inventory | the parts at their standard cost |
| Goods are finished | 1200 Inventory, and 5200 Materials Expense for scrap | 1300 Work In Process, and the rest 5300 Manufacturing Overhead | the pieces at their standard cost, and the parts in them |
| Finish a stock count, or adjust stock | 5400 Stock Differences when there are fewer, 1200 Inventory when there are more | the other one | the difference at standard cost |
| Approve and pay | 5300 Manufacturing Overhead for hours on work orders, 5100 Payroll Expense for other pay, and 5150 Company Payroll Taxes | 1000 Cash for what people get, and 2100 Payroll Taxes Owed for the rest. With a service, all of it 1000 Cash | the pay slips |
| Pay a payroll tax | 2100 Payroll Taxes Owed | 1000 Cash | that tax |
| Returned goods are here | 1200 Inventory, and 5200 Materials Expense for scrap | 5000 Cost of Goods Sold | what they cost when they left |
| Give a customer credit | 4100 Returns and Credits, and 2200 Sales Tax Owed for the tax | 1100 Accounts Receivable | the price they paid, less what we keep |
| A credit is paid back | 1100 Accounts Receivable | 1000 Cash | what we pay |
| Send goods back to a vendor | 2050 Goods Not Yet Invoiced | 1200 Inventory | the goods at the order's prices. Nothing for goods rejected at the door |
| Enter a vendor's credit | 2000 Accounts Payable | 2050 Goods Not Yet Invoiced | what the vendor gives back |
| They paid it back | 1000 Cash | 2000 Accounts Payable | what came in |
| Invoice from a vendor, or a payment or credit either way, in another currency | 5500 Exchange Differences when it is a loss | the same account when it is a gain | what the rate did since the paper before it |
| Goods leave for another company of ours | 1150 Owed by Our Companies | 1200 Inventory | standard cost, in the sender's money |
| They arrive | 1200 Inventory | 2150 Owed to Our Companies | the same cost, in the receiver's money that day |
| Money kept for a customer is paid back | 1100 Accounts Receivable | 1000 Cash | what we pay. Keeping it is part of the payment's own entry, and using it on an invoice posts nothing |
| Pay sales tax over | 2200 Sales Tax Owed | 1000 Cash | what was collected, less what credits gave back |
| A charge of the bank | 5600 Bank Charges | 1000 Cash | what the bank took |
| Interest | 1000 Cash | 4200 Interest Earned | what the bank paid |

Each goes through `GLPOST()` of `scripts/cascade_erp_gl.dts`, so an entry balances, a closed month refuses it, and a refusal leaves the papers as they
were. "Try it, save nothing" shows the entry. Finance has the entries, the months (2026 and 2027) and **Posting rules**, which say which account
each kind of posting uses: change a row there, and the next step uses it. Purchasing, Sales, Production, Material management and Payroll post so far. A standard cost that is changed while a work order is open
makes a difference in account 1300.
Goods come in at the order's price and leave at standard cost, so where the two differ account 1200 keeps the difference: nothing settles it yet.

V2 adds to V1's books accounts 1150, 2050, 2100, 2150, 2200, 4100, 4200, 5150, 5400, 5500 and 5600, and five entries of March 31, 2026: `CATCH-UP` for purchasing, `CATCH-SALES` for sales, `CATCH-MAKE` for production, `CATCH-PAY` for payroll, and `CATCH-BANK`, made-up money of the owners that brings Cash to the $150,000.00 that the sample bank has. V1's books have only some of
them, and the entries add the rest, worked out from V1's own rows, so that **Books and papers** agree from the start. `CATCH-SALES` also takes back the cost of V1's order 1, which was in the books
before it was shipped: it is posted when its goods leave. V1's invoices ask for more than its receiving
rows accepted, so account 2050 starts $4,994.10 on the debit side. Months are closed with `GLCLOSE()`; no form does it yet.

**Seven languages.** The app follows the computer's language and region; Edit, Preferences changes both. The
words are in `words/CASCADE_App_Words`, keyed by the English text and built by `words/cascade_app_words.dts`. They are
machine translations, not checked by a native speaker. A new menu line, tab, field or form shows in English until it
has its six rows there: `house_app_check` lists those as notes, so translations can follow later. What a form answers
after its work, the printed papers and the data stay in English.

**Names.** Plain words of the trade, whoever else uses them: HR, production, material management.
No two-letter module codes, and no table or field named after another vendor's.

**To change it:** edit `tools/cascade_erp/generate_modules.py`, which holds the whole map, then

    python tools/cascade_erp/generate_modules.py --engine <dottalkpp>
    python gui/uidef/cascade_modules_test.py <dottalkpp>     and the other tests above

Everything here but this page and `work/work.py` is written by the first line. A stub that something uses
goes in its `BUILT`, and its input forms in `FORMS`. A new form also needs a row in `STEPS` of `scripts/cascade_rights.py`, which says
who may do it. Tests of other modules sign somebody in with `gui/uidef/cascade_signed_in.py`.
