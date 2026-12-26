# Build sheets: Ergs, parts, stock and build steps

Written by `scripts/orf_sheets.py` from `scripts/orf_company.py`. Do not edit by hand. Quantities and hours are estimates.

## The Ergs

An Erg is what SAP calls a work center: a place where a crew turns inputs into an output, and that output is what
the next Erg takes in. Every Erg has the same parts. Hours open are for one day, and spots are jobs it can hold at once.

| Erg | Place | Skill | Main tools | Spots | Hours open | Answers for it |
|---|---|---|---|---|---|---|
| MED-CUT | Cutting, Medford | Read plans, run shear and brake | Shear, press brake, router table | 1 | 8 | Cutting lead |
| MED-WELD | Welding, Medford | Aluminum welding | Welders, hull jigs, overhead hoist | 2 | 8 | Welding lead |
| MED-SEAT | Seat shop, Medford | Light welding, upholstery | Bench welder, lacing frame | 1 | 8 | Seat shop lead |
| MED-COAT | Coating, Medford | Surface preparation, spraying | Spray booth, sanders | 1 | 8 | Coating lead |
| MED-FIT | Final assembly, Medford | Fitting, wiring, rigging | Hand tools, boat cradles, hoist | 2 | 8 | Assembly lead |
| MED-CHECK | Inspection, Medford | Trained inspector | Leak test tank, checklist | 1 | 8 | Inspector |
| POR-CUT | Cutting, Portland | Read plans, run shear and brake | Shear, press brake, router table | 1 | 8 | Cutting lead |
| POR-WELD | Welding, Portland | Aluminum welding | Welders, hull jigs, overhead hoist | 2 | 8 | Welding lead |
| POR-COAT | Coating, Portland | Surface preparation, spraying | Spray booth, sanders | 1 | 8 | Coating lead |
| POR-FIT | Final assembly and rigging, Portland | Fitting, wiring, rigging | Hand tools, boat cradles, hoist | 2 | 8 | Rigging lead |
| POR-TEST | Water test, Portland | Boat handling | Launch trailer, gauges | 1 | 8 | Test lead |
| POR-CHECK | Inspection, Portland | Trained inspector | Leak test tank, checklist | 1 | 8 | Inspector |
| MED-WOOD | Wood bay, Medford | Wooden boat building | Band saw, planes, clamps, steam box | 1 | 8 | Wooden boat builder |

An hour of work costs $35 at every Erg.

## Made parts on the shelf on January 1

Hulls are welded at a steady pace all year. The others are made in batches when few are left.
A wooden boat has no hull on the shelf: it is built for its order, from the first cut.

| Part | Plant | On the shelf | Batch | Make more below |
|---|---|---|---|---|
| 16 ft drift boat hull, welded | Medford | 20 | one |  |
| 14 ft lake boat hull, welded | Medford | 14 | one |  |
| 17 ft bay skiff hull, welded | Portland | 8 | one |  |
| 18 ft jet sled hull, welded | Portland | 8 | one |  |
| Rower's seat | Medford | 12 | 10 | 6 |
| Front bench | Medford | 24 | 10 | 18 |
| Front bench | Portland | 16 | by truck |  |
| Anchor system | Medford | 7 | 5 | 4 |
| Anchor system | Portland | 3 | by truck |  |
| Storage seat | Medford | 6 | 5 | 4 |
| Storage seat | Portland | 2 | by truck |  |
| Freshwater kit | Medford | 6 | 5 | 4 |
| Freshwater kit | Portland | 6 | 5 | 4 |
| Saltwater kit | Portland | 4 | 5 | 3 |

Bought parts open with enough for the supplier's lead time and four more weeks, then are ordered once a week.
Wood and its fittings are bought for one boat at a time, when its run is opened.

## 16 ft drift boat, complete (`FG-DB16`), Medford

### Bill of materials for one boat

