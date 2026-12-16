# TPC-H-derived queries through RelTalk: SF0.001 results and SF1 projection (2026-12-15 PT)

Status: review-needed. member.ai.claude, thread "Run TPC-H SF1 through RelTalk". Numbers are
TPC-H-derived, not TPC-H results. Ports and runner: `../reltalk/` (README there).

## Short answer

RelTalk can answer all 22 queries. At SF0.001 the ports agree with DuckDB on 21 of 22, plus all 7
parameter variants (28 PASS, 1 FAIL). The one FAIL (Q09) is a data artifact of the tiny scale factor,
explained below, not a wrong port.

It cannot run SF1 in any useful time. A relation hop scans the child table from the top instead of
seeking an index, so every join costs (parent rows) x (child rows). From SF0.001 to SF1 both sides grow
1,000x, so join time grows about 1,000,000x. Projected SF1 total: about 3.0e8 s, roughly 9.5 years
of one core, against 692 s for SQLSEL and 1.05 s for DuckDB on the same tag engine and data.

## Setup

- Engine: comparison tag `comparison-baseline-2026-12-15` (e3cb13a65), Linux Release build in the cloud
  container (Grimwood run of the same ports with the Windows tag exe: pending, see the end).
- Data: `tpch_bundle.py gen --sf 0.001` (DuckDB dbgen): lineitem 6,005, orders 1,500, customer 150,
  part 200, partsupp 800, supplier 10, nation 25, region 5. The SQLSEL oracle on the same tables:
  23/23 PASS (7 empty on both sides).
- One engine process per port; DuckDB 2.0.0 is the oracle (multiset compare, dates YYYYMMDD, numbers
  within a cent).

## Results (SF0.001, cloud, one process each)

"Walk" = time inside TUPEXPORT / REL ENUM (the RelTalk joins); "other" = everything else in the
process (AUTODBF, SORT, SCAN, start-up). SF1 projection = walk x 1,000,000 + other x 1,000 (order of
magnitude only; the SF1 hop probe checks the per-row cost).

| Query | Verdict | Rows | Process s | Walk s | Other s | SF1 projection |
|---|---|---:|---:|---:|---:|---|
| Q01 | PASS | 4 | 1.76 | 0.00 | 1.76 | ~30 min (no join) |
| Q02 | PASS | 0 | 0.62 | 0.60 | 0.01 | ~7 days |
| Q02/v1 | PASS | 4 | 0.63 | 0.61 | 0.02 | |
| Q03 | PASS | 8 | 25.15 | 25.11 | 0.05 | ~290 days |
| Q04 | PASS | 5 | 22.79 | 22.68 | 0.11 | ~260 days |
| Q05 | PASS | 0 | 26.07 | 26.06 | 0.01 | ~300 days |
| Q05/v1 | PASS | 2 | 26.01 | 25.98 | 0.04 | |
| Q06 | PASS | 1 | 0.09 | 0.00 | 0.09 | ~1.5 min (no join) |
| Q07 | PASS | 0 | 26.03 | 26.02 | 0.01 | ~300 days |
| Q07/v1 | PASS | 4 | 26.11 | 26.00 | 0.10 | |
| Q08 | PASS | 2 | 29.74 | 29.70 | 0.04 | ~340 days |
| Q09 | FAIL | 60 | 37.72 | 37.06 | 0.67 | ~430 days |
| Q10 | PASS | 20 | 25.67 | 25.39 | 0.28 | ~290 days |
| Q11 | PASS | 0 | 0.12 | 0.12 | 0.01 | ~1.3 days |
| Q11/v1 | PASS | 122 | 0.46 | 0.12 | 0.34 | |
| Q12 | PASS | 2 | 22.80 | 22.73 | 0.07 | ~260 days |
| Q13 | PASS | 27 | 1.65 | 0.09 | 1.56 | ~1 day |
| Q14 | PASS | 1 | 3.59 | 3.57 | 0.02 | ~41 days |
| Q15 | PASS | 1 | 0.83 | 0.52 | 0.31 | ~6 days |
| Q16 | PASS | 34 | 0.75 | 0.51 | 0.24 | ~6 days |
| Q17 | PASS | 1 | 3.61 | 3.60 | 0.01 | ~42 days |
| Q18 | PASS | 0 | 33.94 | 24.85 | 9.08 | ~290 days |
| Q18/v1 | PASS | 84 | 34.10 | 25.18 | 8.92 | |
| Q19 | PASS | 1 | 3.73 | 3.71 | 0.01 | ~43 days |
| Q20 | PASS | 0 | 4.44 | 4.41 | 0.03 | ~51 days |
| Q20/v1 | PASS | 1 | 4.26 | 4.22 | 0.04 | |
| Q21 | PASS | 0 | 61.26 | 43.34 | 17.93 | ~500 days |
| Q21/v1 | PASS | 2 | 60.58 | 42.98 | 17.60 | |
| Q22 | PASS | 7 | 0.13 | 0.04 | 0.09 | ~10 hours |

