# Index-assisted selection, explained (V1)

A teaching document for x64base's Rushmore-style selection: how a FOR or WHERE condition picks
its rows today, what an index adds, and what is still to come. It is written for a reader who
knows xBase commands but has not read the code. The companion document,
[SQLSEL_PLANNING_EXPLAINED_V1.md](SQLSEL_PLANNING_EXPLAINED_V1.md), follows one SQL statement
through SQLSEL.

Date: 2026-12-21 (Pacific). Lane: index-assisted selection, DEV_QUEUE DQ-0212 (owner order
"clarity first", step 3). Code described: `development` after PRs 606, 607, 619 and 620, plus
PR 621 (the date range merge, open when this was written).

## Credit

Rushmore is the query optimization technique of FoxPro and Visual FoxPro. Fox Software (the development team led by Dr. David Fulton; Dave Fulton and Eric Christensen designed Rushmore, and Christensen implemented it) built it
for FoxPro 2.0 (1989-1991), and Microsoft acquired it with Fox Software in 1992. The idea taught
here (match each condition to an index, build a set of record numbers per condition, combine the
sets, read only the rows that survive, and say how well a command was optimized) is borrowed from
Rushmore, with credit to Fox Software and Microsoft. No Fox or Microsoft code or text is used.
x64base calls its own engine Rangefinder, described as "index-assisted selection" (name ruled by the
owner 2026-12-21; rationale in [ENGINE_NAME_RATIONALE_V1.md](ENGINE_NAME_RATIONALE_V1.md)).

## 1. The problem in one paragraph

`COUNT FOR ODATE >= CTOD('2020-02-01') AND AMT > 50` has to answer one question for every row of
the table: does this row pass? The plain way reads every row, decodes the fields the condition
names, and tests it. On a million rows that is a million reads, even when only a few hundred rows
pass. An index already knows where the rows with a given key live. Rushmore's insight is that the
index can answer part of the question before any row is read: "these 280 record numbers are the
only ones whose ODATE is in range". Then only those 280 rows are read and tested.

## 2. The words used below

| Word | Meaning here |
|---|---|
| Predicate | The FOR or WHERE condition, as text the user typed |
| Compiled predicate | The same condition parsed once into a tree the engine can run per row without parsing again |
| Bound predicate | A faster form of the simple parts (`field op literal`) with the field position and type looked up once |
| Selector | `cli::scan::collect_selected_recnos` in `src/cli/scan_selector.cpp`: the one routine that walks a table and returns the record numbers that pass |
| Probe | `cli::index_assist` in `src/cli/index_assist.cpp`: the one routine that asks a tag for the record numbers under a key or a key range |
| Candidates | Record numbers an index says might pass. Every candidate is still tested against the whole predicate |
| Tag | One index order on one field, kept in the table's CDX (LMDB-backed) container |

## 3. How a FOR command picks rows today

Since step 1 of the clarity-first order, every one-table FOR command goes through one of two
doors in the same file, so there is one set of rules for visibility, scope, compiling and errors.

```mermaid
flowchart TD
    A["COUNT, SUM, AVG, MIN, MAX, DELETE, RECALL FOR"] --> S["Selector: collect_selected_recnos"]
    B["LIST, SCAN, SORT FOR"] --> M["RowMatcher: the same compiled test, one row at a time"]
    S --> C["Compile the predicate once"]
    M --> C
    C --> D{"Simple parts can be bound?"}
    D -- yes --> E["Bound test: field and type looked up once"]
    D -- no --> F["Compiled test only"]
    E --> G["Row passes or fails; an evaluation error is counted, never read as a no"]
    F --> G
```

The selector does the walking itself. It reads the table in 4 MiB blocks through the bulk layer
(`cli::bulk::RowSource`) when it can, and one row at a time when an order, a scope other than ALL,
or SET FILTER needs it. LIST, SCAN and SORT keep their own walks because each has a rule the
selector does not: LIST walks scopes in index order, SCAN tests each row as it is reached (its
body may change later rows, as in FoxPro), and SORT keeps its own deleted-row and filter rules
(owner ruling 2026-12-21, question kept as DQ-0223). They borrow only the test.

Inside the selector, the order of work is:

