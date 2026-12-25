# Build sheets: parts, stock and build steps

Written by `scripts/orf_sheets.py` from `scripts/orf_company.py`. Do not edit by hand. Quantities and hours are estimates.
Parts marked `--` go into the part above them. The jet sled and the two wooden boats get their sheets in step 5.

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

### Routing

| Operation | Work center | Making | What is done | Hours |
|---|---|---|---|---|
| 1 | Cutting, Medford | 16 ft drift boat hull, welded | Cut and form plate | 6 |
| 2 | Welding, Medford | 16 ft drift boat hull, welded | Weld hull | 22 |
| 3 | Inspection, Medford | 16 ft drift boat hull, welded | Leak test and inspect | 2 |
| 4 | Cutting, Medford | Rower's seat | Cut and bend seat frame | 0.5 |
| 5 | Seat shop, Medford | Rower's seat | Weld frame and lace rope | 1 |
| 6 | Cutting, Medford | Front bench | Cut and bend bench | 0.5 |
| 7 | Seat shop, Medford | Front bench | Weld bench, fit cushions and slide | 1.5 |
| 8 | Coating, Medford | 16 ft drift boat, complete | Coat interior | 3 |
| 9 | Final assembly, Medford | 16 ft drift boat, complete | Final assembly | 10 |
| 10 | Inspection, Medford | 16 ft drift boat, complete | Final inspection | 1 |
| | | | **Total** | **47.5** |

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

### Routing

| Operation | Work center | Making | What is done | Hours |
|---|---|---|---|---|
| 1 | Cutting, Medford | 14 ft lake boat hull, welded | Cut and form plate | 4 |
| 2 | Welding, Medford | 14 ft lake boat hull, welded | Weld hull | 16 |
| 3 | Inspection, Medford | 14 ft lake boat hull, welded | Leak test and inspect | 2 |
| 4 | Cutting, Medford | Front bench | Cut and bend bench | 1 |
| 5 | Seat shop, Medford | Front bench | Weld bench, fit cushions and slide | 3 |
| 6 | Final assembly, Medford | Freshwater kit | Pack kit | 0.25 |
| 7 | Coating, Medford | 14 ft lake boat, complete | Coat interior | 2 |
| 8 | Final assembly, Medford | 14 ft lake boat, complete | Final assembly | 7 |
| 9 | Inspection, Medford | 14 ft lake boat, complete | Final inspection | 1 |
| | | | **Total** | **36.25** |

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

### Routing

| Operation | Work center | Making | What is done | Hours |
|---|---|---|---|---|
| 1 | Cutting, Portland | 17 ft bay skiff hull, welded | Cut and form plate | 10 |
| 2 | Welding, Portland | 17 ft bay skiff hull, welded | Weld hull | 39 |
| 3 | Inspection, Portland | 17 ft bay skiff hull, welded | Leak test and inspect | 3 |
| 4 | Cutting, Medford | Front bench | Cut and bend bench | 1 |
| 5 | Seat shop, Medford | Front bench | Weld bench, fit cushions and slide | 3 |
| 6 | Final assembly and rigging, Portland | Freshwater kit | Pack kit | 0.25 |
| 7 | Coating, Portland | 17 ft bay skiff, freshwater build | Coat interior | 5 |
| 8 | Final assembly and rigging, Portland | 17 ft bay skiff, freshwater build | Final assembly and rigging | 26 |
| 9 | Water test, Portland | 17 ft bay skiff, freshwater build | Water test | 3 |
| 10 | Inspection, Portland | 17 ft bay skiff, freshwater build | Final inspection | 2 |
| | | | **Total** | **92.25** |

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

### Routing

| Operation | Work center | Making | What is done | Hours |
|---|---|---|---|---|
| 1 | Cutting, Portland | 17 ft bay skiff hull, welded | Cut and form plate | 10 |
| 2 | Welding, Portland | 17 ft bay skiff hull, welded | Weld hull | 39 |
| 3 | Inspection, Portland | 17 ft bay skiff hull, welded | Leak test and inspect | 3 |
| 4 | Cutting, Medford | Front bench | Cut and bend bench | 1 |
| 5 | Seat shop, Medford | Front bench | Weld bench, fit cushions and slide | 3 |
| 6 | Final assembly and rigging, Portland | Saltwater kit | Pack kit | 0.25 |
| 7 | Coating, Portland | 17 ft bay skiff, saltwater build | Coat interior | 5 |
| 8 | Final assembly and rigging, Portland | 17 ft bay skiff, saltwater build | Final assembly and rigging | 26 |
| 9 | Water test, Portland | 17 ft bay skiff, saltwater build | Water test | 3 |
| 10 | Inspection, Portland | 17 ft bay skiff, saltwater build | Final inspection | 2 |
| | | | **Total** | **92.25** |
