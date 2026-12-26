# Oregon Rain Forest LLC: the company plan

    status   : review-needed, a dated copy
    copied   : 2026-12-26 UTC, from the plan page on claude.ai (revision 159)
    original : https://claude.ai/artifact/TbmRRCxwEjvHDyNYD5pCXA (opens only for its owner)
    ideas and decisions: Derald. Text and estimates: Claude (Anthropic). Others: "Who found what", at the end

The plan is still being worked on, on the claude.ai page. Change it there, then copy it here again.
Where this plan and the data differ, the data is what was built:
`dottalkpp/data/systems/oregon_rain_forest/README.md`.

Oregon Rain Forest LLC is a fictional builder of small specialty boats for all of Oregon's waters: rivers, lakes, bays, brackish water and the ocean. The boats are for fishing and recreation, none near yacht size. It is the client in the pseudo-SAP deep dive, and we are its ERP service: PSAP, short for PseudoSAP, a firm in Eugene. Both are fictional and always labeled so. PSAP is not affiliated with or endorsed by SAP SE; SAP is a trademark of SAP SE.

**Decided by Derald:** the name, the boats and the waters they serve, a Bend headquarters with plants in Portland and Medford, our role as its ERP service in Eugene, the name PSAP, the choices in the table below, bills of material, production runs, and keeping the bicycle version as it is.

**Proposed by Claude:** everything else. Weights, hours, costs, prices, volumes and seasons are estimates to be corrected.

## What was decided

| Choice | Decision | Why |
| --- | --- | --- |
| The four aluminum boats below, and two wooden ones | Keep all six | Each adds one new idea to the lessons |
| Which boat first | The drift boat | It has no motor, so it is the simplest complete boat |
| Aluminum or wood | Aluminum for the four main boats, plus two wooden heritage boats, a handful a year | Aluminum hulls share parts; the wooden boats carry Oregon's boat history |
| Which plant builds what | Medford builds the drift, lake and wooden boats; Portland builds the skiff and the sled | Each plant gets its own kind of boat: small and simple in Medford, large and motorized in Portland |
| Company size | 232 boats a year, about 20 people, $4.6 million in sales | Small enough for a student to hold in mind |
| Deposits on orders | Include from the start | Building to order ties up money before the customer pays |
| Repairs and warranty | Second round | The plain order should work first |
| Where it opens | Its own entry beside the bicycle app | The bicycle version stays untouched |
| Name of our ERP firm | PSAP, short for PseudoSAP | It appears on every project document a student sees |
| What the client uses today | Spreadsheets, a small bookkeeping program and a whiteboard in each plant (a working assumption, not yet confirmed) | It gives the project real problems to find and old data to move |

## The project: PSAP is their ERP service