| Part | Number | Quantity | Unit | Offcuts | From |
|---|---|---|---|---|---|
| 16 ft drift boat hull, welded | `SF-DB16-HULL` | 1 | each |  | Medford |
| -- 5052 aluminum plate, hull | `RM-AL-PLATE` | 245 | lb | 25% | Ostrell Aluminum |
| -- Gunwale rail | `RM-RAIL-GUN` | 36 | ft |  | Ostrell Aluminum |
| -- Chine and frame extrusion | `RM-EXT-CHINE` | 32 | ft |  | Ostrell Aluminum |
| -- Welding wire | `RM-WELD-WIRE` | 5 | lb |  | Ostrell Aluminum |
| -- Welding gas | `RM-WELD-GAS` | 150 | cu ft |  | Corvane Fasteners |
| Rower's seat | `SF-SEAT-ROW` | 1 | each |  | Medford |
| -- Aluminum sheet, seats | `RM-AL-SHEET` | 12 | lb | 20% | Ostrell Aluminum |
| -- Seat rope | `RM-SEAT-ROPE` | 40 | ft |  | Harlowick Upholstery |
| -- Fastener set, seat | `RM-FAST-SEAT` | 1 | each |  | Corvane Fasteners |
| Front bench | `SF-BENCH-FRT` | 1 | each |  | Medford |
| -- Aluminum sheet, seats | `RM-AL-SHEET` | 22 | lb | 20% | Ostrell Aluminum |
| -- Bench cushion | `RM-CUSHION` | 2 | each |  | Harlowick Upholstery |
| -- Seat slide set | `RM-SLIDE-SET` | 1 | each |  | Corvane Fasteners |
| Aluminum diamond plate, floor | `RM-AL-DIAMOND` | 60 | lb | 15% | Ostrell Aluminum |
| Oarlock block | `RM-OAR-BLOCK` | 4 | each |  | Tamrel Marine Supply |
| Oarlock | `RM-OARLOCK` | 2 | each |  | Tamrel Marine Supply |
| Foot brace | `RM-FOOT-BRACE` | 1 | each |  | Tamrel Marine Supply |
| Gunwale guard | `RM-GUARD` | 36 | ft |  | Tamrel Marine Supply |
| Interior coating | `RM-COATING` | 1 | gallon |  | Tamrel Marine Supply |
| Bow and transom eye | `RM-EYE` | 3 | each |  | Corvane Fasteners |
| Hull number plate, blank | `RM-HULL-PLATE` | 2 | each |  | Corvane Fasteners |
| Fastener set, boat | `RM-FAST-BOAT` | 1 | each |  | Corvane Fasteners |

### From Erg to Erg

Amounts taken in are for one hull, seat or boat; hours are for the whole boat.

| Step | Erg | Takes in | Process | Hours | Makes | Feeds |
|---|---|---|---|---|---|---|
| 1 | MED-CUT | 245 lb 5052 aluminum plate, hull (+25%) | Cut and form plate | 6 | Cut hull panels | MED-WELD |
| 2 | MED-WELD | Cut hull panels; 36 ft gunwale rail; 32 ft chine and frame extrusion; 5 lb welding wire; 150 cu ft welding gas | Weld hull | 22 | Welded hull, not tested | MED-CHECK |
| 3 | MED-CHECK | Welded hull, not tested | Leak test and inspect | 2 | 16 ft drift boat hull, welded | MED-COAT |
| 4 | MED-CUT | 12 lb aluminum sheet, seats (+20%) | Cut and bend seat frame | 0.5 | Cut seat frame | MED-SEAT |
| 5 | MED-SEAT | Cut seat frame; 40 ft seat rope; 1 fastener set, seat | Weld frame and lace rope | 1 | Rower's seat | MED-FIT |
| 6 | MED-CUT | 22 lb aluminum sheet, seats (+20%) | Cut and bend bench | 0.5 | Cut bench | MED-SEAT |
| 7 | MED-SEAT | Cut bench; 2 bench cushion; 1 seat slide set | Weld bench, fit cushions and slide | 1.5 | Front bench | MED-FIT |
| 8 | MED-COAT | 1 16 ft drift boat hull, welded; 1 gallon interior coating | Coat interior | 3 | Coated hull | MED-FIT |
| 9 | MED-FIT | Coated hull; 1 rower's seat; 1 front bench; 60 lb aluminum diamond plate, floor (+15%); 4 oarlock block; 2 oarlock; 1 foot brace; 36 ft gunwale guard; 3 bow and transom eye; 2 hull number plate, blank; 1 fastener set, boat | Final assembly | 10 | Assembled boat | MED-CHECK |
| 10 | MED-CHECK | Assembled boat | Final inspection | 1 | 16 ft drift boat, complete | Customer |
| | | | **Total** | **47.5** | | |

