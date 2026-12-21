# Rushmore-style FOR optimization for x64base: scoping V2 (re-measure)

Date: 2026-12-20 (Pacific). Status: READ-ONLY SCOPING. No code written, nothing committed.
Re-measured against: `deraldg/x64base` branch `development` at cc17bfa3 (merge of PR 604),
801 first-parent commits after V1's base f35d111. V1 is kept unchanged below this section.
Thread: "Add Rushmore-style index-assisted selection".

Credit (updated 2026-12-21 to name the team): index-assisted FOR/WHERE selection follows the Rushmore technique created by the Fox Software development team led by Dr. David Fulton
for FoxPro 2.0 and later owned by Microsoft (Visual FoxPro). No Fox or Microsoft code
or text is used.

## V2.1 What changed since V1 (measured file by file)

| V1 statement | Now | Evidence |
|---|---|---|
| Tags hold LIVE rows only, so tag sets are wrong under SET DELETED OFF | CHANGED. Ruling D1 (AIF-202): deleted rows are keyed like live ones, SET DELETED filters at read time, as in dBASE/Clipper/VFP. TRAP: an index built before D1 (2026-12-17) lacks keys for rows deleted before it was built, and nothing stamps which kind a tag is. | PR 403; `cdx_backend.cpp` rebuild, `cmd_buildlmdb.cpp`, `cmd_delete.cpp`; INDEX_CONTRACT_SUITE_PLAN_V1.md "D1 landed" upgrade note |
| COUNT "active-tag fast path" walks the whole tag and reads every row (R-h) | GONE. COUNT under an index order now takes the one selector path in natural order (1M rows, COUNT FOR A < 1000 under TAG A, 0.59 -> 0.07 s). R-h is settled. | PR 536 (DQ-0142), `cmd_count.cpp` |
| The planner would walk the compiled FOR expression | BETTER BASE NOW EXISTS. Columnar C0b added `BoundPredicate` (`include/cli/expr/bound_predicate.hpp`): N/F, C and D comparison leaves bound to field index + type, AND/OR/NOT, Defer for anything else. C2a added `zone_verdict` over it for block skipping. An index planner is a third walk of the same tree. | PRs 477, 480, 485, 526 |
| `scan_selector` reads candidates one row at a time | CHANGED. A whole-table FOR scan in physical order now reads 4 MiB blocks through `cli::bulk::RowSource`, decides rows with the bound predicate, and skips blocks a fresh column copy's zone map rules out (`XCOL:` report line). Index order, scopes other than ALL, and SET FILTER keep the per-row walk. | PRs 465, 477, 526, 532, 559; `scan_selector.cpp` 307-385 |
| SQLSEL has AND-only tag narrowing | Same narrowing, plus I1 MIN/MAX/COUNT answered from tags (`try_index_aggregate`), I2 ORDER BY ... LIMIT rides a non-active tag, and `restore_index_tag` puts the area back on its tag (or tagless under natural order) after a switch. | PRs 539, 541, 544 |
| One copy of the C-key leading-blank rule in SQLSEL | NOW FOUR PROBES with their own rules: SQLSEL WHERE seek (`plan_where_seek_terms`), SQLSEL join key read (`read_source_by_keys`), RelTalk CDX hop (`cdx_hop_seek_matches`), RelTalk INX hop (`inx_hop_seek_matches`, PR 598). Only the two SQLSEL ones share `c_tag_holds_leading_space`. The case for S1 (one shared probe) is stronger than in V1. | `sqlsel_statement.cpp` 2018, 2060, 3036; `set_relations.cpp` 740-1090 |
| (not in V1) record locks | Row-level write locks are ON by default (PRs 579-593). Writers stage rows under their own locks; the seek already refuses when THIS session has staged rows (`table_has_staged_changes`), and other sessions' staged rows are not visible to a reader. No change to the plan. | record-locks lane |
| AGGS, LIST, SCAN, SORT, TUPEXPORT loop on their own | Unchanged. Only COUNT, DELETE, RECALL, LOCATE, CONTINUE (plus REGRESSION and the SQL bridge) call `scan_selector`. | grep of `collect_selected_recnos` |
| No SET OPTIMIZE / NOOPTIMIZE / report | Unchanged. Report lines now exist per feature: `SQLSEL: WHERE access path -- ...`, `XCOL: skipped n of m blocks`, `INDEX: SQLSEL aggregate ...` (BUILDCOL TRACE / DOTTALK_XCOL_TRACE). | |
| REPLACE refuses FOR/WHILE; COPY TO has no FOR | Unchanged. | `cmd_replace.cpp` 54 |

