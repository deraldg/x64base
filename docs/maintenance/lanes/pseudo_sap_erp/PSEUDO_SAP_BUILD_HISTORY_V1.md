# How the pseudo-SAP app and Oregon Rain Forest were built

    status  : review-needed, living record
    lane    : AIF-120 (LabTalk), branches named in each entry
    started : 2026-12-25 by member.ai.claude
    covers  : the pseudo-SAP desktop app, its bicycle data, and Oregon Rain Forest LLC

> "the reasons we have have databases and erp systems in the first place, to build thriving business
> that support workers and investors that make products of value for the community at large."
>
> -- Derald, 2026-12-25

This record is for someone who wants to know why the app is the way it is. Each entry says what was
asked, what was decided and why, what went wrong, what was tested, and the pull request. Oldest first.
**Add an entry with each step, in the same pull request as the step.**

Oregon Rain Forest LLC, its customers and suppliers, and PSAP (PseudoSAP), the ERP firm that serves it,
are fictional. **Not affiliated with or endorsed by SAP SE.** SAP and S/4HANA are trademarks of SAP SE.

What the data holds now: `dottalkpp/data/systems/oregon_rain_forest/README.md`. The app:
`dottalkpp/data/systems/s4style_erp/app/README.md`.

## Who found what

Derald asked for this on 2026-12-25: "credit the ai agent that provide the information that we end up using just like you
(should) credit your self". So it goes back to the start, and each new entry adds to it. The ideas and decisions are
Derald's, and are quoted where they were made. An AI is named here when we used what it gave.

| Who | What we used | When and where | Checked by |
| --- | --- | --- | --- |
| Grok (xAI) | The page with about 150 hours and $900 to $1,200 of materials for a plywood boat; the new wooden boat at $15,000; the seller's site where the $13,670 aluminum boat is listed; the book page that says Hindman's boats carried a builder's plate | 2026-12-25, BBS thread 1014, post 1269 | Claude opened each page |
| Grok (xAI) | The $4,870 price list. It kept the drift boat at $6,400, against Claude's advice at the time | 2026-12-25, a longer answer that Derald passed on | Claude opened the list |
| Codex (OpenAI) | A second count of the drift boat from our own numbers: 47.5 hours and $3,817.39, the same as ours. Two comparisons: a drift boat with its trailer at $11,995, and a wooden boat maker's prices. They changed no number | 2026-12-25, BBS thread 1014, post 1279 | Claude opened the two sellers' pages |
| Claude (Anthropic) | The other sources linked in this record, and every estimate that is marked as ours. The design, the scripts, the data, the tests and the text, with Derald's directions | 2026-12-25, this record | Checks and deliberate errors, as each entry says. Derald reviews the pull requests |

Guesses that Grok and Codex marked as guesses (shop hours and material costs for an aluminum boat) were not used.

## 1. The bicycle data (2026-12-09)

**Asked.** A free ERP test schema with a year of business in it.
**Decided.** 55 tables named as in S/4HANA, filled by a generator that uses made-up rows only, so any
machine can rebuild the same data. SQLite runs the same questions as x64base and shows whether the
answers agree. Later steps lean on that comparison.
**Record.** `dottalkpp/data/systems/s4style_erp/README.md`; the files reached `development` with PR 894.

## 2. The pseudo-SAP app (2026-12-25, PR 933)

**Asked.** "a working prototype like students and cascades using our work and pseudo-sap".
**Decided.** A desktop app over all 55 tables by module, with linked rows, eight live reports, and
editing of master data and orders. It does not post: a new sales order makes no delivery, invoice or
journal entry. Posted documents can only be read on the screens. The app works on its own copy of the
data, so it can never damage the committed set.
**Tested.** On Linux: the app test, and all eight reports gave the same rows in x64base and SQLite.
Derald built and started it on Windows after the merge.

## 3. "Painfully slow" (2026-12-25, PRs 944, 946 and 948)

**Asked.** Derald ran it on Windows: "painfully slow for a c++ app", "reports are the slowest".
**What was wrong.** Three things, all measured on Derald's machine:

| Cause | Fix | Before | After |
| --- | --- | --- | --- |
| Reading a linked list moved every related table for each row (PR 944) | Do not ask for it when a list shows one table | 24.4 s to click a customer | 0.2 s |
| The Windows list redrew for each row added (PR 944) | Draw once, when the rows are in | 4.9 s, order to cash report | 0.6 s |
| Every tab's lists were made at the start (PR 946) | Make them when the tab is first shown | 6.5 s to open | 1.6 s |

PR 948 then let a list keep its rows until its table changes: nine screens revisited went from 2.25 s to
0.76 s together.
**Learned.** The Linux timings had hidden the problem. Time a desktop app on the system its users have.
**Still open.** The very first start takes one to three minutes. Rows that another program adds do not
show until a restart (OI-100).

## 4. From bicycles to boats (2026-12-25)

**Asked.** Keep the bicycle version "for the records and evaluation", and "perhaps we switch industries".
The company had to use bills of material and production runs.
**Decided, step by step.**

- *Not the first idea.* Derald pointed out that every AI would pick the same industries, as a class of
  students picks the same research topics from the same search results. The choice had to be a local one.
- *Outdoor products, then boats.* "Oregon Outdoor Products" was the first name. A real company of that
  name turned up, so it was dropped. Derald chose "Oregon Rain Forest LLC". No exact match was found on
  the web or in Oregon's list of active businesses. That is not a legal check.