## 14 ft lake boat, complete (`FG-LB14`), Medford

### Bill of materials for one boat

| Part | Number | Quantity | Unit | Offcuts | From |
|---|---|---|---|---|---|
| 14 ft lake boat hull, welded | `SF-LB14-HULL` | 1 | each |  | Medford |
| -- 5052 aluminum plate, hull | `RM-AL-PLATE` | 170 | lb | 25% | Ostrell Aluminum |
| -- Gunwale rail | `RM-RAIL-GUN` | 30 | ft |  | Ostrell Aluminum |
| -- Chine and frame extrusion | `RM-EXT-CHINE` | 20 | ft |  | Ostrell Aluminum |
| -- Welding wire | `RM-WELD-WIRE` | 4 | lb |  | Ostrell Aluminum |
| -- Welding gas | `RM-WELD-GAS` | 120 | cu ft |  | Corvane Fasteners |
| Front bench | `SF-BENCH-FRT` | 2 | each |  | Medford |
| -- Aluminum sheet, seats | `RM-AL-SHEET` | 44 | lb | 20% | Ostrell Aluminum |
| -- Bench cushion | `RM-CUSHION` | 4 | each |  | Harlowick Upholstery |
| -- Seat slide set | `RM-SLIDE-SET` | 2 | each |  | Corvane Fasteners |
| Aluminum diamond plate, floor | `RM-AL-DIAMOND` | 40 | lb | 15% | Ostrell Aluminum |
| Flotation foam set, lake boat | `RM-FOAM-LAKE` | 1 | each |  | Tamrel Marine Supply |
| Fuel line and light set | `RM-WIRE-LAKE` | 1 | each |  | Tamrel Marine Supply |
| Freshwater kit | `SF-KIT-FRESH` | 1 | each |  | Medford |
| -- Magnesium anode, fresh water | `RM-ANODE-MG` | 2 | each |  | Tamrel Marine Supply |
| -- Fastener set, plated | `RM-FAST-ZINC` | 1 | each |  | Corvane Fasteners |
| Interior coating | `RM-COATING` | 1 | gallon |  | Tamrel Marine Supply |
| Gunwale guard | `RM-GUARD` | 30 | ft |  | Tamrel Marine Supply |
| Bow and transom eye | `RM-EYE` | 3 | each |  | Corvane Fasteners |
| Hull number plate, blank | `RM-HULL-PLATE` | 2 | each |  | Corvane Fasteners |
| Fastener set, boat | `RM-FAST-BOAT` | 1 | each |  | Corvane Fasteners |

### From Erg to Erg

Amounts taken in are for one hull, seat or boat; hours are for the whole boat.

