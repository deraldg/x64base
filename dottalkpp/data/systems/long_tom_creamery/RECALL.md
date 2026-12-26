# One bad tub

Made by `scripts/ltc_recall.py --page`. Do not edit: run it again. Everything here is made up.

A customer brings one back: Berry yogurt, organic, 6 oz cup. The number on it is **0000000749**: made 2025-10-02, good until 2025-10-16. Nobody knows yet what is wrong. It may be the milk, so everything made from that milk has to come back.

**To call back: 4 batches of 4 kinds. 15 customers got some: 3,976 x Berry yogurt, organic, 6 oz cup; 1,382 x Plain whole-milk yogurt, organic, 32 oz; 2,664 x Whey, for feed. Another 142 are still at the creamery and must not leave.**

## Back to the milk

The number leads to one run, and the run names the milk that went into it. That milk came from 1 farm.

| Milk batch | Picked up | Farm | Pounds | Still in the tank |
| --- | --- | --- | --: | --: |
| 0000000744 | 2025-10-01 | Marsh Hawk Dairy | 3,015 | 0 |

## Forward to the sister batches

The same milk also went into other vats. The lab passed each batch marked PASSED. A passed test is no proof that nothing is wrong: it looks at a few tubs.

We stop there. These vats also used other milk, which went into other vats, and so on: followed to the end, one tub would call back every vat of the year.

| Batch | What | Made | Good until | Lab | Filled | Sent | Thrown out | Still here |
| --- | --- | --- | --- | --- | --: | --: | --: | --: |
| 0000000748 | Plain whole-milk yogurt, organic, 32 oz | 2025-10-02 | 2025-10-16 | PASSED | 1,382 | 1,382 | 0 | 0 |
| 0000000749 | Berry yogurt, organic, 6 oz cup | 2025-10-02 | 2025-10-16 | PASSED | 3,976 | 3,976 | 0 | 0 |
| 0000000750 | Aged cheese, organic, 2 lb wheel | 2025-10-02 | 2026-10-02 | PASSED | 142 | 0 | 0 | 142 |
| 0000000751 | Whey, for feed | 2025-10-02 | 2025-10-09 |  | 2,664 | 2,664 | 0 | 0 |

## Everyone to call

| Customer | Name | City | What | Batch | Sent | How many |
| --- | --- | --- | --- | --- | --- | --: |
| 0010000002 | Blackberry Alley Market | Eugene | Plain whole-milk yogurt, organic, 32 oz | 0000000748 | 2025-10-07 | 131 |
| 0010000002 | Blackberry Alley Market | Eugene | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-07 | 242 |
| 0010000003 | Millrace Pantry | Springfield | Plain whole-milk yogurt, organic, 32 oz | 0000000748 | 2025-10-07 | 354 |
| 0010000003 | Millrace Pantry | Springfield | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-07 | 300 |
| 0010000004 | Hazel Street Grocers | Eugene | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-10 | 302 |
| 0010000005 | Three Rivers Co-op | Corvallis | Plain whole-milk yogurt, organic, 32 oz | 0000000748 | 2025-10-08 | 348 |
| 0010000005 | Three Rivers Co-op | Corvallis | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-08 | 288 |
| 0010000006 | Marysfield Foods | Corvallis | Plain whole-milk yogurt, organic, 32 oz | 0000000748 | 2025-10-08 | 342 |
| 0010000006 | Marysfield Foods | Corvallis | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-08 | 276 |
| 0010000007 | Oakfern Natural Market | Albany | Plain whole-milk yogurt, organic, 32 oz | 0000000748 | 2025-10-08 | 171 |
| 0010000007 | Oakfern Natural Market | Albany | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-08 | 192 |
| 0010000008 | Capitol Hollow Co-op | Salem | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-08 | 366 |
| 0010000009 | Santiam Table Foods | Salem | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-08 | 282 |
| 0010000010 | Dayflower Grocers | Portland | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-09 | 456 |
| 0010000011 | Eastbank Food Co-op | Portland | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-09 | 468 |
| 0010000012 | Northgate Pantry | Portland | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-09 | 294 |
| 0010000013 | Tillbrook Market | Beaverton | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-09 | 348 |
| 0010000014 | Copperleaf Foods | Newberg | Berry yogurt, organic, 6 oz cup | 0000000749 | 2025-10-09 | 162 |
| 0010000017 | Lantern Cafe | Eugene | Plain whole-milk yogurt, organic, 32 oz | 0000000748 | 2025-10-07 | 36 |
| 0010000021 | Odd Sow Farm | Monroe | Whey, for feed | 0000000751 | 2025-10-03 | 2,664 |

| Customer | Batch | Tubs a store already took off its shelf |
| --- | --- | --: |
| 0010000003 | 0000000749 | 11 |
| 0010000006 | 0000000749 | 19 |
| 0010000007 | 0000000749 | 11 |
| 0010000008 | 0000000749 | 19 |
| 0010000009 | 0000000749 | 22 |
| 0010000011 | 0000000749 | 32 |
| 0010000014 | 0000000749 | 12 |

## Count it yourself

Every line above comes from `MOVES`, where each row is one thing that happened to one batch. Take a pencil:

1. Find the row that says the tub's batch was BUILT. Write down its run.
2. Find the rows where that run USED milk. Write down their batches.
3. Find every row that USED one of those milk batches. Write down the runs.
4. Find what those runs BUILT. These are the batches to call back.
5. Find the rows where one of them was SHIPPED. Each has an order, and the order has the customer.
6. For each batch: filled = sent + thrown out + still here. If not, a tub is missing.

`scripts/recall.dts` does the same in x64base: three views, then six questions. To follow another tub, change one number.
