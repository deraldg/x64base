# Rushmore-style selection, step S0: baseline timings (no code)

Date: 2026-12-20 (Pacific). Build: development cc17bfa3, Linux cloud (4 cores), Release,
LMDB index mode (DOTTALK_SYSTEM_DEPS=ON). Thread "Add Rushmore-style index-assisted selection".
Rushmore is the technique of the Fox Software development team led by Dr. David Fulton (FoxPro 2.0), later Microsoft's; x64base calls its
own engine Rangefinder (index-assisted selection).

Table R1M: 1,000,000 rows, CREATE X64 (A N(10,0), B C(20), G C(6), C N(12,2), D D), loaded by
IMPORTSQL from the same generator the columnar C0c check uses (A = 0..999999 in table order,
G = 1000 distinct values, C = (i mod 10000)/100, D = 1992-01-01 + (i*37 mod 2557) days).
Tags A, C, D, G (LMDB-backed CDX, INDEX ON, built 2026-12-20, so post-D1). SET COLUMNAR OFF.
Best of 3 runs, one `dottalkpp --script` per run; start-up + open is 0.004 s on Linux.
Raw output: s0_out.txt; harness: s0.py (both beside this file). All answers agreed across
every method below.

## Results (seconds)

| Condition (rows matched) | COUNT FOR | SUM / AVG / MAX C FOR | LOCATE FOR (first hit) | SQLSEL no tags | SQLSEL with tags |
|---|---|---|---|---|---|
| A >= 500000 AND A < 500100 (100, in table order) | 0.071 | 2.00 / 2.01 / 2.03 | 1.55 (rec 500001) | 0.51 | 0.007 (seek A, 101 candidates) |
| C = 9 (100, scattered) | 0.067 | 2.29 / 2.30 / 2.25 | 0.009 (rec 901) | 0.38 | 0.006 (seek C, 100) |
| G = 'G0042' (1000, text) | 0.072 | 1.94 / 1.96 / 1.98 | 0.008 (rec 43) | 0.54 | 0.010 (seek G, 1000) |
| C > 50 (499,900, broad) | 0.066 | 2.31 / 2.37 / 2.35 | 0.021 | 0.62 | 0.64 (seek declined, cost rule) |
| D in Feb 1992 (11,341) | 0.113 | 2.79 / 2.78 / 2.78 | 0.009 | 0.86 | 0.063 (seek D, 23,856 candidates) |

Attaching tags, or SET ORDER TO TAG A, changes none of the FOR numbers (they never use an
index), except that LOCATE under ORDER A costs about 0.03 s more to reach the same record.

## What S0 shows

1. **SUM/AVG/MAX FOR is 28-30x COUNT FOR** on every condition (2.0-2.8 s vs 0.07-0.11 s). The
   aggregate commands run their own per-row loop with the full evaluator. Moving them onto the
   shared selector (ruling R-k, next after S1) should bring them close to COUNT FOR. No index
   needed.
2. **COUNT FOR is already flat at about 0.07 s per 1M rows.** An index set could bring a narrow
   COUNT FOR to about 0.01 s, as SQLSEL's seek does: a real but small win on warm Linux.
3. **LOCATE FOR is the one FOR command where an index matters a lot.** When the first match is
   far into the table (A >= 500000), LOCATE takes 1.55 s, because it evaluates row by row
   (`match_current`, full evaluator, no bound fast path). A seek would land on record 500001 at
   once. LOCATE/CONTINUE are already on `scan_selector`, so S2 covers them.
4. **New finding, SQLSEL date ranges:** `D >= DATE '1992-02-01' AND D < DATE '1992-03-01'` is
   seeked on its upper bound alone (23,856 candidates for 11,341 rows). Each date term becomes
   its own probe; the lower-bound probe (about 975,000 keys) fails the cost rule and is dropped.
   Numeric terms on one field are merged into one [low, high] scan; date terms are not. For a late
   month the upper bound alone would fail the cost rule too, and the query would scan. The fix
   (merge same-field date bounds, as numbers already are) belongs in the shared probe right after
   S1, where SQLSEL and FOR both get it.
5. The SQLSEL row path is 5-10x the FOR path on the same scan (0.38-0.86 s vs 0.07-0.11 s),
   matching the columnar comparison. Out of scope here.