| Step | Erg | Takes in | Process | Hours | Makes | Feeds |
|---|---|---|---|---|---|---|
| 1 | MED-CUT | 170 lb 5052 aluminum plate, hull (+25%) | Cut and form plate | 4 | Cut hull panels | MED-WELD |
| 2 | MED-WELD | Cut hull panels; 30 ft gunwale rail; 20 ft chine and frame extrusion; 4 lb welding wire; 120 cu ft welding gas | Weld hull | 16 | Welded hull, not tested | MED-CHECK |
| 3 | MED-CHECK | Welded hull, not tested | Leak test and inspect | 2 | 14 ft lake boat hull, welded | MED-COAT |
| 4 | MED-CUT | 22 lb aluminum sheet, seats (+20%) | Cut and bend bench | 1 | Cut bench | MED-SEAT |
| 5 | MED-SEAT | Cut bench; 2 bench cushion; 1 seat slide set | Weld bench, fit cushions and slide | 3 | Front bench | MED-FIT |
| 6 | MED-FIT | 2 magnesium anode, fresh water; 1 fastener set, plated | Pack kit | 0.25 | Freshwater kit | MED-FIT |
| 7 | MED-COAT | 1 14 ft lake boat hull, welded; 1 gallon interior coating | Coat interior | 2 | Coated hull | MED-FIT |
| 8 | MED-FIT | Coated hull; 2 front bench; 40 lb aluminum diamond plate, floor (+15%); 1 flotation foam set, lake boat; 1 fuel line and light set; 1 freshwater kit; 30 ft gunwale guard; 3 bow and transom eye; 2 hull number plate, blank; 1 fastener set, boat | Final assembly | 7 | Assembled boat | MED-CHECK |
| 9 | MED-CHECK | Assembled boat | Final inspection | 1 | 14 ft lake boat, complete | Customer |
| | | | **Total** | **36.25** | | |

## 17 ft bay skiff, freshwater build (`FG-BS17-F`), Portland

### Bill of materials for one boat

| Part | Number | Quantity | Unit | Offcuts | From |
|---|---|---|---|---|---|
| 17 ft bay skiff hull, welded | `SF-BS17-HULL` | 1 | each |  | Portland |
| -- 5052 aluminum plate, hull | `RM-AL-PLATE` | 385 | lb | 25% | Ostrell Aluminum |
| -- Gunwale rail | `RM-RAIL-GUN` | 38 | ft |  | Ostrell Aluminum |
| -- Chine and frame extrusion | `RM-EXT-CHINE` | 80 | ft |  | Ostrell Aluminum |
| -- Welding wire | `RM-WELD-WIRE` | 9 | lb |  | Ostrell Aluminum |
| -- Welding gas | `RM-WELD-GAS` | 270 | cu ft |  | Corvane Fasteners |
| Front bench | `SF-BENCH-FRT` | 2 | each |  | Medford |
| -- Aluminum sheet, seats | `RM-AL-SHEET` | 44 | lb | 20% | Ostrell Aluminum |
| -- Bench cushion | `RM-CUSHION` | 4 | each |  | Harlowick Upholstery |
| -- Seat slide set | `RM-SLIDE-SET` | 2 | each |  | Corvane Fasteners |
| Aluminum diamond plate, floor | `RM-AL-DIAMOND` | 90 | lb | 15% | Ostrell Aluminum |
| Fuel, steering and wiring set | `RM-WIRE-SKIFF` | 1 | each |  | Tamrel Marine Supply |
| Flotation foam set, bay skiff | `RM-FOAM-SKIFF` | 1 | each |  | Tamrel Marine Supply |
| Freshwater kit | `SF-KIT-FRESH` | 1 | each |  | Portland |
| -- Magnesium anode, fresh water | `RM-ANODE-MG` | 2 | each |  | Tamrel Marine Supply |
| -- Fastener set, plated | `RM-FAST-ZINC` | 1 | each |  | Corvane Fasteners |
| Interior coating | `RM-COATING` | 2 | gallon |  | Tamrel Marine Supply |
| Hull number plate, blank | `RM-HULL-PLATE` | 2 | each |  | Corvane Fasteners |

### From Erg to Erg

Amounts taken in are for one hull, seat or boat; hours are for the whole boat.