## V2.2 Plan changes

1. S2's planner is built on `BoundPredicate`: a new `index_set(bp, probe)` walk beside
   `zone_verdict`, with the same AND/OR/NOT rules. Leaves it cannot answer give "all records".
   One tree, three uses (row verdict, block verdict, index set): the dogfood answer.
2. In `scan_selector`, the order of choice becomes: (a) an index set that passes the cost rule ->
   read only those record numbers, row by row, re-checking everything; (b) otherwise today's block
   walk with zone skipping; (c) otherwise the per-row walk. The report names which one ran.
   How (a) compares with (b) on real data is the subject of the columnar thread's evaluator vs
   Rushmore vs block-skipping write-up; this doc will cite it, not repeat it.
3. S1's shared probe must now also carry the INX hop case (or state that INX stays REL-only),
   and offer the tag switch-and-restore that `restore_index_tag` already does.
4. R-h is dropped (PR 536 did it). R-f changes (below). Two new rulings: R-i, R-j.

## V2.3 Rulings for Derald (recommendation first)

- R-a Always re-check the full predicate on candidate rows. YES (unchanged).
- R-b Set representation. Plain bitmap, one bit per record (unchanged; Roaring only if
  measurements show memory pressure).
- R-c Which indexes. Only self-maintaining LMDB-backed CDX tags, SET INDEXTXN ON, nothing staged
  in this session (unchanged; the SQLSEL gate).
- R-d Default. Land OFF, switch ON after the differential spec soaks (unchanged).
- R-e Report. `SET OPTIMIZE REPORT ON|OFF`, one line per command naming the path actually taken
  (index set, block skip, or row walk), so the existing XCOL and SQLSEL lines are shown by one
  switch too. Documented as the counterpart of VFP's SYS(3054). (Widened from V1.)
- R-f Deleted rows (CHANGED). Under SET DELETED ON (the default) use the optimizer: a pre-D1 tag
  only lacks deleted rows, which are invisible anyway, and the re-check drops deleted rows a D1
  tag returns. Under SET DELETED OFF or COUNT DELETED, skip it in v1, because a pre-D1 tag cannot
  be told apart. Later (S6): stamp tags built under D1 and lift the skip for stamped tags.
- R-g Cost rule. Keep SQLSEL's max(1000, a quarter of the table) as one shared constant
  (unchanged). When the set fails it, the block walk runs instead.
- R-h DROPPED (done by PR 536).
- R-i (NEW) Planner base. Build it on the columnar `BoundPredicate` tree, not a fresh walk of the
  compiled expression.
- R-j (NEW) S1 scope. One shared probe for the two SQLSEL probes now; the two RelTalk hop probes
  move onto it in a later PR (agreed with that thread in V1), keeping the INX hop as a second
  backend of the same helper.

## V2.5 What the columnar comparison measured (cited, not repeated)

Source: /mnt/project-files/columnar-demo/EVALUATOR_VS_RUSHMORE_VS_COLUMN_COPY_2026-12-20.md
(thread "Scope a columnar storage option", Linux cloud, 1,005,000 rows, tags built 12-20).

- COUNT FOR with the bound evaluator is flat at about 0.07 s per 1M rows whatever the selectivity.
  An index set can bring a narrow COUNT FOR to about 0.01 s, so on Linux the xBase FOR win from
  index sets alone is about 0.06 s per 1M rows. Honest expectation: modest on warm Linux; larger
  where rows are wide, the table is not in cache, or the per-row cost is higher (Windows).
- SUM/AVG/MIN/MAX FOR (AGGS, its own loop) is about 30 times COUNT FOR on the same condition
  (2.1-2.8 s vs 0.07 s). Moving AGGS onto `scan_selector` (V1 step S4) is the biggest measured win
  in this lane, and it needs no index at all.
- A D range written as ISO text is neither seeked nor zone-skipped (the OI-080 rule: ISO text
  compares as text). Kept as is: the fix is to write `DATE '...'` or CTOD(), which both paths
  already serve; documented as a teaching item.