The deep dive follows one ERP project from first visit to support, so a student sees why each table exists before using it. The steps follow the phases of [SAP Activate](https://learning.sap.com/courses/discovering-sap-activate-implementation-tools-and-methodology/analyzing-each-phase-of-sap-activate), SAP's own project method, with a first visit added in front.

| Phase | What we do for the client | What it leaves behind |
| --- | --- | --- |
| Discover | Visit Bend, Medford and Portland; ask how a boat gets ordered, built and paid for | A list of problems in the client's words |
| Prepare | Agree on scope, people and dates | A one-page project plan |
| Explore | Walk through the 55 tables with the client and mark what fits | Requirements, and the list of what must be added |
| Realize | Build one boat at a time, and test each | Data, bills of material, screens and passed checks |
| Deploy | Move in opening stock, open orders and balances; train the users | Books that agree with the old system on day one |
| Run | Answer questions, fix problems, plan the second round | A support log and the next requirements |

Go-live is January 1, 2025, the first day of the business year. The bicycle data already opens that day with stock and cash.

### What the client would tell us

These problems are invented, and each one leads to something in this plan.

| Problem | Answered by |
| --- | --- |
| "Spring customers wait because we welded the wrong hulls all winter." | Forecast and hulls made to stock |
| "We can't say what a finished boat really cost." | Bills of material and work steps |
| "Portland ran out of seats, and Medford had thirty." | Stock by plant, and transfers |
| "A saltwater boat went out with freshwater anodes." | A separate bill of material for each build |
| "We took deposits and lost track of who paid." | Deposits tied to the sales order |
| "Someone asked about a hull number and it took two days." | Serial numbers |

## The boats

| Boat | Water | Power | Builds | Boats a year | Price of the bare boat | With motor and trailer |
| --- | --- | --- | --- | --- | --- | --- |
| 16 ft drift boat | Rivers | Oars | Freshwater | 90 | $6,400 | $9,400 |
| 14 ft lake boat | Lakes and ponds | 9.9 hp outboard | Freshwater | 60 | $7,000 | $12,400 |
| 17 ft bay skiff | Bays and brackish water, crabbing | 60 hp outboard | Freshwater or saltwater | 45 | $17,500 | $29,800 |
| 18 ft jet sled | Big, shallow rivers | 115 hp jet outboard | Freshwater | 30 | $24,000 | $43,300 |

These prices were set after a [comparison with real sellers](https://claude.ai/artifact/6dAZkEPr1bohFWwDiQC7Gh) on 25 December 2026. The sled's 115 hp jet motor is $15,300, close to its list price, and its $4,000 trailer is our guess.

The drift boat and the wooden surf dory are Oregon's own. This kind of drift boat [first appeared on the McKenzie River](https://en.wikipedia.org/wiki/McKenzie_River_dory). The [Pacific City dory fleet](https://offbeatoregon.com/1909a.cape-kiwanda-dories-563.html) has gone out through the surf since the late 1800s, and got its square stern around 1960.

Jet sleds [run in very shallow water](https://leeroysramblings.com/outfitting_a_river_sled.htm), because a jet has no propeller below the hull.

### Freshwater and saltwater builds

The hull is the same. What changes is a small kit, so one part list swaps for another.

| Kit | Contents | Cost |
| --- | --- | --- |
| Freshwater | 2 magnesium anodes, plated fastener set | $78 |
| Saltwater | 3 aluminum anodes, stainless fastener set, sealed connectors | $209 |

Anodes are blocks of metal that corrode so the hull doesn't. [Magnesium suits fresh water, aluminum suits brackish and salt](https://www.fisheriessupply.com/understanding-sacrificial-anodes).

### Wooden heritage boats

Two wooden boats are the company's specialty. Each is built to order, one at a time, in a wood bay at the Medford plant. They add about seven boats a year to the 225 aluminum ones and keep one builder busy about two thirds of the time.

| Boat | Water | Shape | Fittings | Boats a year | Cost to build | Price without motor or trailer |
| --- | --- | --- | --- | --- | --- | --- |
| 14 ft river double-ender | Rivers, by oar | Pointed at both ends, as in 1940 | Polished brass | 4 | $7,360 | $14,000 |
| 20 ft surf dory | Ocean, launched from the beach | Square stern for an outboard, as since about 1960 | Bronze | 3 | $10,162 | $19,500 |

Costs, hours and prices are estimates: about [150 hours](https://driftboatplans.com/materialsinfo) for the double-ender and 170 for the dory. For comparison, one shop lists a [16 ft wooden drift boat](https://captainheritage.com/products/k271-glen-l-rio-drift-custom-built-boat) at $12,790. The sides are 1/4 inch plywood with a 1/2 inch bottom, the sizes one [Oregon builder describes](https://cascadedesigns.com/blogs/thermarest-stories/wooden-drift-boats-cascadias-waters).

Brass is a style choice here. It was [popular on freshwater boats](https://acbs.org/the-history-and-evolution-of-metal-fasteners-in-boatbuilding/) in the 1700s and 1800s, but no source found so far says which fittings the old McKenzie boats carried. The dory gets bronze because [salt water eats the zinc out of brass](https://goodoldboat.com/bronze-brass-101/) and leaves it weak.

Each wooden boat carries a numbered brass builder's plate, one per boat on its bill of materials. The plate shows the company name and the boat's hull number, in addition to the two permanent hull numbers every boat needs. The plate itself is real history: Woodie Hindman's boats [carried one](https://www.riverstouch.com/OldScow.htm). Making it of brass is our style choice.

### The history behind them

The history is real, and the builders named here are credited only as history. No product carries their names.

| When | What happened |
| --- | --- |
| Late 1800s | Dories from the Grand Banks pattern, pointed at both ends, [fish off Cape Kiwanda](https://offbeatoregon.com/1909a.cape-kiwanda-dories-563.html) |
| About 1925 | Veltie Pruitt builds a [light river boat of thin planks](https://archive.seattletimes.com/archive/19990711/2971115/oregon-mans-replicas-trace-evolution-of-classic-riverboat), with the joints covered by battens |
| 1927 | Oregon [closes the Nestucca River](https://digitalcommons.linfield.edu/dory_exhibit) to commercial fishing |
| 1930s and 1940s | Square-ended boats run the McKenzie. Tom Kaarhus of Eugene is [credited as first to use plywood](https://www.1859oregonmagazine.com/outdoors/the-oregon-drift-boat) |
| 1940 | Woodie Hindman builds his [first double-ender](https://archive.seattletimes.com/archive/19990711/2971115/oregon-mans-replicas-trace-evolution-of-classic-riverboat), after a 1939 trip on the Salmon River |
| 1946 or 1948 | Hindman adds a small transom ([a book excerpt](https://www.riverstouch.com/OldScow.htm) says 1946, the magazine says 1948), which gives the [modern McKenzie drift boat](https://www.1859oregonmagazine.com/outdoors/the-oregon-drift-boat) |
| About 1960 | The first [square-stern dory](https://offbeatoregon.com/1909a.cape-kiwanda-dories-563.html) appears at Cape Kiwanda |
| 1968 | One of every three new boats licensed in Oregon is a [Cape Kiwanda dory](https://offbeatoregon.com/1909a.cape-kiwanda-dories-563.html) |

The plank boat, the square-ender and the Rogue River boats stay as history. The company does not build them, and restoring old boats waits.

### Options

| Option | Fits |
| --- | --- |
| Anchor system | Drift boat, jet sled |
| Oar set, two and a spare | Drift boat, dory |
| Storage seat | All |
| Fish box | Jet sled, bay skiff, dory |
| Crab pot puller | Bay skiff, dory |
| Bottom coating | Drift boat, jet sled |

### Goods bought and resold

The company also sells goods it doesn't make. They have no bill of material and no production run: they are bought, stocked and sold. Derald named the line, with life vests, bottles and canteens. The other goods, the costs and the prices are estimates.

| Item | Cost | Price |
| --- | --- | --- |
| Life vest, adult | $38 | $64 |
| Insulated bottle | $14 | $26 |
| Canteen | $9 | $17 |
| Dry bag | $17 | $32 |
| First aid kit | $21 | $39 |

### Rules that shape the data

- **Hull numbers.** Every boat needs [two permanent hull numbers](https://www.law.cornell.edu/cfr/text/33/181.23), each [12 characters](https://www.law.cornell.edu/cfr/text/33/181.25). The first three identify the builder, so ours must be a code no real builder has.
- **Flotation.** Federal flotation rules cover [outboard boats under 20 feet rated above 2 hp](https://www.law.cornell.edu/cfr/text/33/183.201). The lake boat, skiff and sled therefore carry foam. The 20 ft dory is outside that rule, and so is our drift boat, which is sold for oars only.

## Bills of material

Every boat is a hull, seats and fittings, and the hulls differ mainly in how much aluminum and welding they take. Labor is counted at $35 an hour.

### The four aluminum hulls

| For one hull | Drift boat | Lake boat | Bay skiff | Jet sled |
| --- | --- | --- | --- | --- |
| Aluminum plate and sheet, pounds | 245 | 170 | 385 | 450 |
| Gunwale rail, feet | 36 | 30 | 38 | 40 |
| Chine and frame extrusion, feet | 32 | 20 | 80 | 90 |
| Welding wire, pounds | 5 | 4 | 9 | 10 |
| Welding gas, cubic feet | 150 | 120 | 270 | 300 |
| Cutting and welding, hours | 30 | 22 | 52 | 60 |
| **Cost of the hull** | $2,407 | $1,730 | $3,995 | $4,607 |

Plate costs $3.40 a pound, with 25% extra bought for offcuts. The drift boat's weights were set against published figures for [similar boats](https://idfishnhunt.com/western/alumweld.htm), around 290 to 350 pounds. The other three hulls are looser guesses.

### Drift boat, complete: $3,817

| Goes into | Part | Quantity | Unit | Price |
| --- | --- | --- | --- | --- |
| Boat | Hull | 1 | each | $2,407.05 |
| Boat | Rower's seat | 1 | each | $113.22 |
| Boat | Front bench | 1 | each | $253.12 |
| Boat | Diamond plate floor, plus 15% for offcuts | 60 | pound | $3.60 |
| Boat | Oarlock block | 4 | each | $9.00 |
| Boat | Oarlock | 2 | each | $38.00 |
| Boat | Foot brace | 1 | each | $45.00 |
| Boat | Gunwale guard | 36 | foot | $1.10 |
| Boat | Interior coating | 1 | gallon | $62.00 |
| Boat | Bow and transom eye | 3 | each | $7.00 |
| Boat | Hull number plate | 2 | each | $4.00 |
| Boat | Fastener set | 1 | each | $18.00 |
| Boat | Final assembly | 14 | hour | $35.00 |
| Rower's seat | Aluminum sheet, plus 20% for offcuts | 12 | pound | $3.30 |
| Rower's seat | Seat rope | 40 | foot | $0.18 |
| Rower's seat | Fastener set | 1 | each | $6.00 |
| Rower's seat | Labor | 1.5 | hour | $35.00 |
| Front bench | Aluminum sheet, plus 20% for offcuts | 22 | pound | $3.30 |
| Front bench | Cushion | 2 | each | $34.00 |
| Front bench | Seat slide set | 1 | each | $28.00 |
| Front bench | Labor | 2 | hour | $35.00 |

### Bay skiff, saltwater build: $8,644

| Part | Quantity | Unit | Price |
| --- | --- | --- | --- |
| Hull | 1 | each | $3,995.45 |
| Front bench, the drift boat's own | 2 | each | $253.12 |
| Diamond plate floor, plus 15% for offcuts | 90 | pound | $3.60 |
| Fuel, steering and wiring set | 1 | each | $1,900.00 |
| Flotation foam set | 1 | each | $260.00 |
| Saltwater kit | 1 | each | $217.75 |
| Interior coating | 2 | gallon | $62.00 |
| Hull number plate | 2 | each | $4.00 |
| Final assembly and rigging | 36 | hour | $35.00 |

The freshwater build swaps one line, the kit, and costs $8,513. The motor and trailer are bought and sold as separate lines on the order.

### Lake boat, complete: $3,300

| Part | Quantity | Unit | Price |
| --- | --- | --- | --- |
| Hull | 1 | each | $1,729.90 |
| Front bench, the drift boat's own | 2 | each | $253.12 |
| Diamond plate floor, plus 15% for offcuts | 40 | pound | $3.60 |
| Flotation foam set | 1 | each | $140.00 |
| Fuel line and light set | 1 | each | $180.00 |
| Freshwater kit | 1 | each | $86.75 |
| Interior coating | 1 | gallon | $62.00 |
| Gunwale guard | 30 | foot | $1.10 |
| Bow and transom eye | 3 | each | $7.00 |
| Hull number plate | 2 | each | $4.00 |
| Fastener set | 1 | each | $18.00 |
| Final assembly | 10 | hour | $35.00 |

### Jet sled, complete: $10,008

This list and the two after it are estimates, and are in the data since step 5.

| Part | Quantity | Unit | Price |
| --- | --- | --- | --- |
| Hull | 1 | each | $4,606.50 |
| Front bench, the drift boat's own | 2 | each | $253.12 |
| Diamond plate floor, plus 15% for offcuts | 110 | pound | $3.60 |
| Fuel, steering and wiring set, larger | 1 | each | $2,150.00 |
| Flotation foam set | 1 | each | $300.00 |
| Freshwater kit | 1 | each | $86.75 |
| Interior coating | 2 | gallon | $62.00 |
| Bow and transom eye | 3 | each | $7.00 |
| Hull number plate | 2 | each | $4.00 |
| Final assembly and rigging | 50 | hour | $35.00 |

### River double-ender, complete: $7,360

| Part | Quantity | Unit | Price |
| --- | --- | --- | --- |
| Marine plywood, 1/4 inch, sides | 3 | sheet | $110.00 |
| Marine plywood, 1/2 inch, bottom | 2 | sheet | $190.00 |
| Frame lumber | 60 | board foot | $9.00 |
| Gunwale and chine strips | 64 | foot | $4.50 |
| Epoxy | 2 | gallon | $95.00 |
| Brass screw set | 1 | each | $120.00 |
| Brass oarlock and socket | 2 | each | $48.00 |
| Paint and varnish | 2 | gallon | $70.00 |
| Brass builder's plate | 1 | each | $18.00 |
| Hull number plate | 2 | each | $4.00 |
| Building | 150 | hour | $35.00 |

### Surf dory, complete: $10,162

| Part | Quantity | Unit | Price |
| --- | --- | --- | --- |
| Marine plywood, 1/4 inch, sides | 5 | sheet | $110.00 |
| Marine plywood, 1/2 inch, bottom | 4 | sheet | $190.00 |
| Frame lumber | 130 | board foot | $9.00 |
| Gunwale and chine strips | 90 | foot | $4.50 |
| Epoxy | 5 | gallon | $95.00 |
| Bronze fastener set | 1 | each | $340.00 |
| Bronze oarlock and socket | 2 | each | $70.00 |
| Bronze bow and transom eye | 3 | each | $22.00 |
| Paint | 4 | gallon | $70.00 |
| Brass builder's plate | 1 | each | $18.00 |
| Hull number plate | 2 | each | $4.00 |
| Building | 170 | hour | $35.00 |

## How each boat is built

Each line is one step, with the hours it takes for one boat. All hours are estimates.

### The four aluminum boats

The drift and lake boats are built in Medford, the skiff and the sled in Portland. Medford makes the benches for all four, so Portland's come by truck.

| Step | Where | Drift boat | Lake boat | Bay skiff | Jet sled |
| --- | --- | --- | --- | --- | --- |
| Cut and form the hull plate | Cutting | 6 | 4 | 10 | 11 |
| Weld the hull | Welding | 22 | 16 | 39 | 46 |
| Leak test and inspect the hull | Inspection | 2 | 2 | 3 | 3 |
| Cut and bend the seats | Cutting, Medford | 1 | 1 | 1 | 1 |
| Weld and finish the seats | Seat shop, Medford | 2.5 | 3 | 3 | 3 |
| Pack the freshwater or saltwater kit | Final assembly | none | 0.25 | 0.25 | 0.25 |
| Coat the inside | Coating | 3 | 2 | 5 | 6 |
| Fit the floor, seats, fittings and wiring | Final assembly | 10 | 7 | 26 | 38 |
| Test on the water | Water test | none | none | 3 | 4 |
| Inspect the finished boat | Inspection | 1 | 1 | 2 | 2 |
| **Hours for one boat** |  | **47.5** | **36.25** | **92.25** | **114.25** |

### The two wooden boats

Both are built in Medford, each by one builder in the wood bay.

| Step | Where | River double-ender | Surf dory |
| --- | --- | --- | --- |
| Lay out and cut the panels and frames | Wood bay | 22 | 26 |
| Set up the frames, stem and transom | Wood bay | 30 | 34 |
| Bend on and fasten the sides and bottom | Wood bay | 38 | 44 |
| Fit the gunwales and seats | Wood bay | 26 | 26 |
| Sand, paint and varnish | Coating | 24 | 28 |
| Fit the metal fittings and the builder's plate | Wood bay | 6 | 7 |
| Leak test and inspect | Inspection | 4 | 5 |
| **Hours for one boat** |  | **150** | **170** |

## Parts and stock

Medford and Portland each count their own stock. These made parts are on the shelf on January 1 in the data.

| Made part | Medford | Portland | Made |
| --- | --- | --- | --- |
| Drift boat hull | 20 | none | One at a time, all year |
| Lake boat hull | 14 | none | One at a time, all year |
| Bay skiff hull | none | 8 | One at a time, all year |
| Rower's seat | 12 | none | 10 at a time |
| Front bench | 24 | 10 | 10 at a time in Medford |
| Storage seat | 6 | 2 | 5 at a time in Medford |
| Anchor system | 5 | none | 5 at a time |
| Freshwater kit | 6 | 4 | 5 at a time |
| Saltwater kit | none | 4 | 5 at a time |

Bought parts start with enough for the supplier's lead time and four more weeks. After that, each plant orders once a week. The jet sled's hulls start at 8 in Portland. The wood and brass for a wooden boat are bought for that one order.

## The Erg

Derald named it. An Erg is our object for a piece of the shop: a place where a crew turns inputs into an output, and that output is what the next Erg takes in. The erg is the physics unit of work, from the Greek [ergon, "work"](https://www.merriam-webster.com/dictionary/erg). SAP's nearest object is the work center, which its own course describes as [who or what does the work](https://learning.sap.com/courses/exploring-basic-data-for-manufacturing-and-product-management-in-sap-s-4hana/creating-work-centers), with a capacity, times and a link to costs.

The drift boat's hull passes through three Ergs before the boat is finished.

| Erg | Takes in | Process | Makes | Feeds |
| --- | --- | --- | --- | --- |
| Medford cutting | 245 pounds of plate, and offcuts | Cut and form, 6 hours | Cut hull panels | Medford welding |
| Medford welding | Cut hull panels, rail, extrusion, wire, gas | Weld, 22 hours | Welded hull, not tested | Medford inspection |
| Medford inspection | Welded hull, not tested | Leak test, 2 hours | A finished hull, to stock | Medford coating |

### What every Erg has

| Part of an Erg | Where it stands |
| --- | --- |
| Name, place and plant | In the data |
| Who answers for it, and its cost center | In the data |
| Process and hours | In the data |
| Inputs, the parts each step takes in | New |
| Output, what each step hands on | New |
| Skill and main tools | New |
| Spots, how many jobs it holds at once, and hours open | New |
| Cost of an hour | In the data, $35 everywhere |
| What it feeds next | Worked out from inputs and outputs |
| How full it is | Worked out from hours worked and hours open |
| Setup time, scrap, broken machines | Later. A 20-person shop would not track them on the first day |

### What every Erg does

It takes in parts, starts a job, finishes it, reports its hours, hands on its output, and says whether it has room.

### Kinds of Erg

| Kind | What is its own |
| --- | --- |
| Cut | Leaves offcuts |
| Weld | Uses wire and gas, and its work is always leak tested |
| Seat | Works in batches |
| Wood | One builder does nearly the whole boat |
| Coat | Paint has to dry before the next step |
| Fit | Takes in the most parts, and seats that come by truck |
| Test and check | Takes in no parts. It passes a boat on or sends it back |

The data already says something useful. Portland's welding Erg, with one spot, is full in its busiest month, while Medford's two spots are about three quarters full. The jet sled will need a second welding spot in Portland.

## The BOM

The bill of materials is an object too, as Derald asked. The BOM says what a thing is made of. The Erg is where it is made. They meet in one place: each line of a BOM names the step that takes the part in, and each step names its Erg. So an Erg's inputs are read from the BOM and never stored a second time.

| Part of a BOM | What it holds |
| --- | --- |
| Output | The one thing it makes, and the plant that makes it |
| Version and first day | A changed recipe is a new version. Every run keeps the version it was built from, so an old boat still shows what is in it |
| Lines | Part, quantity for one, offcuts allowed, and the step that takes it in. A part can have its own BOM, as the hull does |
| Steps | The chain of Ergs, with the work, the time, and what each step hands on |

SAP keeps the parts list and the steps in separate objects. Ours are together, because in this shop one without the other makes nothing.

### What you can ask a BOM

| Question | Answer for the drift boat |
| --- | --- |
| What do you cost? | $3,817.39, worked out from the bought parts and the labor up. It has to match the cost in the books |
| What do you weigh? | About 449 pounds. Offcuts and welding gas stay in the shop |
| What do we need for ten more? | What to make and what to buy, after what is on the shelf. At the end of 2025 the ten hulls are there, and 28 oarlock blocks are not |
| Where is this part used? | Aluminum sheet goes into the seats, and through them into every boat |

The weight question found a mismatch in our estimates. The bay skiff's parts add up to about 776 pounds, and we had written 890. The weight is stored twice today. It gets settled when the parts and stock area moves, and from then on it comes from the BOM.

## The loop: one boat from order to payment

Until now we have had the record of a year. The loop makes the company run: someone does the next piece of work, and stock and the books change.

### How things are linked

Derald asked whether they should be linked by pointers, routers, steps, recipes or cookbooks. The proposal is a recipe and a traveler, joined by keys. A key is a number with an index, so it stays right when rows move. These words are still Derald's to change.

| Word | What it is | Our table |
| --- | --- | --- |
| Recipe | A BOM: its parts, and its steps from Erg to Erg | BOMS, BOM\_LINES, BOM\_STEPS |
| Cookbook | All the recipes | All of BOMS |
| Traveler | One recipe being made, for one order. The paper that travels with the boat through the shop | RUNS, RUN\_STEPS, RUN\_PARTS |

The order's number is on its deposit, traveler, delivery, invoice and payment. The traveler's number is on every part it uses, every hour it is given and the hull number it ends with. So from any one of them you can find the rest.

### The steps

| Step | Refused when | What changes |
| --- | --- | --- |
| Take the order | We don't build the boat, or don't know the customer | The order |
| Collect the deposit | It is already in | Bank up, and a debt to the customer |
| Check the parts | Never. It only reads | Nothing. It says what is on the shelf, what other travelers still need, and what is short |
| A purchase arrives | It already arrived | Its parts go on the shelf, and we owe the supplier |
| Open a traveler | The deposit is not in | The traveler, with its steps and parts |
| Work the next step at its Erg | A part of that step is missing, or the person is not trained for it or would check their own work | The step's parts leave the shelf, and its hours go to the traveler. The last step puts the boat on the shelf and gives it its hull number |
| Deliver | A boat is not finished | The boat leaves the shelf, and its cost becomes cost of goods sold |
| Send the invoice | Nothing was delivered | A sale, sales tax if the customer's state has it, and the deposit is used up |
| Collect the rest | There is no invoice, or it is paid | Bank up, and the customer owes nothing |

Parts leave the shelf at the step that takes them in. The generated year takes them all at the start.

### How it stays right

- **All or nothing.** The entries of a step are written together in one transaction, across all the tables it touches.
- **A rehearsal first.** In a test, the engine reported a wrong statement in a script and then still saved the rest of the transaction. So each step is first run and rolled back. It is run for real only if every statement did what it should.
- **One clerk at a time**, for now. The next numbers are read before the step is written.
- **On a copy.** The loop works on its own copy of the data. The year 2025 stays as it was made.

### Into the app

The loop comes first as a command you type. Our app framework can already show the company's tables, but its screens can only change rows of one table at a time and have no button that runs a step like these. So the boat company's screens come next, read only, and buttons that run these same steps after that.

The command is built and tested on Linux, not yet on Windows. It dates its work in 2026, because the hours of 2025 are already paid, and it records who did each step.

## Sites and Ergs

| Code | Site | Does | Ergs | Builders |
| --- | --- | --- | --- | --- |
| none | Bend, headquarters | Management, sales, purchasing, planning, finance | None | None |
| 1000 | Medford plant | Drift boats, lake boats and the two wooden boats, and the seats for the four aluminum boats | Cutting, welding, seat shop, wood bay, coating, final assembly, inspection | 4 or 5 |
| 1100 | Portland plant | Bay skiffs and jet sleds, with motors and saltwater kits | Cutting, welding, coating, rigging, water test, inspection | About 4 |

Portland has fewer boats, 75 a year against 157, but about a third more sales, because its boats are bigger. Seats travel from Medford to Portland, which gives the company its stock transfers.

The [temperate rain forest](https://swap.oregon.gov/ecoregion/coast-range) in the name is in the Coast Range, where many of the bay and ocean boats go. Bend itself is in dry country east of the Cascades.

## Suppliers

The first words of these names were invented, and a quick web search on 25 December 2026 showed no company using them. That is not a legal check.

| Supplier | Sells | Country | Lead time |
| --- | --- | --- | --- |
| Ostrell Aluminum | Plate, sheet, rail, extrusion, welding wire | US | 28 days |
| Wexmere Outboards | Motors and jet pumps | US, a distributor | 30 days |
| Quennock Trailers | Trailers | US | 35 days |
| Tamrel Marine Supply | Oars, oarlocks, anchors, anodes, foam, wiring sets | US | 21 days |
| Harlowick Upholstery | Cushions, seat rope | US | 14 days |
| Corvane Fasteners | Fastener sets, eyes, number plates | US | 10 days |

Motors take a month, so spring motors are ordered in late winter, before most customers have chosen a boat.

## Customers

| Group | Buys | How it pays |
| --- | --- | --- |
| Fishing guides and outfitters | Drift boats, jet sleds, wooden boats | 30% deposit, the rest at delivery |
| Families and anglers | Lake boats, drift boats, bay skiffs | 30% deposit, the rest at delivery |
| Boat dealers | Lake boats, bay skiffs, parts | 30 or 45 days, at a dealer price |
| Parts buyers | Oars, anchors, seats, anodes | At once |

Oregon [has no general sales tax](https://www.oregon.gov/dor/programs/businesses/pages/sales-tax.aspx), so each customer needs their own tax rate, zero in Oregon.

### Three ways to sell

Derald added the online store and wholesale. Each way to sell is its own distribution channel, so the same bottle can have three prices.

| Channel | Sells | Price | How it pays | How it leaves |
| --- | --- | --- | --- | --- |
| 10 Direct | Boats, trailers, goods over the counter | List | 30% deposit on boats, goods at once | Picked up at the plant |
| 20 Online | Goods and small parts | List, plus shipping | In full when ordering | Parcel |
| 30 Wholesale | Cases of goods, and boats to dealers | Trade price | 30 or 45 days, up to a credit limit | Freight |

Derald approved these places for direct sales. There is no separate retail store.

| Place | What happens there | When |
| --- | --- | --- |
| Medford plant counter | Boat orders, pickup, goods | From the start |
| Bend showroom | Boat orders, at headquarters | From the start |
| Boat shows and demo days | Orders taken in season | From the start |
| Portland plant counter | Boat orders, pickup, goods | When Portland's boats are added |

Derald approved these wholesale buyers. All their names will be made up.

| Wholesale buyer | Buys |
| --- | --- |
| Marinas and boat dealers | Boats and goods, the biggest orders |
| Fly and tackle shops | Vests, bottles and dry bags, restocked before each season |
| River guides and outfitters | Drift boats, and a set of vests for every boat |
| Campground and lake resort stores | Small goods, mostly in summer |

Wholesale brings trade prices, 30 or 45 days to pay, credit limits and customers who pay late. Boats go to dealers at 15% below list and goods at 30% below; both discounts are estimates. An order that would take a buyer over the credit limit waits until older invoices are paid.

## Seasons

Each column is one boat's year of requested deliveries and adds to 100%.

| Month | Drift boat | Lake boat | Bay skiff | Jet sled |
| --- | --- | --- | --- | --- |
| January | 4% | 1% | 3% | 5% |
| February | 8% | 3% | 4% | 12% |
| March | 14% | 10% | 7% | 17% |
| April | 16% | 17% | 10% | 14% |
| May | 15% | 21% | 13% | 9% |
| June | 12% | 19% | 15% | 7% |
| July | 8% | 13% | 15% | 9% |
| August | 6% | 7% | 13% | 11% |
| September | 7% | 3% | 9% | 8% |
| October | 5% | 2% | 5% | 4% |
| November | 3% | 1% | 3% | 2% |
| December | 2% | 3% | 3% | 2% |

## Planning the shop

Customers want 35 aluminum boats in May but only 5 in November, while the welders can do about 19 hulls a month. The answer is to weld bare hulls to stock in the slow months and finish each boat to order.

At a steady pace Medford welds about 12 hulls a month and Portland about 6. To keep up with spring, Medford needs about 32 hulls on hand on January 1 and Portland about 12. The company must guess in fall which hulls spring will want. That is the main planning lesson. In the data the first guess is last year's sales, made in November and made again in April, July and October. For 2025 it expected 51 lake boats, and customers wanted 60, so lake boats ran late in summer.

| Production run | Runs a year | Made |
| --- | --- | --- |
| Bare hulls | 225, one hull each | To stock, from a forecast |
| Finished boats | 232, one boat each | To a customer's order |
| Seats and kits | About 60, in batches of 10 | To stock |

## Size and money

| Yearly figure | Amount |
| --- | --- |
| 225 aluminum boats with motors and trailers, and 7 wooden boats | $4,359,000 |
| Options and parts | $219,000 |
| Cost of all of it, building labor included | $2,850,000 |
| Left after costs | $1,728,000 |
| 7 people in the office at $80,000, and 3 shop helpers at $60,000 | $740,000 |
| Rent, power, insurance and the rest | $400,000 |
| Profit before income tax | $588,000 |

Building takes about 15,100 hours a year, or about 9 people. The dealer discount is not taken off yet. The profit rose from $220,000 with the new prices, but only because the plan sells the same number of boats at any price. Real customers would not.

## About the name

The name was checked on 25 December 2026. Neither a web search nor Oregon's [active business list](https://data.oregon.gov/resource/tckn-sxa6.json?$q=oregon%20rainforest) showed an Oregon Rain Forest. Two names come close: Oregon Rainforest Adventures, registered in Oregon in 2023, and [Rainforest](https://www.rainforest.com/pages/rainforest-apparel-since-1986), a men's clothing brand that sells jackets. Boats are far from clothing, but nothing should be branded "Rainforest" on its own. This is not a legal check.

## What the current tables can hold

The 55 tables can hold most of this company as they are, including two plants and a separate headquarters city. The bigger job is the generator, the program that makes the data, which is written for bicycles and picks much at random.

### Already fits, only the data changes

| Need | Where it goes | What the generator does now |
| --- | --- | --- |
| Bills of material with several levels | MAST, STKO, STPO | Picks parts at random |
| Pounds, feet, gallons, half amounts | Unit fields in STPO, MARA and others | Writes EA (each) everywhere, whole numbers from 1 to 4 |
| Freshwater and saltwater builds | A material and bill of material for each build | No builds |
| Customer deposits | A new account in SKA1, posted in BKPF and ACDOCA | No deposits |
| Moving seats from Medford to Portland | MATDOC, as one line out and one line in | No transfers |
| Different work steps per product | PLKO, PLPO, CRHD | Random steps |
| Scrap found while making | AFRU.XMNGA | Always 0 |

### Must be added

| Need | Addition | When |
| --- | --- | --- |
| Boat run tied to its sales order | AFPO fields KDAUF and KDPOS | First |
| Options listed under their boat | VBAP field UEPOS | First |
| Hull numbers | Serial number tables SER01, SER05 and OBJK | First |
| Channels and places of sale | VBAK field VKBUR, name tables TVTWT and TVKBT | First |
| Monthly forecast for hulls | Tables PBIM and PBED. Ours are FORECASTS and FORECAST\_LINES | First |
| Planned offcuts | STPO field AUSCH | First |
| Price per 100 on a purchase order | EKPO field PEINH | First |
| Unit on production order parts | RESB field MEINS | First |
| Planned orders from a planning run | Table PLAF | Later |
| Repairs and warranty | Service order tables | Later |

The first round adds 8 tables and 8 fields, for 63 tables. Steps 2 to 4 have added six of the tables and all eight fields. Step 4's pair is for wholesale: the credit status of an order (VBAK field CMGST) and each buyer's credit limit (table UKMBP\_CMS\_SGM, whose field names are not yet checked against a source). The new names were checked against public SAP lists for [AFPO](https://leanx.eu/sap/table/afpo/), [VBAP](https://leanx.eu/en/sap/table/vbap.html), [STPO](https://leanx.eu/sap/table/stpo/), [SER05](https://www.sapstack.com/tables/tabledetails.php?table=SER05), [OBJK](https://sapstack.com/tables/tabledetails.php?table=OBJK) and the [forecast tables](https://www.tutorialspoint.com/sap_pp/sap_pp_common_tables.htm). [SER01](https://www.sapstack.com/tables/tabledetails.php?table=SER01) was checked the same way.

### What the generator must do differently

1. **Follow the seasons.** Orders now fall evenly through the year.
2. **Plan before producing.** Production dates are now random, and January's opening stock is set high enough that nothing ever runs out.
3. **Keep the catalog fixed.** Bigger data sets now add more made-up products. Here the boats stay the same, and customers and orders grow.
4. **Charge tax by customer.** The 8% is now fixed in the code, on sales and on purchases.

## Our own names

Derald decided that we are not copying SAP. It has decades of old names to support, and we have none. So Oregon Rain Forest's tables move to plain names, and each fact is stored once. The bicycle version keeps SAP's names, to compare against. A map from our names to SAP's stays with the data, so students can carry what they learn into a job that uses SAP.

One area moves at a time, each in its own pull request.

| Order | Area | Why then |
| --- | --- | --- |
| 1 | Production, with the Erg and the BOM | It is where both objects live |
| 2 | Parts and stock | Production leans on it |
| 3 | Buying | It fills the stock |
| 4 | Customers and sales, with hull numbers | It has the most tables |
| 5 | The books | Every other area writes to them |
| 6 | Company, plants and offices | Everything points at them, so they move last |

### Production, table by table

The 13 production tables in our data become seven. KAKO and PLMZ are SAP tables we did not have.

| Our table | Holds | Our columns | SAP's tables |
| --- | --- | --- | --- |
| ERGS | Each Erg | ERG, NAME, PLANT, KIND, SPOTS, HOURS, SKILL, TOOLS, COSTCENTER | CRHD, KAKO |
| BOMS | Each BOM: what it makes, where, and which version | BOM, PART, PLANT, VERSION, FROM\_DAY | STKO, MAST, PLKO, MAPL |
| BOM\_LINES | What it is made of, and the step that takes each part in | BOM, LINE, PART, QTY, OFFCUT, STEP | STPO, PLMZ |
| BOM\_STEPS | Its steps, from Erg to Erg | BOM, STEP, ERG, WORK, MINUTES, MAKES | PLPO |
| RUNS | One job: how many, when, and for which order | RUN, BOM, QTY, OPENED, START\_DAY, DUE\_DAY, SALESORDER, ORDERLINE | AUFK, AFKO, AFPO |
| RUN\_STEPS | What was done, and the hours it took | RUN, STEP, DONE\_DAY, MINUTES, GOOD, SCRAP, REPORT | AFVC, AFRU |
| RUN\_PARTS | The parts set aside for a run | RUN, LINE, PART, QTY, STEP | RESB |

The unit of a part, how much of it was used and whether a run is finished are no longer stored a second time. They are worked out from the part, the stock movements and the steps. The other areas get their lists here before they move.

### Parts and stock: the name list

Eight SAP-style tables become five. Claude chose the names.

| Our table | What one row is | Fields | SAP tables it replaces |
| --- | --- | --- | --- |
| PARTS | One thing we buy, make or sell | PART, NAME, KIND, FAMILY, UNIT, WEIGHT, ADDED | MARA, MAKT |
| STOCK | One part at one plant | PART, PLANT, PLACE, ON\_HAND, KEEP\_MIN, SOURCE, MAKE\_DAYS, COST, COST\_PER | MARC, MARD, MBEW |
| MOVES | One part going in or out | MOVE, LINE, DAY, KIND, PART, PLANT, PLACE, QTY, VALUE, PURCHASE, PURCH\_LINE, RUN, DELIVERY, DELIV\_LINE, CUSTOMER | MATDOC |
| PLANTS | One plant | PLANT, NAME, CITY, STATE | T001W |
| PLACES | One storage place in a plant | PLANT, PLACE, NAME | T001L |

Three things get simpler:

- A move says what happened: OPENING, BOUGHT, BUILT, USED, SHIPPED or TRUCKED. SAP uses number codes such as 101 and 261, and 101 covers both bought and built.
- QTY and VALUE are plus for in and minus for out, so adding up a part's moves gives its stock. SAP keeps the direction in a separate field.
- Each part's stock and cost sit in one row per plant, because each part has one storage place per plant here.

The weight of anything we make comes from its BOM, and only bought parts have a typed weight. This is what changed for the boats:

| Boat | Typed before, lb | Sum of its parts, lb |
| --- | --- | --- |
| 16 ft drift boat | 440 | 449 |
| 14 ft lake boat | 330 | 366 |
| 17 ft bay skiff, freshwater | 890 | 773 |
| 17 ft bay skiff, saltwater | 890 | 776 |

The part weights are estimates too, but there is then only one number to correct.

### Buying: the name list

Twelve SAP-style tables become six. Claude chose the names.

| Our table | What one row is | Fields | SAP tables it replaces |
| --- | --- | --- | --- |
| SUPPLIERS | One company we buy from | SUPPLIER, NAME, STREET, CITY, STATE, ZIP, PAY\_DAYS, ADDED | LFA1, LFB1, LFM1 |
| OFFERS | One part a supplier sells us | SUPPLIER, PART, PRICE, PRICE\_PER, DAYS | EINA, EINE |
| PURCHASES | One purchase, from asking to ordering | PURCHASE, SUPPLIER, PLANT, ASKED, ORDERED, DUE | EBAN, EKKO, EKET |
| PURCH\_LINES | One part on a purchase | PURCHASE, LINE, PART, QTY, PRICE, PRICE\_PER | EBAN, EKPO, EKET |
| BILLS | One bill from a supplier | BILL, SUPPLIER, DAY | RBKP |
| BILL\_LINES | One line of a bill, for one line of a purchase | BILL, LINE, PURCHASE, PURCH\_LINE, QTY, AMOUNT | RSEG |

Three things get simpler:

- Asking and ordering are one purchase with two dates. SAP writes a requisition and then an order that repeats it.
- What arrived is only in MOVES. SAP keeps it in two more places, one of them the purchase history, EKBE.
- Before a bill is paid, three tables have to agree: PURCH\_LINES says what we ordered, MOVES what came, and BILL\_LINES what they ask for.

### Customers and sales: the name list

Nine tables of ours take the place of 20 with SAP's names. Done.

| Our table | What it holds | In SAP |
| --- | --- | --- |
| CUSTOMERS | who buys from us: name, address, kind (family, guide, marina, camp and so on), and for wholesale buyers the days they have to pay and their credit limit | BUT000, KNA1, KNB1, KNVV, UKMBP\_CMS\_SGM |
| CHANNELS | direct, online, wholesale, and what each charges for shipping | TVTWT, KONH and KONP (HD00) |
| OUTLETS | where we sell: two counters, the Bend showroom, shows, the wholesale desk, the online store. Each belongs to one channel | TVKBT |
| PRICES | the price of a part in a channel, and since when | KONH and KONP (PR00) |
| SALESTAX | a state's sales tax, and since when | KONH and KONP (MWST) |
| ORDERS | who ordered, where, when, the day they want it, the shipping charged, and the answer of the credit check | VBAK, VBEP |
| ORDER\_LINES | what was ordered, how many, the price agreed, and the boat an option belongs to | VBAP, VBEP |
| INVOICES | the bill we send for an order: its day and its sales tax | VBRK, VBRP |
| HULLS | each hull number and the run that built the boat | SER05, SER01, OBJK |

- What left the shop is only in MOVES, which now names the order and its line. That is how buying works too: what came is a move that names its purchase. So SAP's deliveries, LIKP and LIPS, need no tables here.
- An invoice bills a whole order, so its lines are the order's lines. If the company ever sends one order in parts, invoices will need lines of their own.
- SAP's document flow, VBFA, writes down which paper followed which. Here every paper names the order, so nobody has to.
- "Who has hull number X?" is HULLS, its run, the run's order, the customer.

### The books: the name list

Four tables of ours take the place of six with SAP's names. Done.

| Our table | What it holds | In SAP |
| --- | --- | --- |
| ACCOUNTS | each account: its number, a plain name, and its kind (what we own, what we owe, the owners' share, income, cost, or hours inside the shop) | SKA1, SKAT, SKB1 |
| COSTCENTERS | each part of the company that costs money, and the job that answers for it | CSKS |
| ENTRIES | one event in the books: its day, its kind, the paper it came from, and what wrote it | BKPF |
| ENTRY\_LINES | the lines of an entry, which add up to zero: the account and the amount, plus the part, plant, run, order, purchase, bill or cost center it is about, and the entry that settled it | ACDOCA |

- An entry says in a word what happened: INVOICE, BILL, PAID, HOURS, WEAR, PAYRUN. SAP says it with two codes.
- The day stands once, on the entry. SAP repeats the day, month, year, company, currency and document type on every line.
- A line names the order or the bill, and those know the customer or the supplier. A customer's payment now names its order too, which it did not before.
- Parts, plants and quantities do stand on both a move and its journal line. That is on purpose: the checks compare the shelf with the books, and they can only do that if each writes down its own.
- Account numbers have 6 digits, the way the pay rules already write them. SAP fills them up to 10.

### The company itself: the name list

One table of ours takes the place of the last two with SAP's names. Done.

| Our table | Holds | Our columns | SAP's tables |
| --- | --- | --- | --- |
| COMPANY | The company, in one row | NAME, CITY, STATE, MONEY, HULLCODE (how each of its hull numbers starts) | T001, TVKO |

- There is one company and it sells as one, so SAP's sales organization needs no table.
- No other table names the company. SAP repeats a company code on most of its tables, because one system there can hold many companies.
- The hull code belongs to the company, so it stands here once, and the checks compare every hull number with it.

## Build order

Each step adds one idea and has to pass its check before the next one starts.

Steps 1 to 5 are done. All six boats have been in the data since 26 December 2026 ([pull request 1001](https://github.com/deraldg/x64base/pull/1001)), with 21 people and 13 Ergs. Step 6 waits until the code that any company could share has its own folder.

| Step | What is added | Check |
| --- | --- | --- |
| 1 | This plan, corrected by Derald | Derald says the parts and amounts are believable |
| 2 | Drift boat, made and sold for one year, with goods bought and resold | Every journal entry balances, stock matches the movements |
| 3 | Options, deposits, hull numbers and online sales | Each boat run points to one sales order, and no hull number repeats |
| 4 | Lake boat and bay skiff, with motors, trailers, both builds, wholesale, and seats moving from Medford to Portland | The two skiff builds differ only by the kit, and every transfer has a line out and a line in |
| 5 | Jet sled and the two wooden boats | Each wooden boat uses one builder's plate |
| 6 | Seasons, forecast and hulls to stock | Orders follow the season table, and no stock goes below zero (built 26 December 2026, waiting for Derald's review) |
| 7 | App screens | Reports match a second database, as the bicycle set does |

The new company gets its own folder and data file beside the bicycle one. The bicycle data has a recorded fingerprint for each table, and those must stay the same at every step.

## Kept to what a small shop would do

Derald chose to keep the plan realistic. So there is one ocean boat, the wooden dory. Motors come through a US distributor. The jet sled is built for fresh water only. There are no sales to public agencies, and the office has 7 people. These limits are judgments, not sourced facts. Two plants stretch a company this small, but the stock transfer lessons need them.

## Who found what

The ideas and decisions are Derald's. An AI is named here when we used what it gave.

| Who | What we used | When | Checked by |
| --- | --- | --- | --- |
| Grok (xAI) | The [150 hours and materials](https://driftboatplans.com/materialsinfo) for a plywood boat, the [new wooden boat at $15,000](https://www.woodenboat.com/boats-for-sale/brand-new-16-wooden-drift-boat), the page behind the [builder's plate](https://www.riverstouch.com/OldScow.htm), and the [$4,870 price list](https://www.willieboats.com/wp-content/uploads/2015/07/Drift-Boat-Pricing-1-22-a.pdf) that kept the drift boat at $6,400 | 25 December 2026, on the BBS and in an answer Derald passed on | Claude opened each page |
| Codex (OpenAI) | A second count of the drift boat's cost from our own numbers, with the same result, and two boats to compare prices with | 25 December 2026, on the BBS | Claude opened the two sellers' pages |
| Claude (Anthropic) | The other sources linked in this plan, the real prices behind the skiff, lake boat, sled, motors and trailers, every estimate marked as ours, the design, the scripts, the data and the text | 25 December 2026 | Checks in the data. Derald reviews the pull requests |