| Step | Erg | Takes in | Process | Hours | Makes | Feeds |
|---|---|---|---|---|---|---|
| 1 | POR-CUT | 385 lb 5052 aluminum plate, hull (+25%) | Cut and form plate | 10 | Cut hull panels | POR-WELD |
| 2 | POR-WELD | Cut hull panels; 38 ft gunwale rail; 80 ft chine and frame extrusion; 9 lb welding wire; 270 cu ft welding gas | Weld hull | 39 | Welded hull, not tested | POR-CHECK |
| 3 | POR-CHECK | Welded hull, not tested | Leak test and inspect | 3 | 17 ft bay skiff hull, welded | POR-COAT |
| 4 | MED-CUT | 22 lb aluminum sheet, seats (+20%) | Cut and bend bench | 1 | Cut bench | MED-SEAT |
| 5 | MED-SEAT | Cut bench; 2 bench cushion; 1 seat slide set | Weld bench, fit cushions and slide | 3 | Front bench | POR-FIT |
| 6 | POR-FIT | 2 magnesium anode, fresh water; 1 fastener set, plated | Pack kit | 0.25 | Freshwater kit | POR-FIT |
| 7 | POR-COAT | 1 17 ft bay skiff hull, welded; 2 gallon interior coating | Coat interior | 5 | Coated hull | POR-FIT |
| 8 | POR-FIT | Coated hull; 2 front bench; 90 lb aluminum diamond plate, floor (+15%); 1 fuel, steering and wiring set; 1 flotation foam set, bay skiff; 1 freshwater kit; 2 hull number plate, blank | Final assembly and rigging | 26 | Rigged boat | POR-TEST |
| 9 | POR-TEST | Rigged boat | Water test | 3 | Water-tested boat | POR-CHECK |
| 10 | POR-CHECK | Water-tested boat | Final inspection | 2 | 17 ft bay skiff, freshwater build | Customer |
| | | | **Total** | **92.25** | | |

## 17 ft bay skiff, saltwater build (`FG-BS17-S`), Portland

### Bill of materials for one boat

| Part | Number | Quantity | Unit | Offcuts | From |
|---|---|---|---|---|---|
| 17 ft bay skiff hull, welded | `SF-BS17-HULL` | 1 | each |  | Portland |
| -- 5052 aluminum plate, hull | `RM-AL-PLATE` | 385 | lb | 25% | Ostrell Aluminum |
| -- Gunwale rail | `RM-RAIL-GUN` | 38 | ft |  | Ostrell Aluminum |
| -- Chine and frame extrusion | `RM-EXT-CHINE` | 80 | ft |  | Ostrell Aluminum |
| -- Welding wire | `RM-WELD-WIRE` | 9 | lb |  | Ostrell Aluminum |
| -- Welding gas | `RM-WELD-GAS` | 270 | cu ft |  | Corvane Fasteners |
| Front bench | `SF-BENCH-FRT` | 2 | each |  | Medford |
| -- Aluminum sheet, seats | `RM-AL-SHEET` | 44 | lb | 20% | Ostrell Aluminum |
| -- Bench cushion | `RM-CUSHION` | 4 | each |  | Harlowick Upholstery |
| -- Seat slide set | `RM-SLIDE-SET` | 2 | each |  | Corvane Fasteners |
| Aluminum diamond plate, floor | `RM-AL-DIAMOND` | 90 | lb | 15% | Ostrell Aluminum |
| Fuel, steering and wiring set | `RM-WIRE-SKIFF` | 1 | each |  | Tamrel Marine Supply |
| Flotation foam set, bay skiff | `RM-FOAM-SKIFF` | 1 | each |  | Tamrel Marine Supply |
| Saltwater kit | `SF-KIT-SALT` | 1 | each |  | Portland |
| -- Aluminum anode, salt water | `RM-ANODE-AL` | 3 | each |  | Tamrel Marine Supply |
| -- Fastener set, stainless | `RM-FAST-SS` | 1 | each |  | Corvane Fasteners |
| -- Sealed connector set | `RM-CONN-SEAL` | 1 | each |  | Tamrel Marine Supply |
| Interior coating | `RM-COATING` | 2 | gallon |  | Tamrel Marine Supply |
| Hull number plate, blank | `RM-HULL-PLATE` | 2 | each |  | Corvane Fasteners |

### From Erg to Erg

Amounts taken in are for one hull, seat or boat; hours are for the whole boat.