```mermaid
flowchart LR
    A["Base list: physical order or the active order"] --> B["Scope: ALL, NEXT, REST, RECORD, WHILE"]
    B --> C["Compile and bind the predicate"]
    C --> D{"Whole table, physical order, no SET FILTER?"}
    D -- yes --> E["Block walk; a fresh column copy may skip whole blocks by min and max"]
    D -- no --> F["Row-at-a-time walk"]
    E --> G["For each row: visible? then bound test, then compiled test"]
    F --> G
    G --> H["Record numbers that passed"]
```

What is missing from this picture is the index. Today no xBase FOR command asks a tag for
candidates; the block walk and the zone skip make the full read cheap instead. That is deliberate:
the owner ruled (2026-12-20, "clarity will win us speed") that the FOR commands are normalized
first and the index sets come after. Section 6 lists what is held.

## 4. What an index adds (the part SQLSEL already does)

SQLSEL's WHERE already uses the probe. The steps, in plain words:

1. **Split the condition at its top-level ANDs.** `A AND B AND C` becomes three terms. Each term
   can be answered on its own, and a row must pass all of them.
2. **For each term, ask: can a tag answer it?** Yes when the term is `field op literal` on a
   field that has its own tag of the same name, and the literal is safe to look up (rules in
   section 5).
3. **Ask the tag for the record numbers.** An equality reads one key; a range walks the tag from
   the low key to the high key. Several range terms on one field merge first into one walk.
4. **Throw away a term that would return too many rows.** If a range would return more than
   max(1,000, a quarter of the table), reading those rows by number costs more than a block read
   of the whole table, so that term is not used. The others still are.
5. **Intersect the lists.** Rows must pass every term, so only record numbers on every list
   survive.
6. **Read only the survivors, and test each one against the WHOLE condition.** The index only
   narrows; it never decides. This is what keeps the answer right when a term was skipped, when a
   key is padded or case-folded, or when the condition has parts no tag can answer.

```mermaid
flowchart TD
    W["WHERE ODATE >= a AND ODATE <= b AND AMT > 50"] --> T1["Term group ODATE: one range walk a..b"]
    W --> T2["Term AMT > 50"]
    T1 --> P1["Probe tag ODATE: 280 record numbers"]
    T2 --> P2["Probe would return 4,900: over the limit, dropped"]
    P1 --> I["Intersect the lists that were kept"]
    I --> R["Read 280 rows, test the whole WHERE on each"]
    R --> Ans["136 rows pass"]
```

### 4.1 Worked example (run on the cloud build, 2026-12-21)

Table TEACHORD, 10,000 rows. `ODATE` cycles through 2020 (about 27 rows a day), `AMT` cycles
0..99, `CUST` is one of 50 codes `C0`..`C49`. Tags ODATE, CUST and AMT, natural order active.

| # | Statement | What the engine printed | Answer | What happened |
|---|---|---|---|---|
| W1 | `SQLSEL SELECT COUNT(*) FROM TEACHORD WHERE ODATE >= DATE '2020-02-01' AND ODATE <= DATE '2020-02-10' AND AMT > 50` | `CDX seek (tag=ODATE, range=>=20200201 and <=20200210, candidates=280)` | 136 | The two ODATE bounds became one walk of 10 days. `AMT > 50` would return 4,900 rows, over the limit of 2,500, so it was not probed; the re-test applied it to the 280 rows |
| W2 | `... WHERE CUST = 'C7' AND ODATE >= DATE '2020-02-01' AND ODATE <= DATE '2020-03-31'` | `CDX seek (tag=CUST, key='C7'; tag=ODATE, range=>=20200201 and <=20200331, candidates=33)` | 33 | Two probes: 200 rows for C7, about 1,640 for the two months. Their intersection is 33 rows, and only those were read |
| W3 | `... WHERE CUST = 'C7' OR AMT > 98` | no access-path line | 200 | OR is not split, so no probe; the whole table was read |
| W4 | `... WHERE AMT > 10` | no access-path line | 8,900 | The only term is over the limit; the whole table was read |
| W5 | `COUNT FOR ODATE >= CTOD('2020-02-01') AND ODATE <= CTOD('2020-02-10') AND AMT > 50` | (none) | 136 | Same answer as W1 through the selector, with no index (section 3) |

Two teaching points from the table:

- The answer never depends on whether an index was used. W1 and W5 agree; the regression specs
  check the same thing on every probe kind (SQLSEL_WHERE_SEEK, SQLSEL_RANGE_SEEK,
  SQLSEL_TEXT_SEEK, SQLSEL_DATE_RANGE_SEEK).