- SQLSEL's row path costs 5-10 times the FOR path on the same scan. Out of scope here (it belongs
  with the SQLSEL statement-cost work), noted so it is not lost.

New ruling:

- R-k (NEW) Batch order. Recommend S0, S1, then AGGS onto the shared selector (pulled forward
  from S4: about 30x on SUM FOR, no index needed), then S2 (bitmap + AND planner). LIST, SCAN, SORT
  and TUPEXPORT stay in S4.

## V2.6 Clarity-first order (Derald, 2026-12-20 8:26-8:28 PM PT)

Derald: "I do wonder if we should spend more time fixing the deficiencies you pointed out rather
than slapping something on top to speed it up, at least until our selection systems are more
normalized and refactored over the engine, I think clarity will win us speed in the end", then
"I agree, move the plan in that direction without losing track of anything ... I don't think we
have cancelled anything". The rulings R-a..R-k stand; the ORDER changes, and nothing is dropped.

1. One selection path (normalize): S0 baseline (done), S1 one shared index probe, AGGS
   (SUM/AVG/MIN/MAX FOR) onto `scan_selector`, then LIST, SCAN, SORT and TUPEXPORT onto it; the
   RelTalk CDX and INX hop probes onto the S1 helper; the SQLSEL date-bound merge found in S0.
2. Typed values parsed once (DBF text -> typed value in one place, so compares and SUMs stop
   re-parsing). May touch engine core (`src/xbase`): SCOPE CHECK WITH DERALD BEFORE ANY CODE.
3. A visible plan: one report (R-e, SET OPTIMIZE REPORT / EXPLAIN-style) naming the path every
   FOR/WHERE took, plus the teaching documents for Rushmore-style selection and SQLSEL planning.
4. HELD until Derald has reviewed 1-3 (not cancelled): S2 bitmap sets + planner on
   BoundPredicate, S3 OR/NOT with the exactness rule, S5 SET OPTIMIZE/NOOPTIMIZE switches,
   S6 deleted-row stamp and exact COUNT, a statistics-based planner, the vectorized evaluator.
   Beside the statistics-based planner (Derald, 2026-12-21 11:56 AM PT): the "rangefinder" idea,
   tied to the word SCOPE, of a smart indexer that picks which kind of index answers each request
   (CDX, LMDB, INX, CNX, or column-copy zones). Recorded for step 4 planning, not a task yet.
   Test idea (Derald, 2026-12-21 12:11 PM PT), for 4c/4d: run a dataset with 20% deleted rows,
   then PACK and run the same test with no deleted-row check, to measure what knowing "this table
   has no deleted rows" (for example a stamp count kept after PACK) could save the planner.

## V2.4 First batch (see R-k for the order)

S0 baselines (no code), S1 shared probe (no behavior change: SQLSEL conformance, TPC-H- and
TPC-C-derived answers identical, ODBC regression), S2 bitmap + AND-only planner in `scan_selector`
with SET FILTER folded in, behind an OFF-by-default switch, plus a differential spec OPTIMIZE ON vs
OFF. Engine core (`src/xbase`) is still untouched by S0-S5; stop and ask if that changes.


## V2.7 Step 1 progress (2026-12-21 PT)

- DQ-0206 S1 shared index probe: PR 606, merged, Grimwood check passed.
- DQ-0207 aggregates on the selector: PR 607, merged, Grimwood check passed. 1M SUM FOR 2.35 s to 0.07 s.
- DQ-0208 LIST, SCAN and SORT: they now test FOR with `cli::scan::RowMatcher`, the compiled predicate COUNT uses, and keep their own walks.
  - LIST keeps its scopes and index order.
  - SCAN keeps FoxPro's live test as each row is reached. A snapshot would change results when the body edits later rows.
  - SORT keeps WHILE. By owner card (2026-12-21 8:34 AM PT, "Keep answers, ticket it") it also keeps its own rules: it ignores SET FILTER and leaves deleted rows out unless ALL or DELETED is given. The question is DQ-0223.
  - TUPEXPORT does not move. Its FOR runs over joined tuples (for example `MAJORS.NAME = "CS"`) in the tuple graph cursor, which is not a one-table selection.