Totals: 28 PASS, 1 FAIL; 484.6 s of engine processes for 29 runs (22 base ports: about 330 s).
For scale, at SF0.001 on the same data: SQLSEL answers all 23 statements in 0.19 s in one session, and
DuckDB in 0.09 s. Walks are 97% of the RelTalk time.

The projection also hides a hard stop: RelTalk's per-hop scan limit is 500,000 rows (`REL SCANLIMIT`
raises it). At SF1 orders has 1.5 million rows and lineitem 6 million, so with the default limit those
hops stop early and the answer is short. The runner fails any port that prints the scan-limit message.

## Q09: why it fails at SF0.001 (and why that is a lesson, not a port bug)

DuckDB's SF0.001 partsupp has duplicate (ps_partkey, ps_suppkey) pairs because there are only 10
suppliers; for example (35, 6) appears twice, with supply costs 451.58 and 669.19. An SQL join returns
both partsupp rows for each matching lineitem, so profit is counted twice with two costs. A RelTalk
lookup (and TUPEXPORT's many-to-one walk) takes the first matching child row only. Only KENYA's sums
differ (3 of 60 rows). At real scale factors the pair is the partsupp primary key and the two agree.
Teaching point: a relation is a lookup (one parent row -> first child), a join is a multiset product.

## Engine findings (for after the freeze; no engine change made)

1. **A relation hop should seek.** `goto_first_match` / `enum_chain_dfs` (`src/cli/set_relations.cpp`)
   walk the child from `top()` with `skip(1)` and compare keys; they never use the child's index, even
   when one exists on the key (every TPC-H key has a CDX tag and an LMDB env). VFP's SET RELATION seeks
   the child's controlling index. With a seek, a hop is O(log M) instead of O(M), and Q03 at SF1 would
   be about 6 million lookups x 2 hops: seconds to minutes, not ~290 days. This is the one change that
   would make RelTalk usable for joins at scale.
2. **IF and `?` evaluate differently.** In a script, `IF fieldA = fieldB` was false on rows where
   `? fieldA = fieldB` printed .T.; `IF LEFT(PART_P_TYPE,5) ...` was read as a field named
   `PART_P_TYPE5`. Workaround used in the ports: assign to a VAR first, then `IF $var ...`.
3. **Missing or odd functions in the expression engine:** `INLIST()`, `IIF()` and `LIKE()` (as a
   function) failed; `"abc" $ "x"` printed `abc` instead of a logical.
4. **SCAN body is pinned to the scan area:** `SELECT` inside a SCAN body does not redirect `APPEND` /
   `REPLACE`, so the ports keep running totals in the scanned rows themselves.
5. **AUTODBF on an empty CSV fails** ("Empty CSV"), and a SCAN with no table open runs its body once;
   the ports guard with `RECCOUNT()`.

## After the keyed hop (PR 268, same day)

Derald: "fix the reltalk hop problem". PR 268 makes a relation hop on a numeric child key seek the
child's index tag instead of reading the child from the top, with the scan's answer (same record for a
lookup, same rows in record order for ENUM). Q21's port now indexes its scratch stats table on the join
key (`CDX ADDTAG LINEITEM_L_ORDERKEY` + `BUILDLMDB`), so that hop seeks too. Same cloud machine, the
PR 268 build, one process per port:

| Run | 22 ports, process s | RelTalk walks s | Other passes s | Verdicts |
|---|---:|---:|---:|---|
| SF0.001, seek OFF (`DOTTALK_REL_SEEK=0`, the old scan) | 319.3 | 302.1 | 17.2 | 28 PASS, 1 FAIL (Q09) |
| SF0.001, seek ON (Q21 before its scratch index) | 50.0 | 33.0 | 17.0 | same ROW lines as OFF, every port |
| SF0.01, seek ON | 305.3 | 141.0 | 164.3 | 29 PASS, 0 FAIL (Q09 passes: no duplicate partsupp keys at this size) |

With all 7 variants the SF0.001 runs were 458.8 s (OFF) and 88.6 s (ON). Joins now grow about
linearly with the data instead of with its square: walks were 33 s at SF0.001 and 141 s at SF0.01.

**New SF1 projection:** walks about 141 s x 100 = ~4 hours, other passes about 164 s x 100 = ~4.5
hours, so roughly 8 to 9 hours of one core for the 22 ports, down from ~9.5 years. Still far from
SQLSEL (692 s) and DuckDB (1 s). The time now sits in the non-join passes: DotScript SCAN loops with
VAR and REPLACE per row (Q21 87 s, Q18 43 s, Q01 18 s at SF0.01). That is the next thing to measure,
not to guess. The Grimwood SF1 single-hop probe will check the per-hop cost on the real SF1 tables.

Character keys still scanned in PR 268: the scan compares trimmed text and a tag key keeps leading
blanks, so seeking them needed an owner ruling first. See "Character keys (PR 269)" below.

## The lesson: an assumption, measured, and an easy fix

Nobody decided that a relation hop should read the child from the top. It was simply never
questioned: the hop worked, the answers were right, and the test tables were small enough that a
scan per hop cost nothing anyone noticed. VFP's SET RELATION has always seeked the child's
controlling index, and the x64base hop never did.

The TPC-H ports were the first workload big enough to expose it. Once a port was timed walk by
walk, 97% of the time sat in the walks, and the SF1 projection was about 9.5 years. The fix was
small and stayed in src/cli: seek the child's tag when one exists, confirm every candidate with the
scan's own compare, and fall back to the scan for anything the index cannot answer exactly. No
src/xbase change, no new file format, and the same answers row for row. The house rule this fits:
measure before guessing, and let a benchmark that "fails" teach (poor performance is a teaching
opportunity, not a failure).

## Grimwood run (Windows, MSVC Release, PR 268 build, 2026-12-15 PT)

development at 58c118c27 (PRs 267 and 268 merged; numeric keys seek, character keys still scan).
New exe SHA256 A7DFC8B5...71CFED9 (`dottalkpp\seek_engine\`) against the comparison-baseline tag exe
C3A40C85...F54E4 (`dottalkpp\cmp_tag_engine\`). RELSEEK, RELSAVE and RELJOIN PASS. SF0.001 was
generated and built on Grimwood; all 8 row counts match `tpch_contract.json`.

| SF0.001, 29 runs with variants | Verdicts | All processes s | RelTalk walks s | Other passes s |
|---|---|---:|---:|---:|
| Keyed hop (PR 268) | 28 PASS, 1 FAIL (Q09) | 648.1 | 70.9 | 577.1 |
| Tag exe (scan) | 28 PASS, 1 FAIL (Q09) | 4294.3 | 3660.3 | 634.0 |

ROW lines identical in all 29 transcripts; Q09 fails the same way on both (the known KENYA rows).
Walks are 52x faster; whole processes 6.6x, because Q21 (232 s) and Q18 (63 s) outside the walks
are now about 85% of the keyed run. Biggest per-query walk gains: Q03 211 -> 2.8 s, Q04 190 -> 1.7 s,
Q12 189 -> 1.7 s, Q05 226 -> 4.7 s, Q21 385 -> 4.6 s.

Windows is slower than the cloud box on the non-walk passes (Q21 237 s here vs 10 s in the cloud,
both with the scratch index). Not explained yet; it is DotScript SCAN/VAR/REPLACE work, the next
thing to measure.

**SF1 single-hop probe** (`reltalk/scripts/probe_sf1_hops.dts`, read-only, the real SF1 tables):

| Probe | Keyed hop s | Tag exe s |
|---|---:|---:|
| P0 sequential COUNT over lineitem (no hop; baseline) | 92.8 | 89.4 |
| P1 enum order -> lineitem (run 1 / run 2) | 0.002 / 0.002 | 274.2 / 272.4 |
| P2 lookup lineitem -> orders, early / middle / late | 0.001 / 0.000 / 0.001 | 0.001 / 51.2 / 101.6 |
| P3 enum customer -> orders | 4.65 | 77.6 |
| P4 lookup partsupp -> part, late | 0.000 | 14.1 |
| Whole probe process | 105 | 1142 |

Transcripts identical apart from timing lines. A scanned hop cost grows with how far into the child
the match sits (P2 early vs late); a seeked hop does not. P3 still scans on the keyed engine:
orders has no tag on O_CUSTKEY, so there is nothing to seek. It is still 17x faster than the tag
exe; why is not measured yet. Adding that tag is a data choice, not an engine change.

## Character keys (PR 269, same day)

Derald ruled "ok" (2026-12-15 3:16 PM PT) on seeking character join keys too, with the scan's
answers. PR 269 does it, with three exits to the scan: a tag holding any value with a leading blank
or control byte is scanned for the command; a value with trailing whitespace (a tab, say) is still
found, because the walk accepts any key whose tail is only whitespace; and a needle that reads as a
number still scans, because the scan compares two numbers as numbers. RELSEEK grew to eleven
markers. Cloud SF0.001 rerun with the PR 269 build: the same 376 ROW lines, 28 PASS / 1 FAIL.

Correction to the PR 269 description: its "88.6 s -> 47.6 s" compares against a PR 268 run made
before Q21 got its scratch index. Q21 and its variant alone account for 58.7 -> 20.7 s of that. The
character-key change itself is worth about 3 s (29.9 -> 26.9 s for the other 27 runs, mostly Q05, Q07,
Q08 and Q10). The Grimwood numbers above predate PR 269.

## Still to do

- Measure the non-walk passes (Q21, Q18: DotScript SCAN/VAR/REPLACE per row), and why Windows is
  far slower than the cloud on them.
- Optional: rerun the Grimwood SF0.001 ports with the PR 269 build.
- All data is kept, cloud and Grimwood: `sf0_001/` (tables, DuckDB db), `sf0_001/reltalk_scratch/`,
  `sf0_001/reltalk_proofs*` (Grimwood: `reltalk_proofs_win_seek`, `reltalk_proofs_win_tag`), and
  `reltalk/probe_sf1_seek.txt`, `probe_sf1_tag.txt`, `grimwood_run_2026-12-15_summary.txt` (untracked).