- W3 and W4 print nothing about why the index was not used. That silence is the gap the plan
  report in step 3 closes: every FOR and WHERE will say which path it took and why.

## 5. The safety rules, and why each exists

Each rule below was learned from a wrong answer or a measured slowdown. They live in one place
now (`src/cli/index_assist.cpp` plus the term reader in `plan_where_seek_terms`), so SQLSEL, the
SQLSEL join reads and the RelTalk relation hops all follow the same copy.

| Rule | Why |
|---|---|
| Only a tag kept current on every write (LMDB-backed CDX, `maintainsIncrementally`), and in the CLI only under SET INDEXTXN ON | A stale tag would hide rows that were changed since it was built |
| Numeric 0, and a range that holds 0, are not probed | A blank numeric cell reads as 0 but is not filed under the 0 key |
| A negative literal is not probed | The parser reads `-1` as minus applied to 1, not as a literal (also slow in COUNT FOR; DQ-0211 item 2) |
| A C literal that looks like a number is not probed | SQL `=` compares two number-like texts as numbers (`'0012' = '12'`), which a key lookup cannot do |
| A C tag holding any key that starts with a space or control character is not used for `=` | The comparison trims both sides, so `'  ABC'` equals `'ABC'` but sits under another key |
| C keys are trimmed, upper-cased and padded before the lookup | That is how C tags store keys |
| An ISO text date (`'2020-02-01'` without `DATE`) is not probed | It compares as text (OI-080) |
| NOT IN is never probed; an OR only when every side probes; a NOT only as an exact equality key subtracted inside an AND (step 4b, section 7c) | A probe returns a superset at best; NOT over a superset would drop real rows (section 6) |
| Staged rows of an open SQL transaction are added to the candidates | The tag does not hold them yet |
| Too many candidates (over max(1,000, N/4)) drops that term | Reading rows by number is slower than one block read of the table |

## 6. What is held, and why it waits

Owner order (2026-12-20): 1 one selection path, 2 typed values parsed once, 3 a visible plan and
these documents, 4 speed-ups only after review of 1-3 (DEV_QUEUE DQ-0213). Nothing is cancelled.

| Held item | What it would add | Why it needs care |
|---|---|---|
| S2 index sets in the selector | COUNT, SUM, DELETE FOR and the others use the probe, as SQLSEL does (step 4a, section 7b; OR/NOT step 4b, 7c) | Done. SET DELETED OFF narrows only on an index with the deleted-rows stamp (step 4c, section 7d) |
| S3 OR and NOT (built in step 4b, section 7c) | `A OR B` = union of two sets; `NOT A` = all rows minus set A | NOT is only right when set A is EXACT (every candidate truly passes). A superset is fine for AND and OR, because of the re-test, but NOT of a superset drops rows that should pass |
| S5 SET OPTIMIZE ON/OFF | A switch to compare both paths | Built with step 4a (section 7b), off by default |
| Statistics planner, vectorized evaluator | Better choices than the fixed limit; testing a block of rows at once | Depend on the above |

Rushmore itself used bitmaps (one bit per record) for its sets. SQLSEL today uses sorted lists of
record numbers, which are smaller when few rows pass. The S2 design picks per set.

## 7. Measured effect so far (1 million rows, cloud build)

| Change | Before | After |
|---|---|---|
| SUM FOR moved onto the selector (PR 607) | 2.35 s | 0.07 s |
| LIST ALL FOR on the shared compiled test (PR 619) | 5.3 s | 2.5 s |
| SQLSEL month range, both bounds in one walk (PR 621) | 2.5 s | 0.1 s |
| COUNT FOR with a function call, e.g. `YEAR(ODATE) = 2020` | 2.4 to 3.9 s | step 2 target (DQ-0211 item 1) |

The last row is the reason step 2 comes before any index set: a function call in a FOR condition
is rewritten as text and parsed again on every row. Fixing that helps every command, indexed or
not.

## 7a. Seeing the plan: SET OPTIMIZE REPORT (DQ-0212)