- Found by the DQ-0208 differential: SCAN FOR with a leading `!` (`!L`, `!DELETED()`, `!ISNULL(N)`) matches no row, before and after the move. DQ-0224.
- Speed-ups stay held (DQ-0213). LIST got faster only because its per-row evaluator stopped re-parsing, and a discarded second walk was removed.

---

# Rushmore-style FOR optimization for x64base: scoping V1

Date: 2026-12-15 (Pacific). Status: READ-ONLY SCOPING. No code written, nothing committed.
Measured against: `deraldg/x64base` branch `development` at f35d111 (2026-12-15 14:20 PT, merge of PR 265).
Thread: "Add Rushmore-style FOR optimization".

## Credit

Rushmore is the query optimization technique of FoxPro and Visual FoxPro. Fox Software (the development team led by Dr. David Fulton; Dave Fulton and Eric Christensen designed Rushmore, and Christensen implemented it) built it
for FoxPro 2.0 (1989-1991), and Microsoft acquired it with Fox Software in 1992. The approach
proposed here (match each FOR/WHERE condition to an index, build a record-number set per
condition, combine the sets with AND/OR/NOT, read only the surviving records, and report how
well a command was optimized) is borrowed from Rushmore, with credit to Fox Software and
Microsoft. "Rushmore" is used here only to name the technique. x64base's own engine is named
Rangefinder (owner ruling 2026-12-21; see ENGINE_NAME_RATIONALE_V1.md), described as
"index-assisted selection", report surface `SET OPTIMIZE`. Credit line
for the manual and the site's third-party credits page:

> Rangefinder, x64base's index-assisted FOR/WHERE selection, follows the Rushmore technique
> created by the Fox Software development team led by Dr. David Fulton for FoxPro 2.0 and later
> owned by Microsoft (Visual FoxPro).

No Fox or Microsoft code or text is used.

## 1. What the engine already does (measured)

| Surface | Uses an index to narrow rows? | Where |
|---|---|---|
| SQLSEL single-table SELECT / UPDATE / DELETE WHERE | YES. Partial Rushmore already. | `src/cli/sqlsel_statement.cpp` ~1767-2330, `plan_where_seek_terms` |
| SQLSEL multi-join, per-source pushdown | YES, same helper per source | same file, "multi-join key read" |
| COUNT / DELETE / RECALL FOR | NO. Full scan, predicate compiled once | `src/cli/scan_selector.cpp` `collect_selected_recnos` |
| LOCATE / CONTINUE FOR | NO. One row at a time | `scan_selector.cpp` `match_current` |
| COUNT "active-tag fast path" | NO real seek. Walks the whole active tag in order and reads every row | `src/cli/cmd_count.cpp` ~259-345 |
| SET FILTER | NO. Checked per row through `filter::visible` | `src/cli/filters/filter_registry.cpp` |
| SUM/AVG/MIN/MAX (AGGS), LIST/SMARTLIST, SCAN, SORT, TUPEXPORT FOR | NO. Each has its own per-row loop, not the shared selector | `cmd_aggs.cpp`, `smartlist_query.cpp`, `cmd_scan.cpp`, `cmd_sort.cpp`, `cmd_tupexport.cpp` |
| REPLACE FOR | Not built. REPLACE refuses FOR/WHILE (2026-12-15) | `cmd_replace.cpp` ~504 |
| COPY TO FOR | No FOR clause today | `cmd_copy.cpp` |
| RelTalk relation hop | NO seek (sequential child scan). Fix in flight in thread "Run TPC-H SF1 through RelTalk" | `set_relations.cpp` |
| SET OPTIMIZE, NOOPTIMIZE, SYS(3054)-style report | None exist | |

What SQLSEL already has (built 2026-12-11/12 for the TPC-C-derived and TPC-H work):

- Top-level AND terms only: `field = n`, `field <,<=,>,>= n`, `field IN (...)`, text `=`/`IN`,
  `DATE '...'` equality and ranges.
- One record-number list per term, then the lists are intersected (sorted vectors, not bitmaps).
- The index only narrows: the full WHERE still decides every row.
- Cost rule: a range whose candidates pass max(1000, a quarter of the table) is not used.
- Safety rules already learned: no seek on numeric 0 (blank cells are not filed under 0), no
  negative bounds, no text literal that parses as a number, skip a C tag that holds keys with
  leading spaces or control characters, no ISO text date (OI-080), NOT IN never seeked.
