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
in the 1700s and 1800s. Hindman's boats did carry a builder's plate. The brass is our style choice.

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
and later in more detail. Its answers were treated as leads, and each link that mattered was opened.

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

## Next

The next area to move to our own names: parts and stock. Step 5: the jet sled and the two wooden boats, with the builder's plate. Step 6: forecast tables for hulls
made to stock. Step 7: the app screens. The first Windows run of this data is still to come.