`SET OPTIMIZE REPORT ON` (off by default, the counterpart of Visual FoxPro's `SYS(3054)`) prints
one line after each command saying how its rows were chosen. It never changes an answer: a
differential of about 6,700 FOR and WHERE commands gave the same output with the report on
(once the report lines are taken out) and the same transcripts with it off.

Read a line left to right: the command, whether an index narrowed the rows (section 7b), how the rows were walked, how the condition was checked, and how many rows
were chosen.

```
SET OPTIMIZE REPORT ON
COUNT FOR B > 5
OPTIMIZE: COUNT FOR -- no index narrowing (SET OPTIMIZE is OFF); block walk, no block
  skipping (no .xcol file); condition compiled once, 1 comparison bound; 1200 rows selected
SET FILTER TO N > 0
COUNT FOR B > 5
OPTIMIZE: COUNT FOR -- ...; row-at-a-time (SET FILTER is on); condition compiled once; 1200 rows selected
LOCATE FOR B = 7
OPTIMIZE: LOCATE FOR -- ...; row-at-a-time in physical order, stops at the first match;
  condition checked per row as text (LOCATE and CONTINUE are not on the compiled path yet)
```

(Lines are wrapped here; the shell prints each on one line.) The pieces you can meet:

| Piece | Means |
|---|---|
| `block walk` | the table is read in 4 MiB blocks (whole table, physical order, no SET FILTER) |
| `skipped N of M blocks` | a fresh column copy (.xcol) let whole blocks be passed over unread |
| `row-at-a-time (why)` | one row at a time, because of a scope, an index order, SET FILTER, a condition that needs the whole record, or the command's own walk (LIST, SCAN, SORT, LOCATE, CONTINUE) |
| `condition compiled once, K comparisons bound` | parsed once; K simple comparisons read the raw record directly |
| `condition checked per row (why)` | the text is re-read for every row, and the reason says why (a `$`, a call not on the compile-once list, ...) |

LOCATE has one more form. With an active tag named after the field and a simple comparison, it
says `walks the active tag X from its first key and tests each row it reaches (a walk, not a
seek)`: it follows the tag's order but reads every row until one matches.

SQLSEL keeps its seek line and adds the reasons a WHERE term was not used, for example
`OPTIMIZE: SQLSEL WHERE -- no index seek: B has no tag named after it.` See section 5 of
[SQLSEL_PLANNING_EXPLAINED_V1.md](SQLSEL_PLANNING_EXPLAINED_V1.md).

## 7b. Index narrowing for FOR commands: SET OPTIMIZE ON|OFF (DQ-0213, step 4a)

`SET OPTIMIZE ON` lets the shared selector (COUNT, SUM, AVERAGE, the other AGGS, DELETE, RECALL,
REPLACE FOR) ask an index for candidate rows first, the way SQLSEL already does. It is OFF by
default until a clean Grimwood run; `SET OPTIMIZE` alone prints both switches. SQLSEL is not
governed by it (SQLSEL has always used its seek).

The rule that keeps answers right: **the index only proposes rows; every candidate is tested
against the whole FOR condition again.** So a superset is harmless, and the only way to get a
wrong answer would be a candidate list that MISSES a passing row. Each decline below exists to
rule that out.

```
SET OPTIMIZE ON
SET OPTIMIZE REPORT ON
COUNT FOR N = 5
OPTIMIZE: COUNT FOR -- index narrowed to 1 candidate row (tag N key=5), each re-checked;
  reads only the candidates; condition compiled once, 1 comparison bound; 1 row selected
COUNT FOR N > 2990
OPTIMIZE: COUNT FOR -- index narrowed to 11 candidate rows (tag N range>2990), each re-checked; ...
COUNT FOR N = 0
OPTIMIZE: COUNT FOR -- no index narrowing (N = 0 is never narrowed, since a blank cell reads 0
  but is not filed under the 0 key); block walk, ...
```

What it uses: the comparisons of a number (N, F) or date (D) field with a constant that are
joined by AND at the top level of the condition (`N = 5`, `N >= 100 AND N < 120`,
`D >= CTOD('2010-03-01') AND D <= CTOD('2010-03-31')`). Two terms on one field merge into one
range; terms on different fields are intersected. Anything else in the condition (a C compare,
an OR, a function call) is simply left for the re-test.

When it declines (the report line says which):

| Decline | Why |
|---|---|
| SET OPTIMIZE is OFF | the switch |
| a scope other than ALL, an index order, SET FILTER | the command must walk rows in that order or that subset |
| SET DELETED is OFF, on an index without the deleted-rows stamp | indexes built before 2026-12-17 do not hold deleted rows; since step 4c a full BUILDLMDB stamps the ones that do (section 7d) |
| INDEXTXN OFF, uncommitted table-buffer changes, no self-maintaining (LMDB) tag named after the field | a tag that is not current would miss rows |
| N = 0, a range holding 0, a negative bound, a date range with no lower bound | a blank cell reads 0 (or a blank date) but is not filed under that key |
| more candidates than max(1,000, a quarter of the table) | reading rows by number is then slower than the block walk |

Measured on 1 million rows (cloud build, 2026-12-21; same answers ON and OFF):

| Command | OFF | ON |
|---|---|---|
| `COUNT FOR N = 5` (100 rows) | 0.064 s | 0.016 s |
| `SUM F FOR N = 5` | 0.061 s | 0.010 s |
| `COUNT FOR N >= 100 AND N < 120` (2,000 rows) | 0.084 s | 0.012 s |
| `COUNT FOR D` in one month (3,441 rows) | 0.114 s | 0.010 s |
| `COUNT FOR N > 5000` (500,000 rows: declined, too many) | 0.101 s | 0.090 s |

The cloud block walk is already fast, so the gain here is modest. On Grimwood (Check-NARROW4A,
2026-12-21, compare ON with OFF from the same run only) the key and small-range commands ran about
10 to 20 times faster and the one-month date range (12,124 rows) about 2 times faster, with the
same answers.

**LOCATE** (2026-12-22) takes the same candidates under the same rules, in ascending record order,
and tests each in full; the first candidate that passes is the row the whole-table walk stops on,
because every row that passes is among the candidates. CONTINUE keeps its walk: a candidate list
kept from the LOCATE could miss a row changed since (a REPLACE inside a `DO WHILE FOUND()` loop),
and a fresh probe on every CONTINUE costs more than the short walk to the next match.

```
SET OPTIMIZE ON
LOCATE FOR N = 5
OPTIMIZE: LOCATE FOR -- index narrowed to 1 candidate row (tag N key=5), each re-checked; reads
  only the candidates in record order, stops at the first match; condition checked per row as text
CONTINUE
OPTIMIZE: CONTINUE -- no index narrowing (CONTINUE walks on from the last match); ...
```

LIST, SCAN and SORT walk their own rows and are not narrowed (their report line says so).

## 7c. OR and NOT (DQ-0213, step 4b, 2026-12-22)

The selector, LOCATE and SQLSEL's WHERE seek now read the whole condition as a small plan
instead of only its top-level AND terms:

| Shape | What the index does | Why it is safe |
|---|---|---|
| `A AND B` | intersect the sets it can make; a side it cannot answer is left to the re-test | each set holds every row that passes its side, so the intersection holds every row that passes both |
| `A OR B` | union the two sets, only if **both** sides make one | a row that passes `B` but has no set to vouch for it could otherwise be missed |
| `A AND NOT N = 5`, `A AND N <> 5` | take set A and remove the rows filed under key 5 | the key-5 rows all read 5 (or NULL), so none of them can pass `N <> 5`. A range walk is **not** exact (it is a superset), so a NOT over a range is never used |
| `NOT A` alone | nothing | "every row except A" is nearly the whole table: the walk is cheaper |

```
SET OPTIMIZE ON
SET OPTIMIZE REPORT ON
COUNT FOR N = 5 OR N = 6
OPTIMIZE: COUNT FOR -- index narrowed to 2 candidate rows (tag N key=5 OR tag N key=6), each re-checked; ...
COUNT FOR N > 2990 AND NOT N = 2995
OPTIMIZE: COUNT FOR -- index narrowed to 10 candidate rows (tag N range>2990 minus tag N key=2995), each re-checked; ...
COUNT FOR N = 5 OR C = 'A'
OPTIMIZE: COUNT FOR -- no index narrowing (no comparison of a number or date field with a constant
  that an index can answer (an OR needs one on every side)); block walk, ...
```

SQLSEL takes the same OR rule (section 5 of
[SQLSEL_PLANNING_EXPLAINED_V1.md](SQLSEL_PLANNING_EXPLAINED_V1.md)); its NOT and `<>` are still
not seeked. Checked by a differential of 700 random OR/NOT conditions (COUNT, SUM, LOCATE, DELETE,
RECALL under SET DELETED ON/OFF, SET FILTER and an index order, ON vs OFF) and 500 SQLSEL WHERE
clauses (SELECT, aggregates, LIMIT, UPDATE inside a transaction, new rule vs
`DOTTALK_SQLSEL_OR_SEEK=0`): identical output. 1 million rows, cloud build: `COUNT FOR N = 5 OR
N = 7 OR N = 9` 0.17 s to 0.015 s; SQLSEL `WHERE N = 5 OR N = 7 OR N = 9` 1.5 s to 0.004 s.

## 7d. Deleted rows: the stamp (DQ-0213, step 4c, 2026-12-22)

Since ruling D1 (2026-12-17), every index keeps the keys of deleted rows, and SET DELETED filters them when
the rows are read, as dBASE, Clipper and FoxPro do. An LMDB index built before that has no keys for the
rows that were already deleted, and until step 4c nothing on disk said which kind an index was. So narrowing
declined whenever deleted rows were visible.

Derald's ruling ("Simple stamp line", 2026-12-21) adds one line to the index's sidecar,
`<table>.cdx.meta`:

```
DELETED_ROWS_KEYED=1
```

- **Who writes it.** BUILDLMDB, once every tag is built, and a brand-new container, whose keys are all
  written by a D1 binary.
- **Who clears it.** The message-catalog seed, whose builder still skips deleted rows.
- **Who drops it.** An older binary drops the line whenever it rewrites the sidecar, because it writes
  only the lines it knows. That covers its WM-14 mark and its own BUILDLMDB.
- **What it changes.** With the stamp, SET DELETED OFF (or a DELETED clause) no longer stops narrowing.
  The candidates include the deleted rows, and the re-check keeps or drops them by the setting.
  Without the stamp the reason says so:

```
SET DELETED OFF
COUNT FOR N = 4
OPTIMIZE: COUNT FOR -- index narrowed to 20 candidate rows (tag N key=4), each re-checked; ...; 20 rows selected
(an unstamped index)
OPTIMIZE: COUNT FOR -- no index narrowing (SET DELETED is OFF, and this index may not hold deleted rows
  (it has no deleted-rows stamp; BUILDLMDB rebuilds and stamps it)); block walk, ...
```

**The accepted catch.** An exe built between 2026-12-09 and 2026-12-17 still erases a key when it
deletes a row. This includes the published v1.4.0-beta and ODBC drivers 0.3.5 to 0.3.8. If such an exe
deletes rows in a stamped table, SET DELETED OFF can miss them, both in SEEK and in narrowing. That was
already true before the stamp.

**The road not taken.** A new key format 4 was built and tested first, so that older exes would refuse
the index outright. That turned out worse. An older exe that refuses an index still writes the rows and
only warns ("writes here will not update it"). The new exe then trusted a stale index: `COUNT FOR N = 9`
answered 0 instead of 1. The stamp leaves older exes keeping the index current.

**How it was checked.**
- `dottalkpp_lmdb_key_format_test` gained arms for the stamp, narrowing under SET DELETED OFF (same counts
  as SET OPTIMIZE OFF) and an unstamped sidecar's decline.
- The 700-condition differential of section 7c, ON vs OFF, is still identical. It now narrows 284 times
  instead of 229, 50 of them under SET DELETED OFF.
- An older exe (development before 4c) keeps the index current on a stamped table, and its BUILDLMDB
  drops the stamp.
- `DOTTALK_NARROW_DELETED_OFF=0` brings back the 4a rule.

## 8. Where to look

- `src/cli/scan_selector.cpp`: `collect_selected_recnos`, `RowMatcher`.
- `src/cli/index_assist.cpp`, `include/cli/index_assist.hpp`: the probe.
- `src/cli/sqlsel_statement.cpp`: `plan_where_seek_terms`, `materialize_where_source`,
  `report_where_seek`.
- `src/cli/set_relations.cpp`: the RelTalk hop on the probe (PR 620).
- Plan and rulings: [RUSHMORE_STYLE_FOR_OPTIMIZATION_SCOPING_V2.md](RUSHMORE_STYLE_FOR_OPTIMIZATION_SCOPING_V2.md).
- Baselines: [RUSHMORE_S0_BASELINE_2026-12-20.md](RUSHMORE_S0_BASELINE_2026-12-20.md).
- Specs: AGGS_SELECTOR, FOR_ROW_TEST, SCAN_BLOCK_READ, SCAN_BOUND_EVAL, COUNT_EVAL_REFUSE,
  SQLSEL_WHERE_SEEK, SQLSEL_RANGE_SEEK, SQLSEL_TEXT_SEEK, SQLSEL_DATE_RANGE_SEEK, RELSEEK,
  OPTIMIZE_REPORT (OPR-8 grades narrowing).

## 9. To update after step 2

Section 3's diagram gains a "typed values" box between compile and test, and section 7's last row
gets its measured result.