- Only for an attached LMDB-backed CDX that maintains itself on every write, only with
  SET INDEXTXN ON, and staged transaction rows are added back in.
- A report line: `SQLSEL: WHERE access path -- CDX seek (tag=..., key=..., candidates=N)`.

So x64base already has about a third of Rushmore, inside SQLSEL only. It has no OR, no NOT, no
bitmaps, no optimization of the xBase FOR commands, and no on/off switch.

## 2. Index facts that shape the design

- A tag indexes exactly one field (`INDEX ON <field> TAG <name>`). There are no expression tags
  (no `INDEX ON UPPER(LNAME)`), so "match the tag expression exactly" means "the term names the
  tag's field".
- C keys are stored upper-cased and space-padded. FOR text `=` folds case unless SET CASE ON,
  so the tag answers a case-folded match. With SET CASE ON it gives a superset (still correct if
  the predicate is re-checked).
- Tags hold LIVE rows only. The CDX rebuild skips deleted records and DELETE removes the key
  (`cdx_backend.cpp` ~454, `cmd_delete.cpp` ~241). VFP tags include deleted rows. So a tag-built
  set is right under SET DELETED ON, and is MISSING matching deleted rows under SET DELETED OFF
  or `COUNT DELETED FOR ...`.
- Only the LMDB-backed CDX keeps itself current on every write
  (`IndexManager::maintainsIncrementally`). CNX, INX and other backends can be stale.

## 3. Proposed approach, in plain words

1. **One shared "index probe" helper, taken out of SQLSEL.** Move the per-term logic of
   `plan_where_seek_terms` (find the tag for a field, build the key, apply the safety rules,
   seek or range-read, return record numbers) into one module, for example
   `src/cli/index_assist.cpp`. SQLSEL calls it and must give byte-identical results (SQLSEL
   conformance, TPC-H-derived and TPC-C-derived runs as the proof). This is the dogfooding
   step: one copy of the rules, not two. The RelTalk hop seek should use the same helper later.
2. **A record-number set type.** One bit per record number, the Rushmore design. AND, OR and
   NOT become word-wide bit operations. 6 million rows = about 750 KB per set.
3. **A planner over the predicate tree.** Walk the compiled FOR expression (it is already
   parsed once per scan by `compile_bool_predicate`):
   - a comparison the helper can answer -> a set;
   - AND -> intersect the sets it can build (terms it cannot build are left to the re-check);
   - OR -> union, but only if EVERY branch can build a set; one unbuildable branch makes the
     whole OR "all records";
   - NOT -> complement, but only over a set that is EXACT (see below); otherwise "all records".
   Result: fully optimized, partially optimized, or not optimized, which feeds the report.
4. **Read only the surviving records and always re-check the full predicate on them** (the
   SQLSEL rule, "the index only narrows"). Under this rule a superset is always safe.
5. **Wire it in once, in `scan_selector`.** COUNT, DELETE, RECALL, LOCATE and CONTINUE get it
   immediately. SET FILTER becomes one more AND term of the same plan. Then move AGGS, LIST,
   SCAN, SORT and TUPEXPORT onto the shared selector (they each loop on their own today), so
   they get it too. REPLACE FOR and COPY TO FOR use it when they are built.
6. **Switches and report.** `SET OPTIMIZE ON|OFF` (session), a `NOOPTIMIZE` clause per command,
   and a report modeled on SYS(3054): `SET OPTIMIZE REPORT ON` prints one line per command,
   e.g. `OPTIMIZE: COUNT FOR -- partial (tag=CUSTNO eq; STATUS not indexed), candidates=212`.

### Key assumptions

- A1. The xBase FOR commands should give the same answers with OPTIMIZE ON and OFF. That is
  guaranteed by the always-re-check rule plus the superset discipline, and is proved by a
  differential spec that runs every case both ways.
- A2. The work stays in the CLI layer and the read side of `xindex`. It does not touch
  `src/xbase` (positioning, `writeCurrent`, record semantics), index maintenance, or file
  formats. If any step turns out to need an engine-core change, it stops for a scope check.
- A3. Only self-maintaining LMDB-backed CDX tags are used, the same gate SQLSEL uses.
- A4. Under SET DELETED OFF (or a DELETED clause), the optimizer is skipped in v1, because tags
  do not hold deleted rows. (A later step can add the deleted rows back, see ruling R-f.)