| Step | Erg | Takes in | Process | Hours | Makes | Feeds |
|---|---|---|---|---|---|---|
| 1 | POR-CUT | 385 lb 5052 aluminum plate, hull (+25%) | Cut and form plate | 10 | Cut hull panels | POR-WELD |
| 2 | POR-WELD | Cut hull panels; 38 ft gunwale rail; 80 ft chine and frame extrusion; 9 lb welding wire; 270 cu ft welding gas | Weld hull | 39 | Welded hull, not tested | POR-CHECK |
| 3 | POR-CHECK | Welded hull, not tested | Leak test and inspect | 3 | 17 ft bay skiff hull, welded | POR-COAT |
| 4 | MED-CUT | 22 lb aluminum sheet, seats (+20%) | Cut and bend bench | 1 | Cut bench | MED-SEAT |
| 5 | MED-SEAT | Cut bench; 2 bench cushion; 1 seat slide set | Weld bench, fit cushions and slide | 3 | Front bench | POR-FIT |
| 6 | POR-FIT | 3 aluminum anode, salt water; 1 fastener set, stainless; 1 sealed connector set | Pack kit | 0.25 | Saltwater kit | POR-FIT |
| 7 | POR-COAT | 1 17 ft bay skiff hull, welded; 2 gallon interior coating | Coat interior | 5 | Coated hull | POR-FIT |
| 8 | POR-FIT | Coated hull; 2 front bench; 90 lb aluminum diamond plate, floor (+15%); 1 fuel, steering and wiring set; 1 flotation foam set, bay skiff; 1 saltwater kit; 2 hull number plate, blank | Final assembly and rigging | 26 | Rigged boat | POR-TEST |
| 9 | POR-TEST | Rigged boat | Water test | 3 | Water-tested boat | POR-CHECK |
| 10 | POR-CHECK | Water-tested boat | Final inspection | 2 | 17 ft bay skiff, saltwater build | Customer |
| | | | **Total** | **92.25** | | |

## 18 ft jet sled, complete (`FG-JS18`), Portland

### Bill of materials for one boat

| Part | Number | Quantity | Unit | Offcuts | From |
|---|---|---|---|---|---|
| 18 ft jet sled hull, welded | `SF-JS18-HULL` | 1 | each |  | Portland |
| -- 5052 aluminum plate, hull | `RM-AL-PLATE` | 450 | lb | 25% | Ostrell Aluminum |
| -- Gunwale rail | `RM-RAIL-GUN` | 40 | ft |  | Ostrell Aluminum |
| -- Chine and frame extrusion | `RM-EXT-CHINE` | 90 | ft |  | Ostrell Aluminum |
| -- Welding wire | `RM-WELD-WIRE` | 10 | lb |  | Ostrell Aluminum |
| -- Welding gas | `RM-WELD-GAS` | 300 | cu ft |  | Corvane Fasteners |
| Front bench | `SF-BENCH-FRT` | 2 | each |  | Medford |
| -- Aluminum sheet, seats | `RM-AL-SHEET` | 44 | lb | 20% | Ostrell Aluminum |
| -- Bench cushion | `RM-CUSHION` | 4 | each |  | Harlowick Upholstery |
| -- Seat slide set | `RM-SLIDE-SET` | 2 | each |  | Corvane Fasteners |
| Aluminum diamond plate, floor | `RM-AL-DIAMOND` | 110 | lb | 15% | Ostrell Aluminum |
| Fuel, steering and wiring set, larger | `RM-WIRE-SLED` | 1 | each |  | Tamrel Marine Supply |
| Flotation foam set, jet sled | `RM-FOAM-SLED` | 1 | each |  | Tamrel Marine Supply |
| Freshwater kit | `SF-KIT-FRESH` | 1 | each |  | Portland |
| -- Magnesium anode, fresh water | `RM-ANODE-MG` | 2 | each |  | Tamrel Marine Supply |
| -- Fastener set, plated | `RM-FAST-ZINC` | 1 | each |  | Corvane Fasteners |
| Interior coating | `RM-COATING` | 2 | gallon |  | Tamrel Marine Supply |
| Bow and transom eye | `RM-EYE` | 3 | each |  | Corvane Fasteners |
| Hull number plate, blank | `RM-HULL-PLATE` | 2 | each |  | Corvane Fasteners |

### From Erg to Erg

Amounts taken in are for one hull, seat or boat; hours are for the whole boat.

