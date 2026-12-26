# One bad tub

Made by `scripts/ltc_recall.py --page`. Do not edit: run it again. Everything here is made up.

A customer brings back a tub. The number on it is **0000000823**: made 2025-12-22, good until 2026-01-05. Nobody knows yet what is wrong. It may be the milk, so every tub made from that milk has to come back.

**To call back: 3 batches. 2,890 tubs went to 7 stores, and 1,253 are still at the creamery and must not leave.**

## Back to the milk

The number leads to one run, and the run names the milk that went into it. That milk came from 3 farms.

| Milk batch | Picked up | Farm | Pounds | Still in the tank |
| --- | --- | --- | --: | --: |
| 0000000812 | 2025-12-17 | Two Gates Farm | 1,983 | 0 |
| 0000000813 | 2025-12-17 | Quiet Heifer Dairy | 1,031 | 0 |
| 0000000817 | 2025-12-19 | Marsh Hawk Dairy | 2,942 | 0 |

## Forward to the sister batches

The same milk also went into other vats. The lab passed each batch marked PASSED. A passed test is no proof that nothing is wrong: it looks at a few tubs.

We stop there. These vats also used other milk, which went into other vats, and so on: followed to the end, one tub would call back every vat of the year.

| Batch | Made | Good until | Lab | Filled | Sent | Thrown out | Still here |
| --- | --- | --- | --- | --: | --: | --: | --: |
| 0000000816 | 2025-12-18 | 2026-01-01 | PASSED | 1,380 | 1,380 | 0 | 0 |
| 0000000823 | 2025-12-22 | 2026-01-05 | PASSED | 1,387 | 1,387 | 0 | 0 |
| 0000000824 | 2025-12-22 | 2026-01-05 | PASSED | 1,376 | 123 | 0 | 1,253 |

## Every store to call

| Customer | Name | City | Batch | Sent | Tubs |
| --- | --- | --- | --- | --- | --: |
| 0010000003 | Millrace Pantry | Springfield | 0000000816 | 2025-12-30 | 160 |
| 0010000005 | Three Rivers Co-op | Corvallis | 0000000816 | 2025-12-31 | 642 |
| 0010000006 | Marysfield Foods | Corvallis | 0000000816 | 2025-12-31 | 528 |
| 0010000007 | Oakfern Natural Market | Albany | 0000000816 | 2025-12-31 | 8 |
| 0010000007 | Oakfern Natural Market | Albany | 0000000823 | 2025-12-31 | 322 |
| 0010000008 | Capitol Hollow Co-op | Salem | 0000000823 | 2025-12-31 | 636 |
| 0010000009 | Santiam Table Foods | Salem | 0000000823 | 2025-12-31 | 429 |
| 0010000009 | Santiam Table Foods | Salem | 0000000824 | 2025-12-31 | 123 |
| 0010000017 | Lantern Cafe | Eugene | 0000000816 | 2025-12-30 | 42 |

No store has taken any of these tubs off its shelf yet.

## Count it yourself

Every line above comes from `MOVES`, where each row is one thing that happened to one batch. Take a pencil:

1. Find the row that says the tub's batch was BUILT. Write down its run.
2. Find the rows where that run USED milk. Write down their batches.
3. Find every row that USED one of those milk batches. Write down the runs.
4. Find what those runs BUILT. These are the batches to call back.
5. Find the rows where one of them was SHIPPED. Each has an order, and the order has the store.
6. For each batch: filled = sent + thrown out + still here. If not, a tub is missing.

`scripts/recall.dts` does the same in x64base: three views, then six questions. To follow another tub, change one number.