- A5. NOT and OR are only applied where the result stays a superset of the true answer.
  Complementing a superset would DROP rows, so NOT needs an exact set.

### When is a set EXACT (needed for NOT)?

Numeric equality/range on N/F/I/B/Y under the existing safety rules; D equality/range; C equality
only when SET CASE is OFF and the tag has passed the leading-space check. Everything else is a
superset and may not be complemented.

## 4. Steps (each one a PR with its own proof)

| Step | What | Proof |
|---|---|---|
| S0 | Baseline timings: COUNT/LIST/SUM/LOCATE/DELETE FOR on Cascade and TPC-H-derived SF0.1 | numbers recorded, no code |
| S1 | Extract the probe helper out of SQLSEL, no behavior change | SQLSEL conformance + TPC-H/TPC-C-derived answers identical |
| S2 | Record-number set + planner (AND only), wired into `scan_selector`, SET FILTER folded in | new differential spec OPTIMIZE ON vs OFF; curated suite |
| S3 | OR and NOT with the exactness rule | spec cases for each OR/NOT shape, including the "drops rows" trap |
| S4 | AGGS, LIST, SCAN, SORT, TUPEXPORT moved onto the shared selector | each command's existing spec, plus the differential spec |
| S5 | SET OPTIMIZE, NOOPTIMIZE, report line; manual + help store + credits | usage contracts, help store rebuild |
| S6 (later) | Deleted rows under SET DELETED OFF; COUNT without reading rows when fully exact | separate rulings |

Out of scope: expression tags (`INDEX ON UPPER(...)`) are a separate index lane; join planning
and the relation hop stay with the RelTalk thread.

## 5. Rulings for Derald (recommendation first)

- **R-a Always re-check the full predicate on candidate rows.** Recommend YES for v1 (SQLSEL's
  proven rule; correctness cannot depend on the planner). Skipping the re-check for an exact,
  fully optimized COUNT is S6.
- **R-b Set representation.** Recommend a plain bitmap, one bit per record (Rushmore's own
  design, no new dependency, works on the big-endian mainframe port). Alternative: Roaring
  bitmaps (CRoaring, Apache-2.0, the industry standard in Lucene, Druid, ClickHouse) if
  measurements show memory pressure on very large, sparse tables.
- **R-c Which indexes.** Recommend only self-maintaining LMDB-backed CDX tags (same gate as SQLSEL).
- **R-d Default.** Recommend ON by default, as VFP does, but only after the differential spec
  has soaked; land OFF-by-default first.
- **R-e Report name.** Recommend `SET OPTIMIZE REPORT ON|OFF` printing the line in section 3.6,
  documented as the counterpart of VFP's SYS(3054). No SYS() function exists today.
- **R-f Deleted rows.** Recommend v1 skips the optimizer when deleted rows are visible. Later:
  add the deleted records back in (VFP's "tag on DELETED()" tip does not apply as-is, because
  x64base tags already exclude deleted rows).
- **R-g Cost rule.** Recommend keeping SQLSEL's rule (skip a set larger than max(1000, a quarter
  of the table)) and making it one shared constant.
- **R-h The misnamed COUNT "fast path".** Recommend replacing it with the new path in S2; it walks
  the whole tag and reads every row today, so it is not faster than a scan.

## 6. Coordination

- RelTalk hop seek (thread "Run TPC-H SF1 through RelTalk"): PR 268, branch
  `claude/rel-hop-seek`. No file overlap; this proposal does not touch `set_relations.cpp`.
  Its probe (`hop_seek_manager` / `hop_seek_matches`) uses the child's active tag when it
  matches the field, else a private `IndexManager` with `openCdx(container, FIELD)` for one
  command; then `buildActiveTagBaseKeyFromString` + `seek`, walking every equal key and
  confirming each row. Numeric child fields only; C keys wait on the leading-blank ruling.
  That thread agrees to move onto the S1 helper later. So the S1 helper must offer: (1) an
  equality walk returning every record number, (2) a probe on a non-active tag that never
  changes the area's order (private manager or tag switch-and-restore), (3) one shared C-key
  rule for leading blanks, so SQLSEL, FOR and REL rule once on the same question.
- Engine core: none of S0-S5 changes `src/xbase`. Stop and ask if that changes.
