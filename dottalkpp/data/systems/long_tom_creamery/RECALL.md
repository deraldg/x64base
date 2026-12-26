# One bad tub

Made by `scripts/ltc_recall.py --page`. Do not edit: run it again. Everything here is made up.

A customer brings one back: Berry yogurt, organic, 6 oz cup. The number on it is **0000000890**: made 2025-12-23, good until 2026-01-06. Nobody knows yet what is wrong. It may be the milk, so everything made from that milk has to come back.

**To call back: 3 batches of 2 kinds. 5 stores got some: 1,308 x Berry yogurt, organic, 6 oz cup; 657 x Plain whole-milk yogurt, organic, 32 oz. Another 4,686 are still at the creamery and must not leave.**

## Back to the milk

The number leads to one run, and the run names the milk that went into it. That milk came from 1 farm.

| Milk batch | Picked up | Farm | Pounds | Still in the tank |
| --- | --- | --- | --: | --: |
| 0000000884 | 2025-12-22 | Marsh Hawk Dairy | 4,604 | 0 |

## Forward to the sister batches

The same milk also went into other vats. The lab passed each batch marked PASSED. A passed test is no proof that nothing is wrong: it looks at a few tubs.

We stop there. These vats also used other milk, which went into other vats, and so on: followed to the end, one tub would call back every vat of the year.

| Batch | Yogurt | Made | Good until | Lab | Filled | Sent | Thrown out | Still here |
| --- | --- | --- | --- | --- | --: | --: | --: | --: |
| 0000000889 | Plain whole-milk yogurt, organic, 32 oz | 2025-12-23 | 2026-01-06 | PASSED | 1,380 | 657 | 0 | 723 |
| 0000000890 | Berry yogurt, organic, 6 oz cup | 2025-12-23 | 2026-01-06 | PASSED | 3,904 | 1,308 | 0 | 2,596 |
| 0000000891 | Plain whole-milk yogurt, organic, 32 oz | 2025-12-23 | 2026-01-06 | PASSED | 1,367 | 0 | 0 | 1,367 |

## Every store to call

| Customer | Name | City | Yogurt | Batch | Sent | How many |
| --- | --- | --- | --- | --- | --- | --: |
| 0010000005 | Three Rivers Co-op | Corvallis | Berry yogurt, organic, 6 oz cup | 0000000890 | 2025-12-31 | 300 |
| 0010000006 | Marysfield Foods | Corvallis | Berry yogurt, organic, 6 oz cup | 0000000890 | 2025-12-31 | 300 |
| 0010000007 | Oakfern Natural Market | Albany | Berry yogurt, organic, 6 oz cup | 0000000890 | 2025-12-31 | 174 |
| 0010000008 | Capitol Hollow Co-op | Salem | Plain whole-milk yogurt, organic, 32 oz | 0000000889 | 2025-12-31 | 363 |
| 0010000008 | Capitol Hollow Co-op | Salem | Berry yogurt, organic, 6 oz cup | 0000000890 | 2025-12-31 | 276 |
| 0010000009 | Santiam Table Foods | Salem | Plain whole-milk yogurt, organic, 32 oz | 0000000889 | 2025-12-31 | 294 |
| 0010000009 | Santiam Table Foods | Salem | Berry yogurt, organic, 6 oz cup | 0000000890 | 2025-12-31 | 258 |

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