| Step | Erg | Takes in | Process | Hours | Makes | Feeds |
|---|---|---|---|---|---|---|
| 1 | POR-CUT | 450 lb 5052 aluminum plate, hull (+25%) | Cut and form plate | 11 | Cut hull panels | POR-WELD |
| 2 | POR-WELD | Cut hull panels; 40 ft gunwale rail; 90 ft chine and frame extrusion; 10 lb welding wire; 300 cu ft welding gas | Weld hull | 46 | Welded hull, not tested | POR-CHECK |
| 3 | POR-CHECK | Welded hull, not tested | Leak test and inspect | 3 | 18 ft jet sled hull, welded | POR-COAT |
| 4 | MED-CUT | 22 lb aluminum sheet, seats (+20%) | Cut and bend bench | 1 | Cut bench | MED-SEAT |
| 5 | MED-SEAT | Cut bench; 2 bench cushion; 1 seat slide set | Weld bench, fit cushions and slide | 3 | Front bench | POR-FIT |
| 6 | POR-FIT | 2 magnesium anode, fresh water; 1 fastener set, plated | Pack kit | 0.25 | Freshwater kit | POR-FIT |
| 7 | POR-COAT | 1 18 ft jet sled hull, welded; 2 gallon interior coating | Coat interior | 6 | Coated hull | POR-FIT |
| 8 | POR-FIT | Coated hull; 2 front bench; 110 lb aluminum diamond plate, floor (+15%); 1 fuel, steering and wiring set, larger; 1 flotation foam set, jet sled; 1 freshwater kit; 3 bow and transom eye; 2 hull number plate, blank | Final assembly and rigging | 38 | Rigged boat | POR-TEST |
| 9 | POR-TEST | Rigged boat | Water test | 4 | Water-tested boat | POR-CHECK |
| 10 | POR-CHECK | Water-tested boat | Final inspection | 2 | 18 ft jet sled, complete | Customer |
| | | | **Total** | **114.25** | | |

## 14 ft river double-ender, complete (`FG-DE14`), Medford

### Bill of materials for one boat

| Part | Number | Quantity | Unit | Offcuts | From |
|---|---|---|---|---|---|
| Marine plywood, 1/4 inch, sides | `RM-PLY-SIDE` | 2.4 | sheet | 25% | Aldervane Marine Lumber |
| Marine plywood, 1/2 inch, bottom | `RM-PLY-BOTTOM` | 1.6 | sheet | 25% | Aldervane Marine Lumber |
| Frame lumber | `RM-LUMBER` | 48 | board foot | 25% | Aldervane Marine Lumber |
| Gunwale and chine strip | `RM-WOOD-STRIP` | 64 | ft |  | Aldervane Marine Lumber |
| Epoxy | `RM-EPOXY` | 2 | gallon |  | Aldervane Marine Lumber |
| Brass screw set | `RM-FAST-BRASS` | 1 | each |  | Corvane Fasteners |
| Paint and varnish | `RM-PAINT` | 2 | gallon |  | Aldervane Marine Lumber |
| Brass oarlock and socket | `RM-LOCK-BRASS` | 2 | each |  | Tamrel Marine Supply |
| Builder's plate, numbered brass | `RM-BRASS-PLATE` | 1 | each |  | Corvane Fasteners |
| Hull number plate, blank | `RM-HULL-PLATE` | 2 | each |  | Corvane Fasteners |

### From Erg to Erg

Amounts taken in are for one hull, seat or boat; hours are for the whole boat.