- *A true name.* Derald asked if Oregon really has a rain forest. It does, a temperate one, in the
  [Coast Range](https://swap.oregon.gov/ecoregion/coast-range).
- *What it makes.* First "drift boats", then "specialty boats for all oregons waterways, nothing yacht
  size, mostly fishing/rec". The office is in Bend, the plants in Medford and Portland.
- *Who we are.* PSAP, short for PseudoSAP, a firm in Eugene. Students follow an ERP project for a client.
- *What else it sells.* Goods bought and resold: life vests, bottles, canteens. An online store, and
  wholesale to marinas and dealers, fly and tackle shops, river guides, and camp and resort stores.

## 5. Two wooden boats, and the history behind them (2026-12-25)

**Asked.** "the wood boats are our specialty items, brass fittings whatever makes them historically and
cultruraly significant", and "keep the history".
**Decided.** Two, each built to order: a river double-ender in the 1940 style, and a surf dory. Older
styles stay in the history only. No product carries a real builder's name. Each boat gets a numbered brass
builder's plate with its hull number. They are planned for step 5 and are not in the data yet.

The history found, with its sources:

| When | What | Source |
| --- | --- | --- |
| Late 1800s | Dories fish off Cape Kiwanda | [Offbeat Oregon](https://offbeatoregon.com/1909a.cape-kiwanda-dories-563.html) |
| About 1925 | Veltie Pruitt builds a light plank river boat | [Seattle Times](https://archive.seattletimes.com/archive/19990711/2971115/oregon-mans-replicas-trace-evolution-of-classic-riverboat) |
| 1930s and 1940s | Tom Kaarhus is credited as the first to use plywood | [1859 magazine](https://www.1859oregonmagazine.com/outdoors/the-oregon-drift-boat) |
| 1940 | Woodie Hindman builds a double-ender, 14 ft long | Seattle Times, as above; [book excerpt](https://www.riverstouch.com/OldScow.htm) |
| 1946 or 1948 | Hindman adds a small transom, which gives the modern drift boat | The book says 1946, 1859 magazine says 1948 |
| About 1960 | The first square-stern dory at Cape Kiwanda | Offbeat Oregon, as above |

**What we do not know.** No source found says which metal fittings the 1940s river boats carried. Brass
was [popular on freshwater boats](https://acbs.org/the-history-and-evolution-of-metal-fasteners-in-boatbuilding/)
in the 1700s and 1800s. Hindman's boats did carry a builder's plate; Grok found that page. The brass is our style choice.

## 6. Kept to what a small shop would do (2026-12-25)

**Asked.** "ok drop unrealist ideas".
**Decided.** Five cuts: no aluminum ocean dory beside the wooden one; motors from a US distributor in 30
days, not from overseas; the jet sled for fresh water only; no sales to public agencies; an office of 7
people, not 11. These are judgments about a shop of about 20 people. No source states them.

## 7. The drift boat's first year (2026-12-25, PR 952)

**Decided.** The new company gets its own folder and imports the bicycle scripts. Not one bicycle file
changes, and its 55 table fingerprints were rebuilt and are the same. The year runs forward day by day from a
counted opening stock. A missing part makes a boat late; stock never goes below zero. The bicycle data avoids
the question by opening with more stock than it needs.
**Went wrong.** One of 27 questions gave two answers. The question was at fault: SQLite divided whole
numbers and dropped the fraction. The x64base answer was right.
**Tested (Linux).** 32 checks on seven random years; 27 of 27 answers match.

## 8. Deposits, options, hull numbers, the online store (2026-12-25, PR 953)

**Decided.** A boat order takes a 30% deposit, which stays a debt to the customer until the invoice. No run
opens before it is paid. Hull numbers have the federal 12-character form, with a builder code that starts
with a zero so that it does not read as a real one.
**Went wrong.** Eight of 90 boats were never delivered. The weekly buyer looked at the season and ignored
runs already waiting, so a batch could wait months for its parts. Fixed, and a check now fails if a run
waits more than six weeks.
**Tested (Linux).** 42 checks on seven random years; 31 of 31 answers match; eight deliberate errors in the
data were each caught.

## 9. What should a boat cost? (2026-12-25)

**Asked.** "you can ask other ai agents to help you research through the bbs". Grok answered on the board
and later in more detail, and found all four links below. Claude found the trailer prices on the same two makers' pages.
The answers were treated as leads, and Claude opened each link that mattered. Codex answered last, with a second count of our own
numbers and two more boats to compare. "Who found what" above has the details.

| Thing | Our first figure | What real sources say | Now |
| --- | --- | --- | --- |
| 16 ft aluminum drift boat | $6,400 | [$4,870](https://www.willieboats.com/wp-content/uploads/2015/07/Drift-Boat-Pricing-1-22-a.pdf) on a January 2022 list, no trailer or oarlocks. [$13,670](https://kofflerboats.com/all-inventory/drift-boat-inventory/) for a new 2023 one, with trailer | $6,400, unchanged |
| Its trailer | $4,600, bought at $3,700 | About $2,750 to $3,250 from the same two makers | $3,000, bought at $2,400 (our estimate) |
| Wooden river boat | 16 ft, 100 hours, $12,500 | The first one was 14 ft. [About 150 hours](https://driftboatplans.com/materialsinfo) from plans. A 16 ft one is [listed at $15,000](https://www.woodenboat.com/boats-for-sale/brand-new-16-wooden-drift-boat) | 14 ft, 150 hours, $14,000 (step 5) |

**A correction to ourselves.** With only the $13,670 boat in hand, the first advice to Derald was to raise the
drift boat to about $9,900. The second price list showed that $6,400 was believable. The advice was
withdrawn before it was used.

**The trailer, as a business lesson.** Our $4,600 was a guess, and customers could have bought the same
trailer elsewhere for a third less. Lowering only the price would have been worse. At $3,000 with a $3,700
purchase cost, each trailer loses $700. We built that year too: 78 trailers invoiced, $54,600 lost on them,
and the company's profit falls from $128,909 to $27,509. **Every bookkeeping check still passed.** Balanced
books do not say that a price is right. So the cost came down with the price: $2,400 keeps the margin we had,
about 20%. It is an estimate; a real company would have to find a supplier who sells at that.

## 10. Two more boats, a second plant, and wholesale (2026-12-25, branch `claude/oregon-rain-forest-wholesale`)

**Asked.** "continue and document as we go", and "keep track of how we are building this app", which began
this record.
**Decided.**

- *The bay skiff's two builds differ in one line*, the freshwater or saltwater kit. Magnesium anodes suit
  fresh water and [aluminum ones salt](https://www.fisheriessupply.com/understanding-sacrificial-anodes).
  Two bills of material make "which boat went out with which anodes?" a question the data can answer.
- *The truck comes now, not in step 5.* The skiff needs benches, and Medford makes them. A weekly truck takes
  them to Portland as one document with a line out and a line in, movement type 301.
- *Dealers buy boats alone*, 15% below list. Shops, guides and camp stores buy goods, 30% below. Both
  discounts are estimates.
- *Credit limits stop orders.* An order that would take a buyer over the limit waits and goes ahead when
  older invoices are paid. The order carries the answer in `VBAK.CMGST`: A passed, B blocked, D released.
  The limit is in `UKMBP_CMS_SGM`. The table and the status codes were found in public SAP material. The
  table's three field names are from general knowledge and were **not** found in a source.
- *Office cost follows sales.* The three boats carry 60% of the plan's office pay and overhead, about their
  share of planned sales. The jet sled and the wooden boats will carry the rest.

- *Build sheets.* Derald asked for "bom inventory and build processes". `BUILD_SHEETS.md` in the data folder
  lists each boat's parts, stock and steps, and says where each step is done. A script writes it from the
  same facts as the data, so the two cannot drift apart. The jet sled and the wooden boats are in the company
  plan and get their sheets in step 5.
- *Our own words.* Derald wants a different name from SAP's for terms such as routing and work center. The
  words are not chosen yet. They are kept in one list, `WORDS` in `orf_company.py`.
  (Section 11 replaced this.)

**Went wrong.**

- One cost center was named "Medford final assembly", 22 letters in a field of 20. SQLite took it. x64base
  refused the whole table, and one comparison came back empty. That is how it was found. A check now measures
  every text against its field.
- The first version of the credit check missed an order wrongly marked as passed. A deliberate error showed it,
  and the check was made stricter.

**Tested (Linux).** 52 checks on seven random years; 36 of 36 answers match; 15 deliberate errors were each
caught. All 61 tables were also built with their indexes (CDX
over LMDB). The engine build used for steps 2 and 3 had no index support, so indexes were not tested there.
**What the year shows.** 193 boats delivered, 31 of 172 boat orders late. Five of those had first been held
for credit: Holvane Lake Marina ordered $37,867 of boats while it still owed for others, against a limit
of $40,000, and got them in August instead of May. Its smaller orders fitted and went ahead. A credit
manager would have picked up the phone, which is a good question for a class.

## 11. The Erg, the BOM, and our own names (2026-12-25, branch `claude/oregon-rain-forest-erg`)

**Asked.** "work center -- that is the word i am working about / a place / a process / input and output /
assembly / object --- / erg object". Then: "what common things do work centers have and build on it". And: "we are
not copying sap , we are free to be better in someways they have a 1/2 a century of legacy to support".
And: "boms have to be an object too --- are they not".

**The name.** Erg is Derald's idea. The erg is the physics unit of work, from the Greek
[ergon, "work"](https://www.merriam-webster.com/dictionary/erg).

**Decided.**

- *An Erg is an object, not a label.* Every one has a place, a kind of work, spots for jobs, open hours, a skill,
  tools and a cost center. Each step says what it takes in and what it hands on, so a boat is a chain of Ergs. The
  drift boat's hull goes through cutting (6 hours), welding (22) and inspection (2).
  SAP's [work center](https://learning.sap.com/courses/exploring-basic-data-for-manufacturing-and-product-management-in-sap-s-4hana/creating-work-centers)
  gave us the list to start from. The named output of each step is ours.
- *Left out for now:* setup time, scrap and breakdowns. A 20-person shop would not track them on its first day.
- *Our own plain table names, one area at a time*, each in its own pull request: production, parts and stock,
  buying, customers and sales, the books, then the company's places. The bicycle version keeps SAP's names, for the
  record and to compare.
- *Each fact once.* Production's 13 tables became 7. SAP keeps the parts list and the steps in
  separate objects, each with its own header and link table. Here both belong to one BOM.
- *A BOM is an object too.* It has an output, a plant, a version with a first day, lines and steps. Each line names
  the step that takes the part in, so an Erg's inputs come from the BOM and are never stored twice. A run keeps the
  version it was built from. `orf_bom.py` answers what a BOM costs and weighs, what to make and buy for ten boats
  after what is on the shelf, and where a part is used.
- *The map to SAP is run, not only written.* `orf_sap_map.py` makes SAP's production tables from ours in memory, and
  the bicycle version's checks run on them without a change. `SAP_NAMES.md` is the same map for students.

**Went wrong.** The first version of the Erg was built SAP's way, with two tables of our own beside SAP's. It passed
its checks, and was then replaced by the tables above when the names were decided. The BOM tables were first called builds,
and became BOMs when Derald asked for that object. In the rewrite, a new list was
called `build`, a name the order code already used, and the generator stopped at once.

Adding up the parts showed that our typed boat weights were off: the bay skiff is about 776 lb by its BOM and 890 lb
by our first guess, the lake boat 366 against 330, the drift boat 449 against 440. All are estimates. They are left as
they are here, and get settled when parts and stock move, because then the weight is stored once.

**Tested (Linux).** 62 checks on seven random years. 41 of 41 answers match SQLite. All 55 tables were built with
their indexes. 18 deliberate errors in the production tables were each caught. The year itself did not change: read
through the map, only key numbers, names and default values differ from the year before the move, and the profit is
still $128,909.
**What the year shows.** Portland's one welding spot is full in November (162 hours of work, 160 open). Medford's two
are never more than about three quarters full. The jet sled comes to Portland next, so it needs a second spot there.

## 12. The books (2026-12-25, branch `claude/orf-books`)

**Asked.** "we need the books". Read as: the company's accounts, made from the journal it already has.
**Decided.**

- *Statements first, new accounts second.* The journal already held a balanced year that nobody could read. Now
  `BOOKS.md` shows profit and loss, the balance sheet, cash by month and every account, in plain words. It opens
  with what the numbers say to workers, owners, customers and the person running the shop, because that is the reason
  given at the top of this record.
- *Every number can be followed.* A statement line is a list of accounts, and `orf_books.py --line "Sales"` lists its
  entries. An account that has no line stops the script, so a new one cannot be left out by accident.
- *Nothing in the data changed.* The script only reads. What is missing goes into `BOOKS_PLAN.md`, with our
  estimates marked, 19 new or changed accounts, and names for the four tables when their turn comes.

**What the books show.** Profit is $128,909, but the bank grew by $269,067. The rest comes from using up stock, bills not
paid yet and sales tax never sent to the states. Six months of the year lose money. With the missing costs added, our
estimate is a profit near $65,000. That holds only if the $35 an hour already covers payroll taxes and benefits. If it
were the pay alone, the shop would lose money. Derald was asked, and chose the full cost: a worker is paid about $25.70,
close to the middle wage for US welders.

**Went wrong.** The first stock check added the four stock accounts together, so a deliberate error between two of
them was missed. It now checks each account. One question took x64base 94 seconds: finding the other side of each bank
line, with the year before the entry number in the join. With the entry number first it takes 0.1 seconds. The
answer was the same both ways.

**Tested (Linux).** 19 checks on seven random years, among them that sales match the invoices, stock matches the shelf and labor
matches the hours reported. 17 deliberate errors in the data are each caught. 27 of 27 answers match between
x64base and SQLite.
**Credit.** Claude (Anthropic) wrote the statements and found the wage and tax sources. Grok (xAI) researched the prices
behind the sales figures (section 9). Derald decided what the $35 means, and asked that each AI be credited for the
information we use. The full list: `BOOKS_PLAN.md`, section 5.

## 13. People and pay (2026-12-25, branch `claude/orf-people`)

**Asked.** "hr and payroll".
**Decided.**

- *People first, then pay.* The year had labor hours but nobody who worked them. Now 14 made-up people have jobs, bosses
  and skills, and each finished step of a run names who did it. The minutes stay where they were, on the step.
- *Pay comes from time cards.* Work, extra hours, holidays, vacation and sick time become pay slips twice a month, and
  each pay run is one journal entry. This replaces one flat wage amount a month.
- *Real 2025 tax rates, each with its source,* kept as data in `PAYRULES`, so a class can change one and pay everyone again.
  Injury and health insurance are our estimates.
- *$35 stays the full cost of an hour* that boats are charged (section 12), so no boat's cost moved.
- *Pay sits in tables of its own,* apart from who people are. `PEOPLE.md` says who may see what, and shows how a cost
  center with one person in it gives that person's pay away.
- *No Social Security numbers, bank numbers, birth dates or addresses,* not even invented ones.

**What it shows.** People cost $845,864 a year, $16,864 more than the flat amount, and the year's profit is $112,045
instead of $128,909. The builders are paid for time that no boat uses, so an hour of building costs the shop nearer $39 than $35.

**Went wrong.**

- The first roster could not build the year. With people trained for one or two Ergs, a week of vacation left nobody to weld,
  or nobody allowed to check the weld. Two builders learned to weld, and the Portland warehouse lead became an inspector.
- Vacation weeks were first typed in as dates. Other random years broke them. Now builders ask for weeks, and a week is
  granted when the others can cover the work.
- One builder first came out at 63 hours in a week. Oregon's limit in a factory is 55 without written consent. The plan now stops at 54.
- A document type of six letters did not fit its field of five. The text-length check from section 10 caught it.

**Tested (Linux).** 74 checks on 13 random years, among them that each person's work fits in the hours on their cards, that nobody
checked their own weld, that percent taxes come out the same when worked out again for the year, and that Oregon's own
worked example gives Oregon's answer. 14 deliberate errors were each caught. All 63 tables load with their indexes, and x64base and
SQLite agree on 49 of 49 questions about the company and 31 of 31 about the books. **Not yet run on Windows.**

**Credit.** Research, estimates, scripts and text: Claude, an AI model made by Anthropic (`member.ai.claude`). The $25.69 and the
account numbers came from Claude's work in section 12. Derald asked, on the same day, that AI agents be credited for the information
we use; `PEOPLE.md` ends with who made what, and how the official sources were read.

## 14. The loop: one boat from order to payment (2026-12-25, branch `claude/oregon-rain-forest-loop`)

**Asked.** Claude proposed a running loop: "take an order for a drift boat, collect the deposit, check the parts, run it
through the Ergs, deliver it and get paid. Everything else on the list can plug into that loop." Derald answered: "how do we
link them? pointers , routers, steps, recipies, cookbooks?" It was read as a yes with a question in it.
**Decided.**

- *The company runs now.* Until here the data was the record of a year. `orf_loop.py` does the next piece of work, and
  stock and the books change.
- *Links are keys, not positions.* A key is a number with an index, so it stays right when rows move. The order's number is on
  its deposit, traveler, delivery, invoice and payment. The traveler's number is on every part, hour, builder and hull number.
- *Recipe, cookbook, traveler.* A recipe is a BOM with its steps. The cookbook is all of them. A traveler is one recipe being
  made for one order, named after the paper that goes through a shop with the job. Recipe and cookbook are Derald's words. Traveler is
  Claude's proposal and Derald's to change.
- *Parts leave the shelf at the step that takes them in.* The generated year takes them all at the start.
- *All or nothing.* Each step writes to as many as nine tables in one engine transaction.
- *On a copy.* The loop works in `live/`. The year 2025 stays as it was made, and nothing can be dated in it, because its hours are paid.
- *A command first.* Our app framework can show these tables, but its screens change one table at a time and have no button for
  a step like this. That comes with the app screens.

**Went wrong.**

- **The engine saves a broken transaction.** When a statement in a script fails, the engine reports it, goes on, and commits the
  rest. `STOP_ON_ERROR` does not stop it. So the loop rehearses every step first, rolls it back, and counts the rows of each
  statement. It writes only if every count is right. The engine itself was not changed.
- The second boat stopped because the shop had run out of eyes for the bow. The year's purchases were still on the way and nothing
  could bring them in. So "a purchase arrives" became a step too, and the parts check names the purchase to wait for.
- One of the bicycle version's checks took a boat that was between two steps for a mistake. It now looks at the last planned step.
- Steps were first dated December 31, 2025, and the people checks found builders working hours that were not on their time cards.
  That is why the paid year is now closed.

**Tested (Linux).** 66 tests. After every step for two new boats, one with sales tax, and after finishing the three boat orders the year left
open, one of them in Portland, all 74 checks of the year hold. 27 steps out of turn are refused and change nothing. The loop's journal
entries use the same accounts, sides and links as the year's. The same two boats were run in x64base and in SQLite, and all 63 tables
came out the same. A deliberately wrong statement in x64base left nothing behind. **Not yet run on Windows.**

**Credit.** Design, scripts, tests and text: Claude (Anthropic). The question of how to link things, and the words recipe and
cookbook, are Derald's.

## 15. Real prices (2026-12-25, branch `claude/orf-real-prices`)

**Asked.** "get somebody (one of the ai's) started looking for realistic prices for what we buy and what we sell, we can continue with our
best guesses and then fix anything that comes back we were too wild on".
**Decided.** Another Claude thread compared our numbers with real sellers, and these were too far off. The suggested numbers are
Claude's judgments from the sources. Derald has not commented on them one by one.

| Thing | Was | Now | What real sellers ask |
| --- | --- | --- | --- |
| Bay skiff, fresh / salt | $14,500 / $14,850 | $17,500 / $17,850 | A bare 16 ft open hull is [$21,999](https://www.wooldridgeboats.com/models/alaskan-lt/). An 18 ft one with motor and trailer is [$38,635](https://www.coosbaymarine.com/--inventory?make=klamath+boats), about $26,000 bare |
| Lake boat | $5,900 | $7,000 | With trailer and no motor, a 12 ft is [$7,529 and a 15 ft $11,082](https://www.coosbaymarine.com/--inventory?make=klamath+boats) |
| 60 hp motor | $10,300, bought at $8,600 | $9,300, bought at $7,700 | [$10,380 list](https://yamahaoutboards.com/getmedia/88ab70ad-2f50-48e0-afbc-fd4a7611f8b8/PY27_Consumer_Dealer_Price_List_EFF_July_1_2026_FEB_2026_WEB.pdf); [$9,640 list and $8,869 on sale](https://www.boatspecialists.com/mercury-60hp-efi-outboard-60elhpt/) |
| 9.9 hp motor | $3,900, bought at $3,250 | $3,400, bought at $2,800 | [$3,690 list](https://yamahaoutboards.com/getmedia/88ab70ad-2f50-48e0-afbc-fd4a7611f8b8/PY27_Consumer_Dealer_Price_List_EFF_July_1_2026_FEB_2026_WEB.pdf); [$3,385](https://onlineoutboards.com/products/2022-honda-9-9-hp-bfp10d3lht-outboard-motor) |
| Skiff trailer | $3,800, bought at $3,050 | $3,000, bought at $2,450 | [$2,400 to $3,300](https://ezloadertrailers411.com/shop/galvanized-boat-trailers/) |
| Anchor system | $480 | $700 | About $760 from [one maker's parts](https://www.willieboats.com/wp-content/uploads/2015/07/Drift-Boat-Pricing-2-1-23-4.pdf) |
| 30 lb anchor, bought | $62 | $95 | [$140](https://letemrun.com/products/30-lb-lead-pyramid-drift-boat-anchor) retail |

- *What we pay is still an estimate,* about 20% under real list prices. Shops do not publish it.
- *The hull plate now has a name.* 5052 sheet costs [$3.40 to $3.68 a pound](https://www.materialpricebook.com/prices/aluminum/5052/sheet/0.125)
  by one site's estimate, so our $3.40 fits. Alloy 5086 would be about [$6.05](https://www.materialpricebook.com/prices/aluminum/5086/sheet).
- *Kept:* the drift boat at $6,400 and its trailer at $3,000. More real drift boats cost more than ours than less.
- *Dealers' credit limits went up by a fifth,* so that each still covers about as many boats as before.

**What it shows.** The year's profit goes from $112,045 to $305,009. **That does not mean a shop would earn it.** Our year sells the same number of boats at
any price, and real customers would not. The books also still leave out equipment, a loan, a warranty and business tax. How many boats would we lose at
the higher price before we were worse off? That is a question for a class.

**Went wrong.** With the new prices and the old credit limits, one of seven random years stopped: nobody in Portland had time to fit a boat. More
dealer orders had been held for credit, and that moved the work into October. Raising the limits with the prices fixed it. The test of the loop had pointed at one purchase
by its number, and in the new year that one had already arrived. It now looks for one that has not.

**Tested (Linux).** 74 checks on 13 random years. 66 of 66 tests of the loop. x64base and SQLite agree on 49 of 49 questions about the company
and 31 of 31 about the books. **Not yet run on Windows.**

**Credit.** Claude (Anthropic) found and opened the sources in this table, and made the suggested numbers. Codex (OpenAI) found the $11,995 drift boat with its
trailer and the wooden boat maker. Grok (xAI) found the seller with the $13,670 drift boat and the $15,000 wooden boat. Those supported numbers we kept.
All the links, with what was not found: [real prices against our guesses](https://claude.ai/artifact/6dAZkEPr1bohFWwDiQC7Gh).

## 16. The first four gaps in the books (2026-12-25, branch `claude/orf-books-first-four`)

**Asked.** "we need the books". The plan for the books (`BOOKS_PLAN.md`) lists what is missing. These are the first four, which only
correct what is already there.
**Decided.**

- *An unfinished boat is something we own.* At each month end, what went into the runs that are still open moves to a new account,
  unfinished boats (SAP calls it work in process). It comes off when the run is done. The loop does the same.
- *Sales tax goes to the states.* Until now it was collected all year and never sent. Now each state gets it when it wants it:

| State | One return covers | Due | Why |
| --- | --- | --- | --- |
| Washington | A month | The 25th of the next month | [From $4,801 of tax a year](https://dor.wa.gov/file-pay-taxes/filing-frequencies-due-dates). We collected about $22,400 |
| Idaho | A month | The 20th of the next month | [The usual rule](https://tax.idaho.gov/taxes/sales-use/stfiling/). Quarterly is for less than $750 a quarter |
| California | A quarter | The last day of the next month | [The quarterly dates](https://cdtfa.ca.gov/taxes-and-fees/sales-use-tax-returns-filing-dates.htm). Monthly prepayments start at [about $17,000 a month](https://www.cdtfa.ca.gov/services/make-a-prepayment.htm) |

  The dates are real. The tax rates are still round samples. This is not tax advice.
- *The owners' money is in one account.* It sat in two, one of them named after a stock count.
- *Profit from earlier years is kept apart from it.* We assumed that the owners put in $250,000. The other $323,753 they had in the company
  on January 1 is then profit from earlier years.

**What it shows.** Profit goes from $305,009 to $313,809, because $8,800 of parts in five open runs is no longer counted as used up. The
months move more than the year: January loses $68,037 instead of $86,044, because work begun in one month and finished in the next no
longer falls in the wrong one. The states got $37,550. Paying them changes cash and not profit: that money was never ours.

**Tested (Linux).** 76 checks on 13 random years, two of them new: unfinished boats match the open runs, and each state got its tax in
full and on time. 20 of 20 checks of the books. 66 of 66 tests of the loop, which also finishes boats that the year left open. x64base
and SQLite agree on 49 of 49 questions about the company and 33 of 33 about the books. No stock, order, boat or
pay slip changed: only the journal and its accounts did. **Not yet run on Windows.**

**Credit.** Claude (Anthropic) in both threads: the books thread listed the gaps and named the accounts, and the design thread wrote the
entries and checks and looked up the due dates. Derald asked for the books.

## 17. The sales catalog (2026-12-25, branch `claude/orf-catalog`)

**Asked.** "I want a sales catalog with images of our products", built so it can be reproduced "like our website and manual".

**Decided.**
- *Same shape as the manual.* A manifest (`catalog/catalog.yaml`), a builder (`orf_catalog.py`), a page in HTML, a PDF
  printed by Chromium, and a `--check` that says when it is out of date. The manual goes through Markdown and pandoc; a catalog page
  is a layout, so this one is written straight to HTML.
- *The catalog holds no facts.* Names, weights, parts, prices and what fits what are read from `orf_company.py`. A promise
  such as "foot brace" is tied to a part number, and the build stops if that part is not in the boat's BOM.
- *Pictures are drawn by a script.* Photos would have shown somebody else's boats, and a picture generator would not draw the same
  boat twice. So each product is a 3D model in Python, and a small renderer gives it sun, shadow and water.
- *The planned boats are in it.* The jet sled is marked "Coming next" and the wooden boats "Built to order", at planned prices. The sled's is $24,000,
  from the same look at real sellers as section 15; the plan had said $18,000.

**Went wrong.** The first water was so rough that it looked like stone, and the sun stood behind the boats. The water also showed
inside the hulls, because a boat sits lower than the lake around it. The first oar set had two oars; the data says two and a spare.

**Tested (Linux).** All 22 pictures were drawn twice and came out the same, byte for byte. The page was built twice, the same. No text
runs off any of the 14 pages. Five deliberate mistakes were each caught: a changed price, a part taken out of a BOM, a priced item
missing from the catalog, a changed model, and an edited picture. Not yet run on Windows.

**Who did what.** Claude (Opus 5.6) wrote the words, the models, the renderer and the builder.

## 18. What it costs to have a shop (2026-12-25, branch `claude/orf-books-shop-costs`)

**Asked.** "we need the books". This is the second table of `BOOKS_PLAN.md`: costs that every real shop has and ours left out.
**Decided.** All the numbers are estimates with no source, made by the books thread. The design thread added the list of machines and the loan's
seven years.

- *Equipment.* Nine items worth $260,000 on January 1, from the plate shears to the truck. They are in a table of our own, `EQUIPMENT`, because a shop needs to
  know what it owns, where it stands and how long it will last. Each wears out evenly over 10 years, charged to the place that uses it. No cash moves.
- *A bank loan.* $150,000 at 8%, paid back over seven years. Each month's $2,337.93 is part interest and part paying back. Only the interest is a cost.
- *PSAP's fee.* $2,000 a month. The client had never paid its ERP service.
- *Warranty.* When a boat is invoiced, 1% of its price is set aside for repairs that may come. The running loop does it too. The data
  has no repairs yet, so the amount only grows.

**What it shows.** Profit goes from $313,809 to $235,321. The bank still grew by $359,578. Cash and profit are different things: wear costs
profit and no cash, and paying back a loan costs cash and no profit. Oregon's business tax, about $3,900, is the next thing missing.

**Tested (Linux).** 79 checks on 13 random years, three of them new: equipment and its wear, the loan month by month, and the warranty share of each boat
invoice. 20 of 20 checks of the books. 66 of 66 tests of the loop. x64base and SQLite agree on 49 of 49 questions about the company and
40 of 40 about the books. No stock, order, boat or pay slip changed. **Not yet run on Windows.**

**Credit.** Claude (Anthropic) in both threads: the books thread made the estimates and warned which entries are easy to get wrong, and the design
thread wrote the table, entries and checks.

## 19. The first Windows run, and Oregon's business tax (2026-12-26, branch `claude/orf-oregon-tax`)

**The first Windows run.** Derald ran `run_orf.ps1` on the evening of 2026-12-25 (Pacific time), at development `1ee59e44bd`, right after building
x64base there. It had the year up to section 17, so without equipment, the loan and warranty. Everything passed:

| Step | Result | Seconds |
| --- | --- | ---: |
| Build sheets, catalog, map to SAP | Up to date | 0.5 |
| Generate the year | The same 75,149 rows in 63 tables as on Linux | 2.7 |
| Checks of the data | 76 of 76 | 7.9 |
| People and pay | 12 of 12 | 0.4 |
| Books | 20 of 20 | 0.4 |
| Feeds | Written | 0.8 |
| Build the x64 tables with their indexes | No line to read in the transcript | 7.4 |
| Questions about the company, x64base against SQLite | 49 of 49 | 5.4 |
| Questions about the books, x64base against SQLite | 33 of 33 | 13.5 |

One question, parts and hours in unfinished builds, took SQLite 7.2 seconds and x64base 0.6. For each entry it looked for another entry of the same run. The
x64 tables have an index on the run and our SQLite file has none, so SQLite read the whole journal each time. The question is now asked as a
list, and SQLite needs about 5 milliseconds. It was the way we asked, and says nothing about which of the two is faster.

**A gap in the engine is closed.** Section 14 says that a script could save half a transaction. PR 970, from another thread, fixed that in the engine: `COMMIT` in a
script now refuses after a failed line. The loop still rehearses each step, because a statement that matches no row is not a failure to the engine.

**Oregon's business tax.** The last tax in `BOOKS_PLAN.md`. Oregon asks [$250 plus 0.57%](https://www.oregon.gov/dor/programs/businesses/Pages/corporate-activity-tax.aspx)
of Oregon sales over $1 million, after subtracting 35% of the larger of labor and cost of goods. Ours is $3,856. Under $5,000 nothing is due during the year, so it is
booked on the last day and owed until April 15. We subtract only Oregon's share of the cost. That is our simple reading of the rule, and not tax advice.

**What it shows.** Profit goes from $235,321 to $231,465. The tax is on sales, not on profit: a shop that lost money would owe it too.

**Tested (Linux).** 80 checks on 13 random years, one of them new. 20 of 20 checks of the books. 66 of 66 tests of the loop, on an engine that has PR 970. x64base and
SQLite agree on 49 of 49 questions about the company and 42 of 42 about the books. **The tax and section 18 have not been run on Windows.**

**What went wrong after that run.** `run_orf.ps1` wrote its reports over three files that git keeps, so Derald's next `Sync-Development.ps1` stopped. A run
now writes only to `y2025`, which git ignores, and says whether its rows are the same as the recorded ones. The kept files moved to `recorded/`, and only
`run_orf.ps1 -Record` changes them. The changed script has not been run on Windows yet; its Python part was tested on Linux.

**Credit.** Derald ran it on Windows, and found that the run blocked the sync. Claude (Anthropic) wrote the tax entry and its check; the books thread, also Claude, found the rule.

## 20. Parts and stock, in our own names (2026-12-26, branch `claude/orf-parts-names`)

**Asked.** Derald decided on 2026-12-25 to move to our own names, one area at a time. Production went first (section 11). This is the second area.

**Built.** Eight SAP-style tables became five:

| Ours | Holds | Was |
| --- | --- | --- |
| `PARTS` | Everything we buy, make or sell | `MARA`, `MAKT` |
| `STOCK` | One part at one plant | `MARC`, `MARD`, `MBEW` |
| `MOVES` | A part going on or off the shelf | `MATDOC` |
| `PLANTS`, `PLACES` | Where we build, and where stock is kept | `T001W`, `T001L` |

**Decided, and why.** Claude chose the names and put them in the company plan first.

- *A move says what happened.* `BOUGHT` and `BUILT` were both 101 in SAP's codes. Quantity and value carry a plus or a minus, so adding up a part's
  moves gives its stock.
- *One row for a part in a plant.* SAP allows several storage places and prices there. We have one of each, so three tables only repeated the key.
- *Weights come from the parts.* Typed weights had drifted from the BOMs: the bay skiff said 890 lb and its parts add up to about 775, the lake boat 330
  against 366, the drift boat 440 against 449. Now only bought parts have a typed weight, and the catalog shows the new numbers.
- *Two fields of the plan's list were left out.* The buyer was always the same, and the booking group follows from the part's kind.
- *The point to make more* is stored now (`KEEP_MIN`). It was only in the script before.

**What went wrong.** The question about stock value by kind gave 42,649.45 in SQLite and 42,650.25 in x64base. x64base was right, and `BOOKS.md` agrees with it.
SQLite had stored whole amounts as integers, and dividing two integers there drops the cents. The question now multiplies by 1.0 first.

**Tested (Linux).** `orf_sap_map.py` builds the eight old tables back from the five new ones. For the year they equal the old tables row by row, except for the 11
weights. No other table changed, and profit is the same, $231,465. 84 checks on 13 random years, four of them new. 20 of 20 checks of the books. 66 of 66 tests of the loop.
x64base and SQLite agree on 52 of 52 questions about the company and 42 of 42 about the books. **Not yet run on Windows.**

**Credit.** Claude (Anthropic) chose the names and wrote the change. The purpose, plain names of our own, is Derald's.

## 21. The company and its tables, drawn (2026-12-26, branch `claude/orf-diagrams`)

**Asked.** Derald: "let's make this look real - entity relationship diagram, company_business structure".

**Built.** `diagrams/index.html`, a set of twelve sheets: how the company is put together, who works here and for whom, who we buy from and sell to in dollars, the
heart of the data (24 tables an order touches), and eight sheets that hold all 61 tables with every field. `orf_diagrams.py` draws it.

**Decided, and why.**

- *Drawn from the schema and the year, not by hand*, because tables are still being renamed. A new or renamed table stops the script until it has a place, and
  `run_orf.ps1` stops if the sheets are out of date.
- *One area on each sheet.* All 61 tables on one drawing could not be read. A link to a table on another sheet is a note with that sheet's number.
- *Two kinds of line.* Solid lines are links the schema declares. Dashed ones are not declared, but the data follows them.
- *Our own line finder* (`orf_drawing.py`), so the build needs nothing installed.

**Found.** 38 links are followed in every row that uses them and are not declared, such as `PEOPLE.COSTCENTER` to `CSKS`. `PAYRULES.ACCOUNT` holds 6-digit account numbers
where `SKA1` holds 10, so those two do not join as they are. Neither was changed.

**Tested (Linux).** Every link was checked against every row of the year. The same file comes out of Python 3.11, 3.12 and 3.13. A wrong cost center and a table without a
place each stopped the script. The invoices add up to the sales on sheet 3. **Not yet run on Windows.**

**Credit.** Claude (Anthropic) drew the sheets and wrote the scripts. The company, the Erg and the plain names are Derald's.

## 22. Buying, in our own names (2026-12-26, branch `claude/orf-buying-names`)

**Asked.** The third area of the move Derald decided on 2026-12-25 (sections 11 and 20).

**Built.** Twelve SAP-style tables became six:

| Ours | Holds | Was |
| --- | --- | --- |
| `SUPPLIERS` | Who we buy from | `LFA1`, `LFB1`, `LFM1`, and the suppliers in `BUT000` |
| `OFFERS` | What a supplier sells us, for how much and how soon | `EINA`, `EINE` |
| `PURCHASES`, `PURCH_LINES` | What we asked for and ordered | `EBAN`, `EKKO`, `EKPO`, `EKET` |
| `BILLS`, `BILL_LINES` | What the supplier asks us to pay | `RBKP`, `RSEG` |
| (none) | Worked out from `MOVES` and `BILL_LINES` | `EKBE` |

**Decided, and why.** Claude chose the names.

- *Asking and ordering are one purchase.* SAP writes a requisition, then a purchase order that repeats it. In a shop this size it is one paper that gets a second
  date: `ASKED`, then `ORDERED`, which stays empty until someone orders.
- *What arrived is not copied.* SAP keeps the received quantity on the schedule line and again in the purchase history. Here it is the purchase's moves onto
  the shelf, so the two can never disagree.
- *A bill's total is the sum of its lines*, and a check compares it with the books.
- *A bill says who sent it*, although the purchase names the supplier too. They are two separate facts, and a bill from someone we did not buy from is worth catching.
- *How long a supplier needs* moved from `STOCK` to `OFFERS`, because it depends on the supplier.
- *Bill* is what a supplier sends us, and *invoice* stays the word for what we send a customer.

The journal keeps SAP's field names until the books move, so a purchase's line is 1 in `PURCH_LINES` and still 00010 in `ACDOCA`.

**Tested (Linux).** `orf_sap_map.py` builds the 12 old tables, and the old business partners, back from the new ones. For the year they equal the old tables row by row. No journal line
changed, and profit is the same, $231,465. 87 checks on 13 random years: five are new, and two that asked for the old tables are gone. Eight data errors made on purpose, such as a bill for
one piece too many, were each caught. 20 of 20 checks of the books. 67 of 67 tests of the loop, which now refuses goods that were asked for but never ordered. x64base and SQLite
agree on 55 of 55 questions about the company and 42 of 42 about the books. The drawings were redrawn; 30 links are still not declared, 8 fewer than before. **Not yet run on Windows.**

**Windows, before sections 20 to 22.** On the evening of 2026-12-25 (Pacific time) Derald ran `run_orf.ps1` with the business tax of section 19 in it. 80 of 80 checks, 12 of 12 and 20 of 20 passed,
the rows were the same as the recorded year, and x64base and SQLite agreed on 49 of 49 and 42 of 42 questions. So the script changed in section 19 works there.

**Credit.** Claude (Anthropic) chose the names and wrote the change. The purpose, plain names of our own, is Derald's, and so is the Windows run.

## 23. The company on screen (2026-12-26, branch `claude/psap-screens`)

**Asked.** Derald: "aren't you going to wowser me out with an psap UIE". Read as: show the company the way its own people would see it on PSAP.

**Built.** `screens/index.html`, a page for looking, not for entering data. A dial along the bottom holds the whole year; every screen shows the company as it was on that day.

- *Shop floor*: both shops in 3D on the river, with each Erg, the boats in it and the people at work. Choose a boat or an Erg to see more.
- *Orders*: how far each one has come. A boat order opens with its boat, which can be watched being built, from flat plates to launch.
- *Shelf*: what is there, how long it lasts, what is on its way.
- *Money*: where each dollar went, month by month, and what the company has and owes.
- *Crew*: who is at work and on what.

**Decided, and why.**

- *A day, not a menu.* The usual ERP screen starts with a transaction code. People in a shop ask what is happening today, so the day is the main control.
- *Looking first.* Taking an order or finishing a step on screen has to go through the loop (`orf_loop.py`), and that is a later step.
- *The catalog's boats and look.* The 3D models are the ones that drew the catalog pictures.
- *Nobody's pay.* `PAYRATES` and `PAYLINES` are never read. The hours of the crew are shown as the general manager sees them.
- *Nothing to install.* The page draws with the browser's own WebGL, and opens from the folder without a server.

**Worked out, not recorded.** The data dates every step of a run on the day the run finished. Where a boat stands between its start and its finish is spread by the planned minutes, and so is who is
on it. The boats' looks, the shops and the river are drawings.

**What went wrong.** An empty finish date counted as day 0 in JavaScript, so unfinished boats were missing and only three people showed on the crew screen. Both are fixed.

**Tested (Linux, Chromium without a graphics card).** 336 figures on seven days of the year (profit, cash, orders, people at work, every shelf) equal direct SQL. 98 orders were opened, and every screen at
desktop size and at 390 pixels wide, without a script error. `run_orf.ps1` now stops if the screens' data is out of date. **Not yet run on Windows.**

After section 24 the screens read the new sales names. All 884 orders show the same as before, except that shipping has a line of its own; the 336 figures were compared again.

**Credit.** Claude (Anthropic) designed and wrote the screens. The company, the Erg and the plain names are Derald's.

## 24. Customers and sales, in our own names (2026-12-26, branch `claude/orf-sales-names`)

**Asked.** The fourth area of the move Derald decided on 2026-12-25 (sections 11, 20 and 22). Section 23 is kept for the app screens, which are being
written on a branch of their own.

**Built.** Twenty SAP-style tables became nine:

| Ours | Holds | Was |
| --- | --- | --- |
| `CUSTOMERS` | Who buys from us, of what kind, and the terms of wholesale buyers | `BUT000`, `KNA1`, `KNB1`, `KNVV`, `UKMBP_CMS_SGM` |
| `CHANNELS`, `OUTLETS` | Three ways to sell, and six places where we do | `TVTWT`, `TVKBT` |
| `PRICES`, `SALESTAX` | The price of a part in a channel; the tax of a state | `KONH`, `KONP` |
| `ORDERS`, `ORDER_LINES` | Who ordered what, where, for which day and at what price | `VBAK`, `VBAP`, `VBEP` |
| `INVOICES` | What we ask a customer to pay | `VBRK`, `VBRP` |
| `HULLS` | A hull number and the run that built the boat | `SER05`, `SER01`, `OBJK` |
| (none) | The order's moves of kind `SHIPPED` | `LIKP`, `LIPS` |
| (none) | Moves and invoices name their order | `VBFA` |

The company went from 55 tables to 44, and from 74,029 rows to 59,620, with nothing lost. Eight tables still have SAP's names: the books and the company itself.

**Decided, and why.** Claude chose the names.

- *What left is a move*, as what came is a move in buying. A delivery repeated the order's lines and the day of the move.
- *An invoice has no lines.* It bills a whole order, so its lines were the order's lines again. The price is that an order cannot be billed in parts. If the
  company ever does that, invoices need lines.
- *Shipping stands on the order.* SAP's way here was to hide it in the amount of the first line, so that line looked too dear.
- *The channel follows from the outlet.* Nobody can take a wholesale order at the web shop.
- *A hull number names only its run.* The boat, the order, the day it left and the customer all follow from there.
- *Words instead of codes:* `WHOLESALE` was 30, `RELEASED` was D, `MARINA` was 05.
- *The customer's own order number* is stored only when there is one. The year had filled the rest with words such as `BOAT ORDER`.

**What went wrong.** The first run built a different year and stopped, because no one had time for a hull. The old code had drawn a random order number for every
order and thrown most of them away; without those draws every later choice changed. The draw is back, with a note. And the test of the pricing lesson had
been failing on `development` since section 19: Oregon's business tax grows a little with sales, so a price change no longer moved the profit by exactly the
trailers' share. No gate runs that test. The lesson now shows the profit before that tax, with the numbers of today's year.

**Tested (Linux).** `orf_sap_map.py` builds the 20 old tables back from the new ones, down to their document numbers. For the year they equal the old tables row by row. No journal
line changed, and profit is the same, $231,465. 93 checks on 13 random years, six of them new. Fourteen data errors made on purpose, such as an order sent short or a hull
number on the wrong run, were each caught. 20 of 20 checks of the books. 67 of 67 tests of the loop. x64base and SQLite agree on 58 of 58 questions about the company and 42 of 42 about the books.
The drawings were redrawn, and the two lessons that read sales tables ask for the new names; their tests pass. **Not yet run on Windows.**

**Credit.** Claude (Anthropic) chose the names and wrote the change. The purpose, plain names of our own, is Derald's.

## 25. One learning module (2026-12-26, PR 981, branch `claude/orf-learning-module`)

**Asked.** Derald asked to merge the boat company into one learning module.

**Built.** "Build Boats, Run a Company" (`labtalk/lessons/student/build_boats_run_a_company_v0.md`): ten stops, from the catalog to advice for the owners. The files of the
company stay where they are and the page links to them. `check_module.py` runs every command on the page and compares what it prints with the page.

**Tested (Linux).** With the sales tables of section 24: 18 commands, nothing on the page is wrong. No student has tried it, and it has not been run on Windows.

**Credit.** Claude (Anthropic) wrote the page and the program. The company, the Erg and the purpose that opens the module are Derald's.

## 26. The books, in our own names (2026-12-26, branch `claude/orf-books-names`)

**Asked.** The fifth area of the move Derald decided on 2026-12-25 (sections 11, 20, 22 and 24).

**Built.** Six SAP-style tables became four:

| Ours | Holds | Was |
| --- | --- | --- |
| `ACCOUNTS` | Each account, its name in plain words, and its kind | `SKA1`, `SKAT`, `SKB1` |
| `COSTCENTERS` | The groups that costs are kept for | `CSKS` |
| `ENTRIES` | One event in the books: day, kind, and the paper it came from | `BKPF` |
| `ENTRY_LINES` | Its lines, which add up to zero | `ACDOCA` |

The company went from 44 tables to 42, and from 59,620 rows to 59,542. Two tables still have SAP's names: `T001`, the company, and `TVKO`, its sales side.

**Decided, and why.** Claude chose the names, starting from the list in `BOOKS_PLAN.md` that the thread that built the books had written.

- *The day stands once*, on the entry. SAP's journal repeats it on each line, with the year and the month.
- *The kind says what happened:* `BILL`, `PAID`, `INVOICE`, `RECEIVED`. SAP's two letters needed a list to read, and payments and corrections shared one.
- *No customer or supplier on a line.* The customer follows from the order, and the supplier from the purchase or the bill. That differs from the first list.
- *A customer's payment names its order.* 566 payment lines had no order before, so "which order did this money pay?" could not be asked.
- *What we owe a supplier names its bill,* and so does the payment.
- *The day something was settled* is the day of the entry that settled it, so it is not stored.
- *Parts, plants and quantities stay on the lines,* although the moves have them too. Two records of the same thing let us compare the shelf with the books.
- *Account numbers have 6 digits* everywhere. `PAYRULES` had 6 and `SKA1` had 10, the mismatch found in section 21.
- *Accounts in plain words:* "Customers owe us" instead of "Accounts receivable, domestic".

**What went wrong.** SQLite does not care about capitals in names, so our new table `ENTRY_LINES` met a view of our own called `entry_lines` and the statements stopped. The view is
now `ledger`. And the step where a purchase arrives still wrote SAP's fields for the purchase. The test of the loop stopped on it.

**Tested (Linux).** `orf_sap_map.py` builds the six old tables back. For the year, five equal the old ones row by row, apart from the account names. In the sixth, `ACDOCA`, 26,065 lines are
equal but for the order number that 566 payments now have. Profit is the same, $231,465. 99 checks on 13 random years. The six new ones compare the entries with the papers they come from,
the moves with the books, and what is settled with what it settles. Eighteen data errors made on purpose, such as a payment that names another bill, were each caught. 20 of 20 checks of the
books. 67 of 67 tests of the loop. x64base and SQLite agree on 61 of 61 questions about the company and 42 of 42 about the books. The drawings were redrawn: 3 links are not declared, down
from 38 in section 21. The screens of section 23 read the new
tables and show the same year: `screens/data.js` did not change by one byte. The two lessons and the learning module's 18 commands pass. **Not yet run on Windows.**

**Credit.** Claude (Anthropic) chose the names and wrote the change; another thread of Claude's made the first list. The purpose, plain names of our own, is Derald's.

## 27. The company itself: the last two names (2026-12-26, branch `claude/orf-company-names`)

**Asked.** The sixth and last area of the move Derald decided on 2026-12-25 (sections 11, 20, 22, 24 and 26).

**Built.** Two SAP-style tables of one row each, `T001` and `TVKO`, became one: `COMPANY`, with the name, city, state, money and hull code. The company went from
42 tables to 41, and from 59,542 rows to 59,541. **No table has SAP's name any more.**

**Decided, and why.** Claude chose the names.

- *No sales organization.* There is one company and it sells as one.
- *No other table names the company.* SAP repeats a company code on most of its tables, because one system there can hold many companies. If this one ever
  owns a second company, its plants, outlets and entries will need one.
- *The hull code stands here,* the three characters that start every hull number. Only a file of facts beside the scripts had it, so the data could not say
  whether a hull number was ours. The loop now reads it from the table.

**What went wrong.** The top of the README still said that the books had SAP's names, after section 26 had moved them. It is right now.

**Tested (Linux).** `orf_sap_map.py` builds both old tables back, equal to the old ones, and the other 40 tables did not change by one value. 100 checks on 13 random
years. Four data errors made on purpose, such as a second company, were each caught. 20 of 20 checks of the books. 67 of 67 tests of the loop. x64base and
SQLite agree on 62 of 62 questions about the company and 42 of 42 about the books. The drawings were redrawn. The screens' data did not change, and the learning
module's 18 commands and the two lessons pass. **Not yet run on Windows.**

**Credit.** Claude (Anthropic) chose the names and wrote the change. The purpose, plain names of our own, is Derald's.

## 28. All six boats (2026-12-26, branch `claude/orf-three-more-boats`)

**Asked.** Step 5 of the plan: the jet sled and the two wooden boats. Derald on the wooden ones, 2026-12-25: "the wood boats are our specialty items, brass
fittings whatever makes them historically and cultruraly significant". And in general: "continue and document as we go".

**Built.** An 18 ft jet sled in Portland, 30 a year, with its own hull, a 115 hp jet motor and a trailer. A 14 ft river double-ender and a 20 ft surf dory in Medford,
4 and 3 a year, with a numbered brass builder's plate on each. A thirteenth Erg, the wood bay. A seventh supplier, for wood. Seven more people, so 21, and the whole office of 7.
The catalog, build sheets, drawings, screens, books and lessons all follow.

| | Three boats | Six boats |
| --- | ---: | ---: |
| Sales | $2,712,509 | $4,152,598 |
| Profit | $231,465 | $378,616 |
| Boat orders sent, and sent late | 172, 31 | 206, 29 |
| People, Ergs | 14, 12 | 21, 13 |
| Rows in 41 tables | 59,541 | 71,635 |

**Decided, and why.** Claude decided these; each can be changed in `orf_company.py`.

- *A wooden boat is built only for an order.* Nobody would stock a $14,000 boat of plywood and varnish. The wood bay offers seven fixed days in the year
  when a boat can be ready, and customers take those.
- *Its wood and brass are bought for that one order.* `STOCK.SOURCE` got a fourth word, `ORDER`. No table and no field was added.
- *Its steps are reported one by one.* An aluminum boat still reports all its hours when it is finished. A boat that takes 32 workdays would then
  hide a month of work, so here each step lands in the books on its own day, and the unfinished boat grows at each month end.
- *Portland got a second spot for welding and for final assembly.* One welding spot would have needed 151% of its hours.
- *All of the office and overhead are in now.* With three boats the company carried 60% of them.
- *Labels in plain words.* The checks and questions still printed the old names, such as "MARD stock" and "BKPF header", on Derald's screen. Now they say what is compared.

**What went wrong.**

- *The year could not be built for some seeds.* Of the first 13 years tried, 3 stopped because no trained fitter was free in February and March. Two people
  learned a second skill. Then 2 stopped because sanding and painting a wooden boat was squeezed into 4 days. Coats of paint now have days to dry.
- *An old mistake came out.* A seasonal worker could get an extra Saturday after their last day. It was in the code since section 13, and only one of the new seeds showed it.
- *The shelf screen said the wood "will run out".* It is bought for one boat and used up by it, which is why `ORDER` exists.
- *The drawing of the company counted boats begun as boats built,* and its Medford column ran off the sheet. Both are fixed.
- *A lesson had lost its answer.* "Who Holds Up the Boats?" asked about a second welder, who is now there. While rewriting it, Claude found that the lesson could never have cleared the fullest
  Erg: the generator does not make a boat wait for a free spot, so "no late boat waited there" proves little. A separate sum says that 39 of 91 jobs in Portland's
  final assembly would have waited more than a day. The lesson now teaches that blind spot. The generator still has it.

**Tested (Linux).** 101 of 101 checks, also on 20 other random years; the new check is that each wooden boat has one builder's plate and its steps on their own days. 20 of 20 checks of
the books. x64base and SQLite agree on 62 of 62 questions about the company and 42 of 42 about the books. 69 of 69 tests of the loop. The learning module's 18 commands, and the
tests of the two lessons. The jet sled and the double-ender were also taken into the loop by hand on the SQLite copy. The sled stopped at a missing coating, as it should; the double-ender
went through its first five steps. The run is in `labtalk/proofs/runs/20261226_boat_lessons_six_boats_cloud.txt`. **The six boats have not been run on Windows.**

**The three-boat year on Windows.** Derald ran `run_orf.ps1` on 2026-12-26, on `development` at `d028dec027`, with sections 23 to 27 in it. Everything passed: 100 of 100 checks, 12 of 12 for pay, 20 of 20
for the books, "same rows as the recorded year, table by table". The tables were built in 9.5 seconds, and 62 of 62 and 42 of 42 answers matched SQLite in 6.7 and 7.1 seconds. An earlier run the same day, at 04:31 UTC
and before section 20, also passed: 80, 12 and 20 checks, 49 and 42 answers. So all our own table names now work on Windows. The loop has not been run there.

**Left open.** Every hour, weight, cost and price of the three new boats is an estimate, except that the wooden river boat's hours and price, and the look at real motors and trailers, have the sources
in sections 9 and 15. The loop cannot buy wood for a new wooden boat. One builder makes all the wooden boats, and nobody could replace them.

**Credit.** The wooden boats, their fittings and their history are Derald's idea. Grok (xAI) found the page behind the 150 hours, the $15,000 comparison and the builder's plate (section 9 and
"Who found what"). Claude (Anthropic) wrote the change, chose the made-up names, and made the other estimates. A web search found no real company called Aldervane, the wood supplier's name.

## 29. The company's own app (2026-12-26, branch `claude/orf-app`)

**Asked.** Derald: "all of this looks wonderful and instructional, what about the application itself, the input screens, and report screens?" Read as: a
desktop app the company would work with, where an input screen does the work and a report is worked out from the tables. Start it with
`.\house_app.run.ps1 boats`; `app/README.md` says how.

**Made.**

| Part | What |
| --- | --- |
| Input forms | 18: from New order to Take payment, and buying, bills, making for the shelf, the truck, printing |
| Lists and reports | 45, each a question over the tables. Ten are reports, such as profit and loss, who owes us, and late boats |
| Rules | The loop (section 14) does a boat's steps. `orf_office.py` is new: customers, purchases, bills, shelf runs, the truck |
| The program | None of its own. `house_app` draws rows of tables, as it does for the student app. It learned three things that any app can use: buttons, input forms that do a step, and a list to print |

**Decided, and why.** Claude decided these.

- *A form does a step, it does not edit a table.* An order, a delivery and an invoice each change several tables by rules. The rules stay in the loop, so the app and the
  command line cannot disagree.
- *"Try it, save nothing" is on every form.* A learner can see what a step would book before booking it.
- *The first page says what is next.* It lists the boats that are not finished and paid for, with the one step each is waiting for.
- *It works on its own copy, dated from January 2, 2026.* The year 2025 stays as recorded.
- *What each person earns is not in the app at all.* The two tables are left out of its copy, not only off its screens.

**What went wrong.**

- *Two reports took 6 seconds.* Each line of the profit report read the books again. They now read them three or four times in all, and take about 1.5 seconds.
- *The same question gave whole numbers in SQLite and fractions in x64base,* where a whole number is divided by a whole number. The questions now say which they want.
- *After a step, the form lost its place,* so the next step of the same boat had to be looked up again. It keeps the boat now.
- *A boat in the middle of its build looks like a loss.* Its parts are a cost until it is finished, because the app has no month end. The report's heading says so.

**Tested (Linux).** `gui/uidef/orf_app_test.py`: every one of 92 questions gives the same rows in x64base and SQLite, all 18 forms do their step on a fresh copy, seven wrong
steps are refused, and afterwards the books add up to zero and the shelf matches its moves. The loop's own tests, 69 of 69 with the engine; the office's, 29 of 29; the 37 tests of the program that
draws the apps. The order, build step, delivery and invoice were also done by hand on the screen. **Not run on Windows yet.**

**Left open.** Wholesale and online orders can be read, not taken. Nobody is paid in 2026. One person at a time, not through the SQL server.

**Credit.** The question is Derald's, and so are the words Erg, recipe and cookbook. "Traveler" is Claude's word, still to be confirmed. Claude (Anthropic) wrote the forms, the reports, the
rules and the tests.

## 30. Shared code moves to a company kit, part 1 (2026-12-26, branch `claude/company-kit-1`)

**Asked.** Derald asked for "your recipe for the next industry". The report's first advice was to take the shared code out of the boat folder, so that the next company is
mostly a new facts file, new drawings and its own checks. Derald: "yes". It is done in three parts. This first part moves only code that already knew nothing about boats.

**Made.** `dottalkpp/data/systems/company_kit`: the workday calendar, reading and writing a year (x64base or SQLite), comparing with the recorded rows, the table drawing with its
line finder, the shapes and the renderer behind the catalog's pictures, and printing to PDF. Its README says what each file does. Every `orf_*.py` command works as before.
`orf_drawing.py` was never a command, and is now `company_kit/table_drawing.py`.

**Decided, and why.** Claude decided these; the folder's name too.

- *The company hands in its tables, folders and words.* Nothing in the kit is copied from a company's facts when it is loaded, because two lessons change prices and stock in memory and run the year again.
- *The kit is outside the boat folder, beside it.* So `tools/ci/changed_lane.py` has a line for it. Without that, every change to it would run the three engine builds.
- *The pictures' and screens' fingerprints now cover the kit's renderer too,* so a change there still asks for new pictures.

**What went wrong.** The learning module's checker copies the boat folder to a temporary place and runs the page's commands there. The kit was not in the copy, so 42 things on the page were
wrong. The checker now copies the kit too. Only running it showed this: no GitHub job does.

**Tested (Linux).** The same rows in every table for the recorded year and 19 other random years, before and after. All 24 catalog pictures drawn again: the same files, byte for byte. The boat models, the
drawings, the build sheets, the catalog page and the app's files: the same. 101 of 101, 12 of 12 and 20 of 20 checks. x64base and SQLite agree on 62 of 62 and 42 of 42 questions. 69 of 69 tests of the loop with the
engine, 29 of 29 of the office, the app's own test, the module's commands and the tests of the lessons. **Not run on Windows.**

**Left open.** Part 2: the generator, pay, books, sheets, checks and loop still know Medford, Portland, hulls and Oregon's taxes, and should read them from the facts. Part 3: a very small second
company, kept as a test that the kit works for something that is not a boat.

**Credit.** Claude (Anthropic) wrote the moved code in the earlier sections, and moved it.

## 31. Shared code moves to a company kit, part 2 (2026-12-26, branch `claude/company-kit-2`)

**Asked.** The second of the three parts Derald said yes to (section 30): code that knew about boats now reads them from the facts.

**Made.** The kit has the 40 tables, the generator, pay, the 2025 taxes, the BOM, the books and the checks. In the boat folder, `generate_orf.py`, `orf_schema.py`, `orf_books.py`, `orf_bom.py`, `orf_payslip.py`
and `orf_checks.py` keep their names and commands and hand their facts to the kit. `orf_pay.py` was never a command and is gone. What only a boat builder has stays with the boats: hull numbers, builder's
plates, the wooden boats' openings, the words on the statements. The kit's README lists every fact a company must bring.

**Decided, and why.** Claude decided these.

- *The order of the random draws did not change.* That is why the year is the same row for row. A tidier generator would have made another year, and nobody could have told a mistake from a new draw.
- *Taxes are named by state,* `oregon_tax` and `oregon_business_tax`. A company says which it uses, so another state is an addition and not a change.
- *The statements work by account number, not by line name.* The lines can then say "Unfinished boats" here and something else at the next company.
- *The running loop and the build sheets stay with the boats for now.* They would work for another company only after more change than a second company has asked for.

**What went wrong.** A check said that nobody inspects a boat they welded, fitted or built of wood, but it only looked at welding and fitting. The rule was followed, the check did not prove it. It now reads the rule
from the facts, wood included, and passes.

**Tested (Linux).** The same rows in every table for the recorded year and 19 other random years. 101 of 101, 12 of 12 and 20 of 20 checks, and they still fail when a move, an entry, a pay line and a crew row are
spoiled on purpose. The books, build sheets, catalog, drawings, screens, SAP names and the app's files: up to date without a new run. x64base and SQLite agree on 62 of 62 and 42 of 42 questions. 69 of 69 tests
of the loop with the engine, 29 of 29 of the office, the app's own test, the module's 18 commands and the tests of the lessons. **Not run on Windows.**

**Left open.** Part 3, the very small second company. Until it has run, "any company" is a claim and not a result.

**Credit.** Claude (Anthropic) wrote the moved code in the earlier sections, and moved it.

## 32. Shared code moves to a company kit, part 3: a company that is not the boats (2026-12-26, branch `claude/company-kit-3`)

**Asked.** The last of the three parts Derald said yes to (section 30): a very small second company, kept as a test.

**Made.** `company_kit/small_company`: Kit Test Stool Company, with one plant, one product, six bought parts and three people. Its facts take 150 lines.
`try_stools.py` runs five random years and asks every question the kit has. With `--engine` it builds the 40 tables in x64base and compares the answers.

**Decided, and why.** Claude decided these.

- *It is a test and says so in its name.* It is not a second sample company, so it is not in the list of sample databases, and nobody should learn stool prices from it.
- *It does as little as it can.* No wholesale, online store, options, truck or serial numbers. That shows which facts a company can leave empty. What it leaves out is proved by the boats only.
- *The test reads the kit's code* for the facts it asks for, and fails when the README or the stool company misses one. So the list of facts in the README can't go out of date.

**What went wrong, and what it found.** Two things that part 2 had left in the kit, and that all of the boats' checks had passed:

- Three questions about bills and invoices still asked SAP's tables. The boats have a map that makes those tables, so there they worked. They now ask our own tables, and still fail when a bill, an invoice or a
  payment is spoiled on purpose.
- More buyers than made-up names stopped the generator with a Python error. It now says which facts need more names.

**Tested (Linux).** Stools: 63 of 63 checks in each of five random years, the same rows from the same seed, and x64base and SQLite agree on 76 of 76 questions. Boats, after the two changes: the same rows for 20 random years,
101 of 101, 12 of 12 and 20 of 20 checks, 62 of 62 and 42 of 42 questions, and every page and file up to date. **Not run on Windows.**

**First Windows run (Derald, 2026-12-26).** All the checks on the five years passed, then the test stopped with an error while deleting its temporary folder: it still had one year's file open. Linux
allows that and Windows does not. The x64base part comes after that point, so it did not run.
The test now closes the file (branch `claude/stool-check-windows`). Derald then ran the x64base part on its own: 40 tables, 59,567 rows, and 76 of 76 answers the same as SQLite's.

**Left open.** The running loop, the build sheets, the drawings and the app are still the boats' own. A next company will show what of them can be shared.

**Credit.** Claude (Anthropic).

## 33. Hulls welded to a forecast (2026-12-26, branch `claude/orf-forecast`)

**Asked.** Step 6 of the plan: "Seasons, forecast and hulls to stock". Its check: orders follow the season table, and no stock goes below zero. Behind it is a complaint
we made up for the client: "Spring customers wait because we welded the wrong hulls all winter." Derald: "continue and document as we go".

**What was wrong before.** The seasons were in since step 2. But the generator planned hulls and purchases from the true season table, so the shop always knew the future. No planner does.

**Made.**

- Two tables, `FORECASTS` and `FORECAST_LINES`: when the planner guessed, on what basis, and for each hull and month how many boats customers will want and how many hulls to start. They are in the company kit, so
  any company that makes things ahead of orders gets them. The boats now have 43 tables.
- The first forecast is made on November 15, 2024, and says that 2025 will sell what 2024 sold. It is made again on the first workday of April, July and October. Old forecasts stay, so anyone can see later what we thought.
- A report in the app, "Forecast and orders", two questions asked of x64base and SQLite, three new checks, a thirteenth sheet in the drawings, and SAP's names for it all (PBIM and PBED).

**Decided, and why.** Claude decided these.

- *Last year's sales as the first guess.* It is what a small shop has in November. The 2024 sales are made up: 100 drift boats and 51 lake boats. In 2025 customers want 90 and 60. So the guess is wrong in the mix, not only in the total.
- *A new forecast goes halfway* from the old guess to this year's orders so far. Three months of orders are news, but not the whole truth. It never expects fewer than are ordered already.
- *Hulls at a steady pace.* The hulls still needed until December are spread evenly over the months, because the welders are there all year. The plan's own numbers assume that too.
- *Buying follows the forecast.* A buyer who knew the true season would have hidden the planner's mistake.
- *Only hulls.* Seats and kits are quick to make, and stay on a shelf rule.

**What it shows.** 30 of 206 boat orders went out late. 14 of them waited for a Medford hull, 13 of those for a lake boat. Before this step 29 were late, and of the 18 that waited for a hull, half wanted a drift boat. Welding in
Medford was never more than 79% full. In April the plan went from 12 lake boat hulls for the spring quarter to 16, but customers wanted 33 boats in it, and the shelf was empty on June 3. Profit went from $378,616 to $380,661, which means nothing:
other chance events. The money is in the lesson, not in the total: the year has no customers who walk away.

**What went wrong.**

- One question used `MONTH()`, which SQLite does not have. It asks for a range of days now.
- The app's report first looked up the forecast in force with a question inside a question that compared by "earlier than". x64base refuses that and says so. The report now works it out in a step of its own.
- Portland's final assembly shows 104% in March. No rule is broken: all the hours of an aluminum boat are counted on the day it is finished, and five of March's boats were begun in February. The README and the lesson say so.
- The lesson "Who Holds Up the Boats?" said the shop welds the same number of hulls all year and that no Portland boat waited for a hull. Both had become false. It now shows the forecast, with a new command, `late_boats.py --forecast`, and asks when the planner
  could first have known. The other two lessons have new figures only.

**Tested (Linux).** 104 of 104 checks for the year and for 20 other seeds, 12 of 12 for pay, 20 of 20 for the books, and 64 of 64 and 42 of 42 questions the same in x64base and SQLite. The loop: 71 of 71. The office steps: 29 of 29. The app: every list the
same in both, and all 18 forms. The stool company: no failure, with its 42 tables built. Each new check failed when a forecast was spoiled on purpose, in five ways. The three lessons and their tests ran again:
`labtalk/proofs/runs/20261226_boat_lessons_forecast_cloud.txt`. **Not run on Windows.**

**Left open.** Customers want the same boats in the same months for every seed, so the 20 seeds do not test the forecast 20 times. Nothing plans 2026 yet, neither the app nor the loop.

**Credit.** Claude (Anthropic): the design, the made-up 2024 sales, the code, the tests and the text. SAP's table names are from general knowledge and were not checked against a source.

## 34. Batches and last good days in the company kit (2026-12-26, branch `claude/company-kit-batches`)

**Asked.** The next sample company is Long Tom Creamery, a made-up yogurt creamery near Eugene. Derald chose the name and said "go" to its plan. This is the first code of that plan: "Batch numbers, use-by dates
and oldest first. Done when the boats' year is unchanged and the stool company still passes."

**What was missing.** The kit kept stock as one number for a part in a plant. Milk needs more: which delivery is this, how long is it good, and who got it.

**Made.** All in `dottalkpp/data/systems/company_kit`, and off until a company says what spoils (`KEEPS`):

- A table `BATCHES` (batch, part, day it came in or was made, last good day), and the batch on each line of `MOVES`.
- The oldest batch goes first. What is past its last good day is thrown out in the morning, as a cost on a line of its own in the profit and loss.
- The buyer plans to order no more than the forecast will use in time, rounded up to the supplier's lot.
- `batch_checks.py`: eight checks. One of them goes through all the moves again from the tables alone, to see that no batch gave more than it had, that the oldest went first, and that nothing old stayed on a shelf.

**Decided, and why.** Claude decided these.

- *The moves are the trace.* A batch's origin, its rest and its buyers all follow from its moves, so none is stored a second time where it could disagree. The plan said so, and it held.
- *A move with two batches gets two lines.* So a check that counted one line for each order line now adds the lines up. For the boats it asks the same thing as before.
- *A shelf throws out by day, not by hour,* on the first workday after the last good day.
- *A finished product may not spoil yet.* The kit makes one only for an order; it would be thrown out and never made again, and the order would wait for ever. The kit refuses it, and the creamery's next step,
  yogurt made for the shelf, lifts that.

**What went wrong.** The x64base part of the stool test first looked for its files in a folder named after a statement line, because one name was used for two things. One of the nine planted mistakes, throwing nothing out, breaks two checks, so it stands in the list twice.

**Tested (Linux).** Boats: all 43 tables the same, row for row, as before the change, for the recorded year and 19 other random years. 104 of 104, 12 of 12 and 20 of 20 checks, 71 of 71 loop tests, 29 of 29 office steps, 64 of 64 and 42 of 42 questions the same in x64base and SQLite, and
every page and picture up to date. Stools, nothing spoiling: 66 of 66 checks in each of five random years. Stools with a glue, an oil and a seat that spoil: 74 of 74 in each of five, 621 batches and $754 thrown out in the first, and all nine planted
mistakes found. x64base and SQLite agree on 78 of 78 questions about the plain stools (42 tables, 59,475 rows) and 80 of 80 about the ones that spoil (43 tables, 60,364 rows). The stool company has no truck, so the boats were run once in memory with six parts that spoil, for three random years: the batches rode the truck to Portland, and 74 of 74 kit checks passed. That run is not in the
repository. **Not run on Windows.**

**Left open.** Milk that comes on fixed days, spills and failed batches, batches on hold until a test is back, part deliveries, and finished products made for the shelf. They are the creamery's next step.

**Credit.** Derald: the industry, the model for it and the name. Claude (Anthropic): the design, the code, the tests and the text.

## 35. Long Tom Creamery: one product, one year (2026-12-26, branch `claude/long-tom-one-year`)

**Asked.** Step 3 of the plan Derald approved: "Plain yogurt from milk pickup to payment, with waste, holds and part deliveries. Done when the checks pass on 13 random years and every error planted on purpose is caught."

**Made.** `dottalkpp/data/systems/long_tom_creamery`: the facts, 14 people, three farms, 20 customers, and a check program. In the company kit, all off until a company asks for them: pickups on fixed weekdays (`PICKUPS`), runs started because
there is milk (`MADE_FROM`), losses in a run (`LOSES`), batches that wait for a test (`TESTED`, table `TESTS`), standing orders (`STANDING`, tables `STANDING_ORDERS` and `STANDING_LINES`), and orders sent with what there is
(`SENDS_WHAT_IT_HAS`). `flow_checks.py` asks whether each of them happened as it should.

**Decided, and why.** Claude decided these.

- *The rest of a short order is dropped, not kept waiting.* A store that got 500 tubs of 600 wants next week's yogurt next week. The invoice is for what was sent.
- *The loss in filling is made above the planned cost,* not thrown-out yogurt. Thrown out means it was a finished tub once. So the two lines in the books answer two questions.
- *Stores order less in summer, while the cows give the same.* The first version let sales follow the milk so closely that almost no yogurt ever grew old, which hid the company's main problem.
- *The company does not make money yet, and it was left so.* The recorded year loses $12,847 and 12 of the 13 random years lose something. The plan had $44,000 left over at 5% thrown out, but it counted no loan interest or business
  tax and put pay about $25,000 lower. Pay was brought down once, to near the published wages for Eugene; costs were not turned until a profit came out.

**What went wrong.** The check on salaries divided a whole number by 24 and lost the cents, which no boat or stool salary had shown. The check that the oldest batch goes first complained about failed batches, which are thrown out while older ones
are still good. A job title was longer than its field. All three were in the checks or the facts, not in the year.

**Tested (Linux).** Creamery: 86 of 86 checks in each of 13 random years, 19 of 19 planted mistakes found, and the same seed gives the same rows. Boats: all tables but the generator's version line the same, row for row, for the recorded year and 19 other random years; 104 of 104, 20 of 20 and 12 of 12
checks, 29 of 29 office steps, 64 of 64 loop tests. Stools: every check in ten random years, nine of nine planted mistakes, and 78 of 78 and 80 of 80 answers the same in x64base. **Not run on Windows. The creamery is not in x64base yet;** that is the next step.

**Left open.** Credits for tubs that expire at a store, the counter, a milk price that changes, the test of each milk load, and how long raw milk may be held in Oregon.

**Credit.** Derald: the industry, its model and the name. Claude (Anthropic): the research, the design, the code, the tests and the text. Published figures: named beside each price in `ltc_company.py`.

## 36. Long Tom Creamery in x64base (2026-12-26, branch `claude/long-tom-x64base`)

**Asked.** Step 4 of the plan Derald approved: "The same year loaded and asked the same questions. Done when every answer matches SQLite on Linux and Windows."

**Made.** `ltc_x64base.py` makes the year, checks it, builds its 46 tables in x64base and asks both 99 questions: how many rows each table has and the sums of its numbers, every line of the statements, and 16 of a creamery's own, such as which batches
failed, who got yogurt from a batch, and what each standing order came to. The stool test already had code for the first two, so that code moved to the kit as `x64base.py`, and both use it. `recorded/` keeps the answers.

**What went wrong.** Two of the 99 answers did not match at first, and x64base showed a mistake of ours. A recipe is for one tub out of a vat of 1,400, so its share of a pouch of culture is 0.000714, and the field has three decimals. x64base cut it to 0.001.
SQLite does not hold a number to its field and kept it all, so none of the 86 checks saw it. Those two fields now have six decimals for the creamery, the facts are rounded to six, and the kit's check on texts that are too long also looks for numbers with too many
decimals. It passes for the boats and the stools as they are.

**Tested (Linux).** 99 of 99 answers the same. Creamery: 86 of 86 checks in each of 13 random years, with the same results as in section 35, and 19 of 19 planted mistakes. Stools: 0 failures, 78 of 78 and 80 of 80 in x64base. Boats: 104 of 104 checks. 
**Tested (Windows).** Derald ran it on Grimwood the same day, at commit 6fe7a41975: 86 of 86 checks, 99 of 99 answers the same, and the same rows as the Linux year, table by table. Building the tables took 7.3 seconds and the questions 5.7.
That finishes the step.

**Credit.** Claude (Anthropic): the questions, the code, the tests and the text.

## 37. The creamery's people and books (2026-12-26, branch `claude/long-tom-books`)

**Asked.** Step 5 of the plan Derald approved: "Pay, statements, credits and thrown-out yogurt. Done when the books balance and waste has its own line."

**Made.** Pay and the thrown-out line came with step 3. New here:

- Credits (`TAKES_BACK`, tables `CREDITS` and `CREDIT_LINES`): tubs expire on a store's shelf, and the store takes their price off a bill. Four checks and seven planted mistakes.
- `ltc_books.py` writes `BOOKS.md`: the statements, and a table of the four ways a tub is wasted, with the line of the books each one is in. `ltc_payslip.py` writes `PEOPLE.md` and shows a pay slip.
- What the boats' two programs did for any company moved into the kit, as `statements.py` and `payslip.py`. The boats' `BOOKS.md` and `PEOPLE.md` come out the same, letter for letter.

**Decided, and why.** Claude decided these.

- *A credit names two orders.* The one the tubs came on, because the batch matters in a recall, and the invoice it is taken off, because by then the first one is often paid.
- *Credits have random draws of their own,* so adding them changed no other table's sales, moves or pay.
- *The company still loses money, now more:* $33,040 in the recorded year instead of $12,847, because of $20,193 in credits. Every one of 13 random years loses. About 1% of the tubs sent is a guess, and no source was found for it.

**What went wrong.** The new kind of entry was first written into the check on papers in the wrong form, and all 187 credits failed it. The check worked, and the mistake was in it.

**Tested (Linux).** Creamery: 90 of 90 checks in each of 13 random years, 26 of 26 planted mistakes, 104 of 104 answers the same in x64base (48 tables). Boats: the same rows as before for the recorded year and seven random years; 104 of 104, 20 of 20 and 12 of 12
checks, 29 of 29 office steps, 64 of 64 loop tests, pages and app up to date. Stools: 0 failures, 78 of 78 and 80 of 80 in x64base. **Not run on Windows.**

**Left open.** Money set aside at the year's end for credits still to come. Whether Oregon's business tax counts sales before or after credits: it is worked out before them here.

**Credit.** Claude (Anthropic): the design, the code, the tests and the text.

## 38. One bad tub: the recall (2026-12-26, branch `claude/long-tom-recall`)

**Asked.** Step 6 of the plan Derald approved: "Pick a tub and get the milk, the sister batches and every store, in one x64base script. Done when it matches a count made by hand." Derald also decided that the company goes on losing money for now.

**Made.** `recall.dts`: three views (the tub, the milk in it, every batch made from that milk) and six questions. The tub's number is the only thing to change. In the recorded year, tub 0000000823 leads to 3 milk batches from 3 farms, 3 batches of yogurt,
2,890 tubs at 7 stores and 1,253 still in the cold room. `RECALL.md` shows it with the steps to count it with a pencil. `GUESSES.md` lists every guess the company rests on, with room for a better number; it is made from the facts files, so it cannot fall behind them.

**Decided, and why.** Claude decided these.

- *One step from the milk, not every step.* The sister batches used milk that was in the tub's vat. Their other milk leads to more vats, and theirs to more; followed to the end, one tub calls back all 372 vats of the year. The milk in the tub is what is under suspicion.
- *Views, not saved lists.* The chain is written once and read by each question, and it follows the tables as they are.
- *The count beside it shares nothing with the script:* no SQL joins, only the rows of the tables, one at a time.

**What went wrong.** An empty cell from a LEFT JOIN with no match reads `<UNMATCHED>` in x64base and is blank in SQLite. The comparison took the four of them for differences. They mean the same, and it now says so.

**Tested (Linux).** The recall of 0000000823 was added up from the rows of `MOVES` by Claude, apart from both programs: 1,380 + 1,387 + 123 = 2,890 tubs, 7 stores. All 371 batches of yogurt in the year, one recall each: 2,226 of 2,226 answers the same as the count.
With a view spoiled on purpose, 3 of the 6 answers fail. The year in x64base: 104 of 104, same rows. Stools: 0 failures. **Not run on Windows.**

**Left open.** The recall starts from milk. If the culture or the tubs were bad, the way back is the same, but nobody has written it. The recall itself is not in the books: no credit for the tubs called back, no calls, no truck.

**Credit.** Claude (Anthropic): the script, the count, the pages and the tests.

## 39. Honey, berry and strained yogurt (2026-12-26, branch `claude/long-tom-flavors`)

**Asked.** The first half of step 7 of the plan Derald approved: "Honey, berry cup and strained yogurt, then the aged cheese and the split of cost with whey."

**Made.** Three more yogurts from the same milk, two suppliers, a strainer and a cup filler. The stores' standing orders use about as much milk as before, now shared among four. In the kit, `MADE_FROM` can name several goods with one main input. Each run
then makes the one that would run out first, against a usual week's orders, among those whose other parts are here. A new check goes through the year again and works out each choice from the tables alone. `BOOKS.md` has a new table: which yogurt pays the rent.

**What it shows.** The company loses $12,441 in the recorded year instead of $33,040. Plain yogurt leaves 53 cents of each sales dollar for pay and rent, the berry cup 52, honey 43, and strained nothing: it takes four times the milk, so $8.49 on the shelf only just
pays for making it. The slow sellers are wasted most, because a vat is made whole.

**Decided, and why.** Claude decided these.

- *The strained tub costs $8.49 in the store,* the top of what was advertised in 2026. At the $4.66 to $5.00 of most weeks, its milk alone would cost about all that the store pays us.
- *The honey is not organic,* because almost none sold here is, so that tub may only say "made with organic milk".
- *Berry cups fill half a vat.* A whole vat is two weeks of orders, and a cup must leave within two weeks.
- *The filling lead may now also check a batch.* With three more kinds, on some days nobody else was left who had not worked on it.

**What went wrong.**

- A run of honey yogurt stood still for a weekend for want of honey, with a tank full of milk. A creamery would make plain that day, and now ours does.
- A vat of 360 strained tubs used 363.6 tubs and lids, and shares of a pouch of culture did not add up to one. Cents went missing on the shelf, and the check found them. The vats are now of a size where they add up.
- The pay program remembered only the last person of each kind of work on a run. With two steps in the vat room, the first yogurt maker could check their own batch, and did in 2 of 13 years. Fixed in the kit. The boats never met it.
- The line of figures in `ltc_checks.py` compared a whole order with each of its lines, so it counted too few short orders once an order had several lines.

**Tested (Linux).** Creamery: 91 of 91 checks in each of 13 random years, 27 of 27 planted mistakes, 106 of 106 answers the same in x64base, 425 recalls with 2,550 of 2,550 answers the same. The recall of berry cup 0000000890 was added up by hand: 1,308 cups and 657 tubs
at 5 stores. Books 20 of 20, pay slips 12 of 12. Boats: the same rows for the recorded year and seven random years; 104 of 104, 20 of 20, 12 of 12, office 29 of 29, loop 64 of 64. Stools: 0 failures. **Not run on Windows.**

**Left open.** The whey, about 1,800 pounds from each strained vat, is given away and costs nothing. Nobody makes a smaller vat of a slow seller, or drops one.

**Credit.** Claude (Anthropic): the design, the code, the tests and the text. Prices: USDA's Dairy Market News and Honey report, WebstaurantStore, and NPR for the milk in strained yogurt.

## 40. An aged cheese, and what whey costs (2026-12-26, branch `claude/long-tom-cheese`)

**Asked.** The second half of step 7: "then the aged cheese and the split of cost with whey." Derald also named the owner's family: Clara Belle and Eugene Hazelwood, "an industry in oregon", Eugene's book "Indigenous Cultures of the Pacific Northwest" and Eugene's TV show "Columbus Had It Wrong".

**Made.** A wheel of 2 pounds, aged 90 days, and whey, which a farm fetches for its pigs. Four new things in the kit, each off when its fact is empty: a run can give something else beside the thing it is for (`ALSO_MAKES`, with the table `ALSO_MADE`), a batch can be too young to sell (`AGES`),
one kind can be made only from what the others do not need (`LEFTOVER`), and customers can want something only from some day on (`STANDING_FROM`). `BOOKS.md` splits the cost of a vat between cheese and whey in three ways.

**What it shows.** The company earns $8,403 in the recorded year instead of losing $12,441, and 11 of 13 random years earn something. Thrown-out yogurt fell from 2.7 to 4.7% of what was made to 0.2 to 2.3%: milk nobody needed now waits as cheese. The price of that is money on the shelf, $15,416 on December 31.
The three ways to split the cost give a wheel that costs $12.90, $13.09 or $1.28, and always the same vat.

**Decided, and why.** Claude decided these, except the names.

- *Whey carries what it brings in, and the cheese the rest.* That is the usual way for a small by-product, and it cannot make the cheese look better or worse than it is. By weight, whey would carry nine tenths of the cost.
- *Cheese is made from leftovers,* not on fixed days. A fixed day would take milk from yogurt the stores had ordered.
- *There was no cheese on January 1.* It is new in 2025, so students see three months of cost before the first sale.
- *The loss is gone, and was not kept on purpose.* Derald had said to go on with the loss until the pieces were together. No price or cost was changed to get here; the cheese did it.
- *The family is made up, and every page that tells of it says so.* Web searches found no author, creamery owner, book or show with these names. A novelist called Ali Hazelwood is real, and so were Hazelwood dairies in Spokane and Portland. Only the title of the book is given, and nothing is claimed about any people.
- *Clara Belle took the place of the made-up general manager* of the steps before.

**What went wrong.**

- A wheel's wrap was planned with 1% to spare, so a vat of 144 used 145.44 wraps, and the shelf was off by cents. The checks found it. Wraps are now counted one for a wheel.
- The check that nobody gets less while there is enough on the shelf counted cheese that was too young to sell. The check was wrong, not the year.
- The first comparison of the boats' rows said "same" for every year because the program it called was not installed, and two empty answers are equal. Done again by reading both files in Python.

**Tested (Linux).** Creamery: 93 of 93 checks in each of 13 random years, 33 of 33 planted mistakes, 109 of 109 answers the same in x64base, 422 recalls with 2,532 of 2,532 answers the same, books 20 of 20, pay slips 12 of 12. Boats: the same rows for the recorded year and seven random years;
104 of 104, 20 of 20, 12 of 12, office 29 of 29, loop 64 of 64. Stools: 0 failures. **Not run on Windows.**

**Left open.** Cheese loses no weight as it ages, and the work of turning it is booked on the day it is waxed. Whey never costs anything to get rid of. The cheese's price is between two published ones, for a much younger and a much older cheese.

**Credit.** Derald: the names, the book and the show. Claude (Anthropic): the design, the code, the tests and the text. Sources: agproud.com for the milk in a pound of cheddar, montavilla.coop and igourmet.com for prices, 21 CFR 133 for aging, accountingtools.com for by-products, North Dakota State University for whey as feed.

## 41. Long Tom Creamery: the first lesson, Who Got the Bad Batch? (2026-12-26)

**Asked.** Step 8 of the plan that Derald approved: pages, app and lessons. The plan names four lessons, and this is the first.

**What it is.** A student gets one cup of yogurt with a number on it, and finds the milk, the sister batches and the stores, first by hand and then with a program. Then the student decides how far a recall goes. One round is 4 batches and 5,358 tubs;
followed to the end it is all 497 batches of the year.

**Decided, and why.** Claude decided these.

- *By hand first.* The program shows one batch or one run at a time, so the student does the tracing. The whole recall comes after that.
- *No right answer for where to stop.* The records can't give one, so the lesson asks for a rule and a reason.
- *The surprise at the end was already in the data.* On April 10 the lab failed a vat of honey yogurt. It was thrown out, and the 6,704 tubs made from the same milk were sold. Nobody had planned that. The program that makes the year lets each vat pass or fail by itself, as a creamery without a rule would.
  It was left so: the lesson asks students to write the missing rule.

**What went wrong.** The program first asked for a column that isn't in `TESTS`, twice, because Claude guessed the name and did not look it up.

**Tested (Linux).** Every command in the lesson; 6 of 6 tests, which compare 73 recalls with the creamery's own count and change one number to see a batch go missing; 11 other years. **Not run on Windows, and no student has tried it.**

**Left open.** Whether the creamery should get the rule, so that a failed vat holds back its sisters. The program doesn't trace a bad machine. The other lessons, the drawings, the screens and the app are still to come.

**Credit.** Derald: the creamery and the yes to its lessons. Claude (Anthropic): the lesson, the program, the tests and the text. Sources: 21 CFR 1.345 for the records a food company keeps, and CIDRAP News for the peanut plant of 2009.

## 42. Long Tom Creamery: the second lesson, What Does Whey Cost? (2026-12-26)

**Asked.** The same step of the plan. It names this lesson.

**What it is.** A student splits the cost of one vat, $1,884.24, between 144 wheels and 2,664 pounds of whey. Four fair rules make a wheel cost from $1.28 to $13.09, and the vat earns $1,771.20 every time. Then the student stops arguing about the split and compares two years:
with the cheese the company earns $12,860 before business tax, and without it it loses $20,663.

**Decided, and why.** Claude decided these.

- *The student splits first,* before seeing any rule, so that the rules answer a question the student already has.
- *Two whole years, not a formula.* The program makes the year again with no cheese. Milk and pay stay within 1%, and 17,272 tubs get too old. That shows what "paid either way" means better than the words do.
- *The lesson says that $33,523 is the most the cheese is worth.* In the year without it nobody sells the milk elsewhere, as a real creamery would try to.

**What went wrong.** The program first let a student set any price for whey. At 10 cents a pound the pig farm bought none at all, because its bills went over its credit limit of $500, and the company seemed to earn more. That is right for the data and useless for the lesson, so now there is one choice: the farm pays, or it doesn't.

**Tested (Linux).** Every command in the lesson; 6 of 6 tests, which compare the split with the creamery's own books and the profit with its statements; 11 other years, in all of which the cheese was better than none. **Not run on Windows, and no student has tried it.**

**Left open.** What a real creamery near Eugene pays or gets for its whey.

**Credit.** Derald: the creamery and the yes to its lessons. Claude (Anthropic): the lesson, the program, the tests and the text. Sources: OpenStax, *Principles of Managerial Accounting*, chapter 10.5, and AccountingTools, both on joint costs.

## 43. Long Tom Creamery: the third lesson, How Much Should We Make? (2026-12-26)

**Asked.** The same step of the plan. It names this lesson.

**What it is.** The creamery makes yogurt until every kind has one usual week of orders on the shelf or on its way, and then the milk becomes cheese. A student chooses another number, makes the year again, and counts what ran short, what got too old and what was earned. Then the same rule meets other years.

**What it found.** The rule of one week was Claude's guess, and a poor one. Over the recorded year and 11 others, 1.25 weeks earned $20,160 on average before business tax, and one week $9,476. One week was the best of the six numbers in none of the 12.

**Decided, and why.** Claude decided these.

- *The company keeps the rule of one week.* A student who finds a better rule than the owner's has learned something, and every figure in the other lessons and pages stays as it is. Changing it is one number in `ltc_company.py`.
- *Luck is part of the lesson.* In the recorded year 1.1 weeks looks best, and it is so by chance. So the lesson has a step in which the class puts many years on one board.
- *It says that the test was not fair:* the numbers for the 11 years were picked after looking at the first one.

**What went wrong.** The first count of missing tubs was twice too high, 29,070 in place of 14,928. It took in the orders for the first days of January, and 7 orders that were held back for unpaid bills. The first test did not see it, because it looked only at what was sent. A new test counts one order at a time.
The text also said why yogurt runs short on a full shelf before anybody had looked. The real reason is that the shelf holds tubs the lab has not answered for.

**Tested (Linux).** Every command in the lesson; 7 of 7 tests; 11 other years. **Not run on Windows, and no student has tried it.**

**Left open.** Whether the creamery should change its rule. In the data a store that gets too little orders the same again, so too little looks cheaper than it is.

**Credit.** Derald: the creamery and the yes to its lessons. Claude (Anthropic): the lesson, the program, the tests and the text, and the poor guess. Source: MIT OpenCourseWare 15.772J, on the newspaper seller.

## 44. Long Tom Creamery: the fourth lesson, What Do We Pay the Farmers? (2026-12-26)

**Asked.** The same step of the plan. It names this lesson, the last of four.

**What it is.** A farm family asks for $50 for a hundred pounds of milk in place of $42. The student sees what is left for each family and for the creamery, finds that the creamery can give about $1.20 more, and then decides who pays: the farms, the creamery or the shoppers.

**Decided, and why.** Claude decided these.

- *The farm's side has a real number.* The creamery's tables can't know what a farm spends. So the program takes the cash cost from a study of 31 organic farms by the University of Vermont, prints it as such, and lets the student change it.
- *The company's price stays at $42.* The study's farms were paid $46.24, and ours may be paid too little. But those farms feed only grass, in another part of the country, and we found no figure for Oregon. This is a good question for somebody who knows.
- *No right answer.* The lesson asks for one line for each of the five sides.

**Tested (Linux).** Every command in the lesson; 6 of 6 tests, which compare the farms' money with their bills and the profit with the creamery's statements; 11 other years. **Not run on Windows, and no student has tried it.**

**Left open.** What organic milk is paid in Oregon. Whether shoppers would buy less at $6.10: the program sells the same number at any price.

**Credit.** Derald: the creamery, the yes to its lessons, and the purpose quoted at the top of this record, which this lesson is about. Claude (Anthropic): the lesson, the program, the tests and the text. Sources: Darby, Ziegler, Anderson and Flack, University of Vermont, 2025, on what milk costs a farm; nodpa.com for what farms are paid.

## 45. Long Tom Creamery: the desktop app (2026-12-26)

**Asked.** Derald: "hey do i have a nancy's gui?" It was in step 8 of the plan, after the catalog and the drawings, and it moved to the front. The app carries our creamery's own name, never the real brand's.

**What it is.** `.\house_app.run.ps1 creamery`: 53 lists and reports, 17 input forms, 7 pages and the reports. `Today` lists what waits for somebody: milk to take in, a lab answer to write, a vat's next step, an order to load. The forms do the work and post it to the books. `Recall` goes from the number on a tub to every store to call.

**Decided, and why.** Claude decided these.

- *One set of shared parts, not a second copy.* What both apps need moved from the boat folder into the kit: `office.py` and four `app_*.py` files. The boats' app kept its file names, and every file it generates came out the same.
- *A vat is always full.* The form refuses one when there is not enough milk, because the year's rules make only full vats.
- *Nothing leaves before the lab answers.* An order can only take batches that passed, are old enough and are still good.
- *What to make next is a list, not an order.* It puts what runs out first at the top, and a person decides. Cheese has no special rule here.

**What went wrong.**

- The buttons on `Today` first opened empty forms: a line there may be a batch, a vat, an order or a purchase, and the form did not know which. The list now carries each of them, unseen. The pictures of the running app showed this; the tests had not.
- `What to make next` put whey on top, which nobody makes on purpose. The pictures showed that too.
- x64base can't add days to a date inside a WHERE. It can in a list of columns, so the question does it one level down.
- SQLite divides whole numbers into whole numbers and x64base doesn't. The comparison of the two found it.

**Tested (Linux).** The creamery's app: every form, and 99 questions asked of x64base and SQLite with the same answers. The daily steps without the app: 41 of 41, with the year's checks after each. The boats, on the shared parts: loop 64 of 64, office 29 of 29, their app test, and 180 generated files unchanged. The stool company's checks. The app was started from its launcher, milk was taken in with its form, and a recall was followed. **Not run on Windows**, where lists draw more slowly.

**Left open.** Wages, rent and power for 2026. The forms through the SQL server. Farms and stores do not ask by themselves.

**Credit.** Derald: the question that moved it to the front, and the creamery. Claude (Anthropic): the design, the code and the tests. The program that draws it is the house app of this project; the recall follows this record's section on it.

## 46. Long Tom Creamery: the catalog for stores (2026-12-26)

**Asked.** Step 8 of the plan names it. Derald had liked the boats' catalog.

**What it is.** Eleven pages in `catalog/index.html`: a cover, the whole shelf with what a store pays and keeps, a page for each of the five products, how a week goes, what the batch number on a lid can tell, an order sheet, and a page that says what is made up. Six pictures, drawn by a script like the boats'.

**Decided, and why.** Claude decided these.

- *It is written for stores.* The creamery sells to nobody else, so the first question a page answers is what the store pays and what it keeps.
- *One river runs around everything.* The company is named for the Long Tom River, so a white river winds around every tub at the same height, and crosses every page at the same height at both edges.
- *Blue camas on the plain tub*, because it grows in the wet meadows west of Eugene. Each flavor has its own plant. No cow anywhere.
- *Honey says "made with organic milk".* The honey is not organic, so the label may not call the yogurt organic.
- *What both catalogs do moved into the kit:* `catalog.py` and `picture_files.py`. The boats' page is the same, letter for letter.

**What went wrong.** The first wheel of cheese was half again as big as two pounds of cheese is. Its size now fits its weight. The spoon hung in the air above the bowl.

**Tested (Linux).** `ltc_catalog.py --check` and `orf_catalog.py --check`; one of the boats' pictures drawn again, the same file; every page looked at. **Not run on Windows.**

**Left open.** A real label needs a list of ingredients, nutrition facts and a certifier's name.

**Credit.** Derald: the creamery and its name. Claude (Anthropic): the words, the labels, the models, the page design and the scripts. Lettering: Caprasimo and Hanken Grotesk, SIL Open Font License.

## 47. Long Tom Creamery: the drawings (2026-12-26)

**Asked.** Step 8 of the plan names them.

**What it is.** Fourteen sheets in `diagrams/index.html`: how the creamery is put together, who answers to whom, the money from suppliers to customers, one bad tub, the heart of the data, and nine sheets that hold all 49 tables with every field.

**Decided, and why.** Claude decided these.

- *One sheet the boats do not have: one bad tub.* It draws the answers of `ltc_recall.py`: one farm's milk, the four things made from it, and the 15 customers to call. Batches are what this company teaches, so they get a picture.
- *Whey is not drawn to scale.* It is counted in pounds and everything else in tubs and cups. One scale for both would have made the pig farm the biggest customer of the day.
- *The empty tables are drawn too.* The creamery makes no forecasts, because the milk decides how much is made. The sheet says so. The script now asks a company to list the links it has no rows for, and stops if one of them is used after all.
- *What both sets of drawings do moved into the kit:* `company_drawing.py`. The boats' page is the same, letter for letter.

**What went wrong.** In the first drawing of the bad tub, pounds of whey were added to the count of tubs, two names lay on top of each other, and a batch covered the text below it. Links that run under the lowest table crossed the key; the sheet now grows to make room.

**Tested (Linux).** `ltc_diagrams.py --check` (every link between tables holds in every row that uses it) and `orf_diagrams.py --check`; the sales on the money sheet are checked against the books; every sheet looked at. **Not run on Windows.**

**Credit.** Derald: the creamery, its name, the Erg and the plain table names. Claude (Anthropic): the sheets, their words and the scripts.

## 48. Long Tom Creamery: the PSAP screens (2026-12-26)

**Asked.** The last piece of step 8 of the plan.

**What it is.** `screens/index.html`, opened from disk. A dial moves the whole creamery through 2025. Six screens: the creamery cut open, all batches, one batch, the stores, the money and the crew.

**Decided, and why.** Claude decided these.

- *The cold room is a calendar.* A batch stands where its age puts it, made at the left, last good day at the door. Each day it takes one step. This company lives or dies by what gets old, and here you can watch it.
- *Flat, not 3D like the boats.* A boat is worth walking around. A tub is not. What matters is how many there are and how old they are, and that reads best from the side.
- *Any batch can be recalled, on any day.* The page draws what has left by then and what can still be stopped. On April 10, when the lab says no to batch 260, 3,228 tubs and cups from the same milk are already out.
- *Pay stays private, and a day off has no reason beside it,* as on the boats' screens.
- *The reading of the year moved into the kit:* `screens.py`. The boats' data is the same, letter for letter. In their `models.js` only the fingerprint of the code changed.

**What went wrong.** The first page wrote "-0 sent" for a batch that had not left. A stack could only be clicked on its boxes, not between them. White letters on honey yellow, and on every color in the dark, were hard to read.

**Tested (Linux, Chromium).** For all 497 batches that came out of a vat, the page and `ltc_recall.py` name the same sister batches, customers and amounts. What stores owe and what is on the shelf are compared with the books each time the data is written. The Today screen was drawn for all 365 days and the others for every seventh, without an error; at 390, 768 and 1,440 pixels nothing is wider than the window. The boats' five screens were opened again. **Not run on Windows, or in another browser.**

**Left open.** Supplies such as tubs and berries are not on the screens. Both companies' pages have their own code for the dial and the search.

**Credit.** Derald: the creamery, its name and PSAP. Claude (Anthropic): the design, the words and the code.

## 49. Long Tom Creamery on Windows (2026-12-26)

**Asked.** Each step should run on Windows the day it is merged. Derald ran everything after step 4 in one go, in two parts, on Grimwood.

**First part, at commit b2c9982519.** The year: 93 of 93 checks, 109 of 109 answers the same in x64base and SQLite, and the same rows as the recorded Linux year, table by table. The tables were built in 8.7 seconds.
The recall of every batch: 2,532 of 2,532 answers the same, in 422 recalls. The tests of the four lessons: 6, 6, 7 and 6, all passed.

**Second part, at commit 7da084001f, with everything merged.** The app's files, the catalog, the drawings and the screens are up to date with the year made there. The app's own test: 0 failures, with all 99 questions the same in x64base and SQLite
and all 17 forms used. The app started on a copy of its own, with its 47 indexes built. Derald opened the catalog, the drawings and the screens, and called the screens an "impressive working animation".
Then Derald opened the year's 49 tables in DotTalk++ and asked where the whey went: 165,528 pounds made, 162,954 sent, 774 thrown out. The rest, 1,800 pounds, is still there at year end.

**What we learned.** Derald asked if the animation reads live x64base tables. It does not: `screens/data.js` is written from the year's SQLite file, the same rows the x64base tables are loaded from. The page should have said so. Whether to write it from x64base is the owner's choice.

**Not covered.** The lessons' commands typed one by one on Windows, the random years and planted mistakes (`ltc_checks.py`), and the boats' own checks after the kit changes of sections 45 to 48.

**The boats, a run from earlier the same day that was not written down.** Derald ran `run_orf.ps1` at commit 8b06c4aea5, with the six boats and the forecast: 104 of 104, 12 of 12 and 20 of 20 checks, 64 of 64 and 42 of 42 questions, and the same rows as recorded.

**Credit.** Derald: the Windows runs and the question about the data. Claude (Anthropic): the scripts and this record.

## 50. The screens of both companies read x64base (2026-12-26)

**Asked.** Derald asked where the live x64base tables behind the animation were. There were none: the screens were written from the year's SQLite file. The answer was "we dogfood our own system".

**What changed.** `ltc_screens.py` and `orf_screens.py` now ask the company's x64base tables, in `y2025/dbf`, through the `dottalkpp` program. Each page says so, and says that it shows a saved copy, not a live link.

**Decided, and why.** Claude decided these.

- *x64base answers every question itself.* The house rule (`AIF112_OWNER_RULING_D1_D3_AND_DOGFOOD_DEFINITION_V1.md`, section 3.1) asks whose table is underneath. Copying the rows into SQLite and asking there would have missed the point.
- *SQLite stays, as the referee.* It gets the same questions each time, and nothing is written unless every line of the page's data is the same. If one number differs, the program stops and shows both.
- *One way of asking for both companies.* The boats' views in SQLite are gone. Plain questions replace them, and Python joins the rest.
- *Pay is refused by name.* The program will not send a question about `PAYRATES` or `PAYLINES`.

**What went wrong.** The first comparison failed for two reasons, and neither database was wrong. Three questions had no `ORDER BY`: SQLite answered in the order the rows were written, x64base in the order of the index.
And whole numbers came as 4 from one and 4.0 from the other. Our questions had left both open.

**Tested (Linux, Chromium).** The data is the same as before, value for value, but for the order of the Ergs, whole numbers written 756 instead of 756.0, and the new count of tables. The creamery: 27,553 rows of answers from 23 tables. The boats: 37,205 from 23.
One number changed on purpose in a copy of the SQLite file stops the program and is named. All ten screens open at 1,440 and 390 pixels without errors.

**On Windows.** Derald ran both `--check` commands on Grimwood the same day, at `62f9af1136`, on the tables the earlier runs had built: 27,553 rows of answers for the creamery and 37,205 for the boats, the same counts as on Linux, SQLite says the same, and the screens are up to date. The changed pages have not been reported as opened there.

**Left open.** The page is still a saved copy. Showing the work done in the app needs a dial that runs into 2026; a page that asks the tables while you look needs a small web server. Neither is started.
The referee gets the same questions, so a question that is wrong is wrong on both sides; the older checks against the books and the shelf are still made.

**Credit.** Derald: the question, and the rule. Claude (Anthropic): the code.

## 51. The creamery's screens go live, and on into 2026 (2026-12-27)

**Asked.** Section 50 left two things open: screens that show the work done in the app, and a page that asks the tables while you look. Derald: "extras accepted".

**What changed.** `ltc_live.py` starts a page on this computer, http://127.0.0.1:3040, with the same five screens. It reads the app's own copy of the tables. A step done in the app is on the page a few seconds later, and the page stays on the screen and the day you were looking at.
The day dial goes on past December 31, 2025, to the last day that has work. The saved page of 2025 shows what it showed before.

**Decided, and why.** Claude decided these.

- *One thing for both.* The app's tables already hold 2025 and the work after it, so a page that reads them live also shows 2026.
- *A small server in plain Python, and not the house app's web page.* `gui/web` needs Node.js and the SQL server, and draws lists and forms from tables. This page draws the company. The part any company can use is in the kit, `live.py`.
- *It asks again only when a table file changed,* and then all of the page's questions in about 3 seconds. An answer is thrown away if a table changed while it was read, so nobody sees half a step.
- *It can only look.* No address changes anything, only this computer can open it, and pay is refused by name.
- *No referee while it runs.* The app's copy has no SQLite file. The test does that job: it does the same steps to the app's tables and to a SQLite copy of the year, and compares the page's data after each.
- *What the app does not book is said on the page.* It has no pay, rent or power, so the profit of 2026 looks far too good. It has no time cards either, so the crew's hours are those on vat sheets.

**What went wrong.** The first version hid yogurt past its last good day, which in 2025 is thrown out by itself. In the app somebody has to press the button, so the Today screen now says which batches must go.
The names of the shelves in the cold room stood behind the stacks and were hard to read, in 2025 too. They now stand in front.

**Tested (Linux, Chromium).** `ltc_live_test.py`: 23 of 23. Before any work, the live page has the same data as the saved one. After each of seven pieces of work, from the lab's answer to what is thrown out on January 20, x64base and SQLite give the same.
855 views of the saved page (seven screens, every third day) are as before but for the shelf names. In the browser, the page took a new pickup of milk by itself and kept its screen and its day, and said so when the server stopped. The boats' `--check` is up to date.

**On Windows.** Derald ran `ltc_live_test.py` twice on 2026-12-27, at 7d7afd9100 and, after the foreign key checks (PR 1092), at 00a8e28e2b. Each time all 23 comparisons passed, and then the test itself stopped with an error: it could not delete its temporary folder. So the results say 23 of 24.
The test had left SQLite files open. Linux deletes an open file and Windows does not, so the Linux run had shown nothing. The same fault was in `ltc_office_test.py`, `orf_office_test.py` and `orf_loop_test.py`, and all four now close their files first. On Linux they pass (23, 41, 29 and 71 checks), with no file open when the folder goes.
Not yet seen on Windows: these four tests after the fix, and a step done in the real app showing up on the page.

**Left open.** The boats' page still ends on December 31. The live page follows one app on one computer.

**Credit.** Derald: the go for both. Claude (Anthropic): the idea, the code and the test.

## 52. Oregon Rain Forest is listed for the schemas page (2026-12-28)

**Asked.** On 2026-12-26 Derald chose to wait with the website's schemas page until the company was finished. On 2026-12-28 (UTC), after the Windows runs, a card asked again. Derald chose "List it now".

**What changed.** A row, `schema.oregon_rain_forest`, in `labtalk/registries/test_schemas.yaml`. It calls the company and PSAP fictional, carries the line about SAP SE, and links to the company's pages and its lesson.
The measured facts are in `test_schemas_v1.json` and `schema_catalog_v1.json`: 43 tables, 71,659 rows, 251 fields, 89 indexes and 64 links between tables. The website makes its card and its table pages from those two files.

**Decided, and why.** Claude decided these.

- *Only this company was measured.* The measuring tool reads every benchmark database, and a cloud computer has none of them. Its own functions were run on this one row and the result put in place; nothing else in the two files changed. The next full run on Windows measures it again with the others.
- *The names of the pay tables are shown, not their rows.* The schemas page shows tables and fields. No row of `PAYRATES` or `PAYLINES` leaves the company's folder.
- *No download.* The year is made again in seconds by `scripts/run_orf.ps1`.

**Tested (Linux).** The year was made again and has the same rows as the recorded one. 104 of 104 checks. The engine described all 43 tables, and the separate DBF reader found no difference. 15 of 15 tests of the measuring tool. **The measuring was not run on Windows.**

**Credit.** Derald: the decision. Claude (Anthropic): the entry and the measuring.

## 53. Long Tom Creamery is listed too (2026-12-28)

**Asked.** Right after choosing to list the boats, Derald asked: "and the creamery?" Read as: list it on the schemas page too.

**What changed.** A row, `schema.long_tom_creamery`, in `labtalk/registries/test_schemas.yaml`, made the way section 52 made the boats' row: the measuring tool's own functions, run on this one row.
49 tables, 70,029 rows, 280 fields, 103 indexes and 76 links between tables. It says that the company and PSAP are made up, and links to the company's page, its list of guesses and one lesson.
The creamery's row in `inventory.yaml` is gone, because another registry lists the company now, and `labtalk/INVENTORY.md` was written again. It had not been since 2026-12-26, so it also gained the lessons and apps made after that.

**Decided, and why.** Claude decided this: the guesses are linked from the entry, so a visitor who knows the trade sees at once what we made up.

**Tested (Linux).** The year was made again: the same rows as the recorded one, and 109 of 109 answers the same from x64base and SQLite. The engine described all 49 tables, and the separate DBF reader found no difference.
The tests of the measuring tool, the inventory and the sample companies pass. **The measuring was not run on Windows.** The website shows the entry after its next refresh and publish.

**Credit.** Derald: the question, and the decision for the boats. Claude (Anthropic): the entry and the measuring, on the method of section 52.

## 54. An app must not start on rows that are gone (2026-12-28)

**What went wrong.** `ltc_live_test.py` failed on Windows on 2026-12-28: "the app's 47 tables are built" passed, and then the first question found no entries at all.
The rows an app starts with are files in `app/feed`, which git ignores. A clean-up the day before had deleted them, but not the note beside them, `digest.txt`. The note said the year was already made, so nothing was made and every table was built empty. The test looked only for the files of the tables, not for rows.

**What changed.**

- `company_kit/app_rows.py` reads each file and compares it with the recorded year. Gone, changed or not meant to be there: the rows are made again. The note is no longer used. This covers both companies' apps.
- `ltc_live_test.py` counts the rows of every table against the recorded year. If any are missing, it names the tables and stops.

**Tested (Linux).** With the files gone and the note still there, the old code failed the same way as on Windows, and the new test names the empty tables. With the new code the rows come back, byte for byte. The same after deleting one file and changing another. `ltc_live_test.py`: 24 of 24. `ltc_app_test.py` and `orf_app_test.py`, with the engine: 0 failures. **Not run on Windows.**

**The lesson.** A note that says work was done is not the work. Check the thing itself; here that takes less than a tenth of a second.

**Credit.** The x64base project (Claude, Anthropic): the cause, and both fixes proposed. Claude (Anthropic): confirmed it, wrote the fixes, and chose to check every file instead of only that there are files. Derald: the Windows run that showed it.

## 55. The launcher counts rows and keys (2026-12-28)

**What went wrong.** The clean-up of section 54 also emptied index folders and left the folders. `Start-HouseApp.ps1` looked only for the folder, so it called every index built. A new copy whose tables had filled badly was called ready too: on 2026-12-28 one first start of the creamery's app on Windows ran out of memory and left the books empty.
The third trap is in unique keys. The engine trusts the note beside a key's index (`stamp.txt`) also when the index is gone, and then accepts a repeated key.

**What changed**, in the one launcher that all six house apps share:

- An index counts as built only when its file holds at least one tag. If not, that index is built again; `-Reset` is not needed.
- A new copy is ready only when every table has the rows its own files say it should. If not, the start stops and names them ("ENTRIES has 0 of 8444 rows"), and the next start makes the copy again. An older copy whose table has lost all its rows gets a warning and is not touched.
- When a key's index is gone or blank, its note is renamed to `stamp.txt.old`. The engine then builds the index again when it next needs it.

**Decided, and why.** The first version judged an index by the size of its file: 8 KB or less was blank. That held on Linux only. On Windows a blank key index is 1,048,576 bytes and one with a single key 1,048,716, as the x64base project measured. So the launcher reads the number of entries from the file's own header, which is the same on both.

**Tested (Linux, with stand-ins for the apps' windows).** All six apps start, and a second start finds nothing to do. Deleted, zero-length and blank index files are built again, also blank ones stretched to the Windows size. Three keys that had checked 0 records check 516, 16 and 16 again. A failed import stops the start, and the next one repairs it. **Not run on Windows.**

**Windows, before this change.** The x64base project reports that `ltc_live_test.py` passed 23 of 23 there on 2026-12-28, after the rows were made again, and that the creamery's app has all its rows and 47 indexes.

**The lesson.** A measure that works on one machine is a guess about the next one. Ask the thing itself how much it holds.

**Credit.** The x64base project (Claude, Anthropic): found the emptied folders, asked for the three checks, confirmed the fault in the notes and measured the sizes on Windows. Claude (Anthropic): the checks and their tests. LMDB, by Howard Chu (Symas): the index file and its header.

## Next

All steps of the plan are in the data now. The boats' six-boat year with its forecast passed on Windows on 2026-12-26, at commit 8b06c4aea5: 104 of 104, 12 of 12 and
20 of 20 checks, 64 of 64 and 42 of 42 questions. On 2026-12-28 (UTC) Derald wrote of both companies: "if you mean long tom and oregon rain forest all works". The loop's and the app's tests have no recorded result from Windows. The company
is listed for the website's schemas page (section 52). Ideas after that: the app makes a forecast for 2026, the loop places purchases, and the app takes wholesale orders.
