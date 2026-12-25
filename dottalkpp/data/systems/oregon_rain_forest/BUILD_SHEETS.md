# Build sheets: Ergs, parts, stock and build steps

Written by `scripts/orf_sheets.py` from `scripts/orf_company.py`. Do not edit by hand. Quantities and hours are estimates.
The jet sled and the two wooden boats get their sheets in step 5.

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
| POR-WELD | Welding, Portland | Aluminum welding | Welders, hull jigs, overhead hoist | 1 | 8 | Welding lead |
| POR-COAT | Coating, Portland | Surface preparation, spraying | Spray booth, sanders | 1 | 8 | Coating lead |
| POR-FIT | Final assembly and rigging, Portland | Fitting, wiring, rigging | Hand tools, boat cradles, hoist | 1 | 8 | Rigging lead |
| POR-TEST | Water test, Portland | Boat handling | Launch trailer, gauges | 1 | 8 | Test lead |
| POR-CHECK | Inspection, Portland | Trained inspector | Leak test tank, checklist | 1 | 8 | Inspector |

An hour of work costs $35 at every Erg.

## Made parts on the shelf on January 1

Hulls are welded at a steady pace all year. The others are made in batches when few are left.

| Part | Plant | On the shelf | Batch | Make more below |
|---|---|---|---|---|
| 16 ft drift boat hull, welded | Medford | 20 | one |  |
| 14 ft lake boat hull, welded | Medford | 14 | one |  |
| 17 ft bay skiff hull, welded | Portland | 8 | one |  |
| Rower's seat | Medford | 12 | 10 | 6 |
| Front bench | Medford | 24 | 10 | 14 |
| Front bench | Portland | 10 | by truck |  |
| Anchor system | Medford | 5 | 5 | 3 |
| Storage seat | Medford | 6 | 5 | 4 |
| Storage seat | Portland | 2 | by truck |  |
| Freshwater kit | Medford | 6 | 5 | 4 |
| Freshwater kit | Portland | 4 | 5 | 3 |
| Saltwater kit | Portland | 4 | 5 | 3 |

Bought parts open with enough for the supplier's lead time and four more weeks, then are ordered once a week.

## 16 ft drift boat, complete (`FG-DB16`), Medford

### Bill of materials for one boat

| Part | Number | Quantity | Unit | Offcuts | From |
|---|---|---|---|---|---|
| 16 ft drift boat hull, welded | `SF-DB16-HULL` | 1 | each |  | Medford |
| -- Aluminum plate and sheet, hull | `RM-AL-PLATE` | 245 | lb | 25% | Ostrell Aluminum |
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
| 1 | MED-CUT | 245 lb aluminum plate and sheet, hull (+25%) | Cut and form plate | 6 | Cut hull panels | MED-WELD |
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
| -- Aluminum plate and sheet, hull | `RM-AL-PLATE` | 170 | lb | 25% | Ostrell Aluminum |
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
| 1 | MED-CUT | 170 lb aluminum plate and sheet, hull (+25%) | Cut and form plate | 4 | Cut hull panels | MED-WELD |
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
| -- Aluminum plate and sheet, hull | `RM-AL-PLATE` | 385 | lb | 25% | Ostrell Aluminum |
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
| 1 | POR-CUT | 385 lb aluminum plate and sheet, hull (+25%) | Cut and form plate | 10 | Cut hull panels | POR-WELD |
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
| -- Aluminum plate and sheet, hull | `RM-AL-PLATE` | 385 | lb | 25% | Ostrell Aluminum |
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
| 1 | POR-CUT | 385 lb aluminum plate and sheet, hull (+25%) | Cut and form plate | 10 | Cut hull panels | POR-WELD |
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