| Step | Erg | Takes in | Process | Hours | Makes | Feeds |
|---|---|---|---|---|---|---|
| 1 | MED-WOOD | 2.4 sheet marine plywood, 1/4 inch, sides (+25%); 1.6 sheet marine plywood, 1/2 inch, bottom (+25%); 48 board foot frame lumber (+25%) | Lay out and cut panels and frames | 22 | Cut panels and frames | MED-WOOD |
| 2 | MED-WOOD | Cut panels and frames | Set up frames, stem and transom | 30 | Frames standing | MED-WOOD |
| 3 | MED-WOOD | Frames standing; 2 gallon epoxy; 1 brass screw set | Bend on and fasten sides and bottom | 38 | Closed hull | MED-WOOD |
| 4 | MED-WOOD | Closed hull; 64 ft gunwale and chine strip | Fit gunwales and seats | 26 | Boat in bare wood | MED-COAT |
| 5 | MED-COAT | Boat in bare wood; 2 gallon paint and varnish | Sand, paint and varnish | 24 | Painted boat | MED-WOOD |
| 6 | MED-WOOD | Painted boat; 2 brass oarlock and socket; 1 builder's plate, numbered brass; 2 hull number plate, blank | Fit metal fittings and builder's plate | 6 | Finished boat, not tested | MED-CHECK |
| 7 | MED-CHECK | Finished boat, not tested | Leak test and final inspection | 4 | 14 ft river double-ender, complete | Customer |
| | | | **Total** | **150** | | |

## 20 ft surf dory, complete (`FG-SD20`), Medford

### Bill of materials for one boat

| Part | Number | Quantity | Unit | Offcuts | From |
|---|---|---|---|---|---|
| Marine plywood, 1/4 inch, sides | `RM-PLY-SIDE` | 4 | sheet | 25% | Aldervane Marine Lumber |
| Marine plywood, 1/2 inch, bottom | `RM-PLY-BOTTOM` | 3.2 | sheet | 25% | Aldervane Marine Lumber |
| Frame lumber | `RM-LUMBER` | 104 | board foot | 25% | Aldervane Marine Lumber |
| Gunwale and chine strip | `RM-WOOD-STRIP` | 90 | ft |  | Aldervane Marine Lumber |
| Epoxy | `RM-EPOXY` | 5 | gallon |  | Aldervane Marine Lumber |
| Bronze fastener set | `RM-FAST-BRONZE` | 1 | each |  | Corvane Fasteners |
| Paint and varnish | `RM-PAINT` | 4 | gallon |  | Aldervane Marine Lumber |
| Bronze oarlock and socket | `RM-LOCK-BRONZE` | 2 | each |  | Tamrel Marine Supply |
| Bronze bow and transom eye | `RM-EYE-BRONZE` | 3 | each |  | Tamrel Marine Supply |
| Builder's plate, numbered brass | `RM-BRASS-PLATE` | 1 | each |  | Corvane Fasteners |
| Hull number plate, blank | `RM-HULL-PLATE` | 2 | each |  | Corvane Fasteners |

### From Erg to Erg

Amounts taken in are for one hull, seat or boat; hours are for the whole boat.

| Step | Erg | Takes in | Process | Hours | Makes | Feeds |
|---|---|---|---|---|---|---|
| 1 | MED-WOOD | 4 sheet marine plywood, 1/4 inch, sides (+25%); 3.2 sheet marine plywood, 1/2 inch, bottom (+25%); 104 board foot frame lumber (+25%) | Lay out and cut panels and frames | 26 | Cut panels and frames | MED-WOOD |
| 2 | MED-WOOD | Cut panels and frames | Set up frames, stem and transom | 34 | Frames standing | MED-WOOD |
| 3 | MED-WOOD | Frames standing; 5 gallon epoxy; 1 bronze fastener set | Bend on and fasten sides and bottom | 44 | Closed hull | MED-WOOD |
| 4 | MED-WOOD | Closed hull; 90 ft gunwale and chine strip | Fit gunwales and seats | 26 | Boat in bare wood | MED-COAT |
| 5 | MED-COAT | Boat in bare wood; 4 gallon paint and varnish | Sand, paint and varnish | 28 | Painted boat | MED-WOOD |
| 6 | MED-WOOD | Painted boat; 2 bronze oarlock and socket; 3 bronze bow and transom eye; 1 builder's plate, numbered brass; 2 hull number plate, blank | Fit metal fittings and builder's plate | 7 | Finished boat, not tested | MED-CHECK |
| 7 | MED-CHECK | Finished boat, not tested | Leak test and final inspection | 5 | 20 ft surf dory, complete | Customer |
| | | | **Total** | **170** | | |
