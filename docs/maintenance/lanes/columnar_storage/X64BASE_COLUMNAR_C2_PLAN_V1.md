# Columnar C2: reading the column copy (V1)

Status: C2a done (DQ-0138). C2b plan approved 2026-12-19 PT (rulings
C2b-a..C2b-e); C2b-1 (SQLSEL WHERE block skipping) in review (DQ-0141).
C2b-2 (plain aggregates from column values) follows its Grimwood check.
Date: 2026-12-19 PT. Lane: columnar_storage (AIF-209).
Before: X64BASE_COLUMNAR_C1_PLAN_V1.md (the copy and its freshness check) and
X64BASE_COLUMNAR_STORAGE_WHITE_PAPER_V1.md (option C, rulings CS-a..CS-j).

## Decisions already made

- CS-a..CS-j approved 2026-12-18 PT. The row table is the truth (CS-c); a
  copy is read only while it is FRESH (C1 freshness check); anything else
  falls back to the row walk with the same answer.
- Owner "yes" to C2 with a plan, 2026-12-19 PT. C2a needs no engine-core
  change (src/xbase and include/xbase*.hpp untouched).

## Prior art used

- C0a block walk: cli::bulk::RowSource (include/cli/bulk_source.hpp), the
  whole-table physical-order FOR path in src/cli/scan_selector.cpp.
- C0b bound predicate: dottalk::expr::BoundPredicate (bound N/F/D/C leaves
  under AND/OR/NOT; Defer for anything else).
- C1b zones: each column block of the .xcol already carried min/max.
- Outside: zone maps / min-max indexes (Netezza zone maps, Oracle Exadata
  storage indexes, Parquet row-group statistics, DuckDB row-group zonemaps).

## C2a: FOR scans skip blocks (DQ-0138)

- .xcol format version 2: the block index stores the count of blank or
  unparsable values per column block (v1 stored a have-zone flag); a D value
  that is not 8 digits counts as blank. BUILDCOL VERIFY now also checks each
  block's NULL and blank counts and min/max. A v1 copy reads "unusable
  (unknown .xcol version 1)"; BUILDCOL rebuilds it.
- cli::xcol::load_zone_map reads only the directory and the block index of a
  FRESH copy. A block's range for a field is usable only with no NULL and no
  blank value; N/F ranges are the exact doubles the FOR evaluator reads, D
  ranges are YYYYMMDD numbers.
- dottalk::expr::zone_verdict answers the bound predicate over a block's
  [min, max]: EQ, NE, LT, LE, GT, GE leaves; AND/OR read left first exactly as
  the row test does (so a term the zones cannot answer on the LEFT of AND
  stops the block from being skipped); text leaves and other terms Defer. A
  block is skipped only when the answer is False for every row.
- The block walk in collect_selected_recnos decides each block once at its
  first record and jumps over a False block with RowSource::skip_to. Index
  order, scopes other than ALL, SET FILTER and function terms keep the
  row-at-a-time walk, unchanged.
- Switches: BUILDCOL SKIP ON|OFF (environment DOTTALK_XCOL_SKIP=0 = off) and
  BUILDCOL TRACE ON|OFF (DOTTALK_XCOL_TRACE=1 = on), which prints one
  "XCOL: skipped k of n blocks" or "XCOL: no skipping (<why>)" line per scan.
- Proof (cloud Linux, 2026-12-19 PT): spec XCOL_SKIP (registry 197, 8
  blocks); a differential of 7,200 generated predicates over a 60,000-row
  table (sorted, shuffled, clustered-with-blank, date-with-blank and NULL
  columns, opaque terms) gave 0 differences with skipping on and off; all
  155 older specs gave the same verdicts as the base. 1M rows, per scan:
  A < 10000 on a sorted field 0.059 -> 0.014 s (121 of 123 blocks skipped);
  a shuffled field skips nothing and costs the same as before.
- Found: COUNT FOR C < 50 counted a NULL C as less than 50 (every condition
  path read a stored NULL as its blank). Fixed under ruling R5 in DQ-0139
  (owner "fix" 2026-12-19 PT); XCOL_SKIP K4 now reads 49.

## C2b plan and rulings (2026-12-19 PT)

The plan is a Claude Doc, "Columnar C2b plan: SQLSEL reads the column copy"
(https://claude.ai/artifact/XF3u9r7aht6bLqvpuVY2xL). Owner chose "Accept
all, start C2b-1" on 2026-12-19 PT:

- C2b-a scope: C2b-1 WHERE block skipping, then C2b-2 plain COUNT, SUM, AVG,
  MIN and MAX of N, F and D columns answered from the copy's values (no
  GROUP BY, WHERE absent or fully bound). GROUP BY, expressions inside
  aggregates and join build sides go to a later C2c with its own plan.
- C2b-b switch: SET COLUMNAR AUTO | ON | OFF (the CS-g name). AUTO (default)
  uses a fresh copy silently; ON also says when no copy could be used; OFF
  reads rows. DOTTALK_COLUMNAR=0 starts a process OFF. BUILDCOL SKIP is the
  C2a synonym.
- C2b-c output: default output unchanged; the "XCOL: ..." line prints only
  under BUILDCOL TRACE ON, or under SET COLUMNAR ON when no copy was used.
- C2b-d answers: identical, not close; anything not proven goes to rows.
- C2b-e ODBC: CLI first. The driver build (SQLSEL_CORE_ONLY) leaves the
  column path out until its own step and a driver release decision.

Measured before C2b (cloud Linux, 1M rows, fresh copy): SQLSEL COUNT(*)
WHERE A < 1000 0.44 s (COUNT FOR with the copy 0.04 s); WHERE C > 50 0.52 s;
SUM(C) 0.57 s; MIN/MAX of three columns 2.22 s; GROUP BY 1.10 s. Profile: the
generic evaluator (dynamic_cast chains, type-name compares, date checks) was
about 40% of the WHERE scan, the TupleRow refill about 10%.

## C2b-1: SQLSEL WHERE skips blocks (DQ-0141)

- Where: the single-table file scan in src/cli/sqlsel_statement.cpp -- the
  serial raw walk (RawBlockCursor) and each SET PARALLEL worker's record
  range -- and the source scan of SQLSEL UPDATE and DELETE
  (materialize_join_source with the B1 row filter) when the transaction has
  nothing staged. Not taken under an index seek or index ride, a subquery
  predicate, a table with staged rows (that branch reads through the
  overlay), a non-raw walk, or SET COLUMNAR OFF.
- How: xcol_skip_ranges binds SQLSEL's compiled WHERE with
  dottalk::expr::bind_expr_for_zones (the FOR binder, so compare_exprs rules;
  alias.field binds when the qualifier is the table or its alias; BETWEEN is
  the AND of its two comparisons and IN over constants the OR of '=' leaves,
  for zones only), asks zone_verdict per block and turns the False blocks
  into record ranges (cli::xcol::false_ranges). The walks jump over them;
  every other row is read and decided by the four-state SQL predicate as
  before.
- Why the answer cannot change: a block is skipped only when its min/max
  make the WHERE false for EVERY row, and a block with a NULL or blank value
  in a field is never decided on that field. SQL AND/OR read left first, as
  zone_verdict does, so a False block never hides a row whose evaluation
  would have raised an error.
- Proof (cloud Linux, 2026-12-19 PT): spec XCOL_SQLSEL_SKIP (registry 200,
  11 blocks); a differential of 2,300 generated SQLSEL statements (COUNT,
  SUM/MIN/MAX/AVG, ORDER BY ... LIMIT, BETWEEN/IN/NOT, alias.field, dates,
  NULL and blank blocks, deleted rows, SET PARALLEL 3) over a 60,000-row
  table, each run with SET COLUMNAR AUTO and OFF: 0 differences.
- Not done here (C2b-2): reading column VALUES for aggregates.

## C2b-2: plain aggregates from column values (DQ-0143)

- What: a SQLSEL statement whose items are all COUNT(*), or COUNT / SUM /
  AVG / MIN / MAX of a bare (or alias.) N or F field, or COUNT / MIN / MAX
  of a D field, over one table, with no GROUP BY, HAVING, ORDER BY, LIMIT
  or DISTINCT, is answered from a FRESH copy when the zone map decides the
  WHERE (or there is none) for EVERY block: a False block is passed over, a
  True block's values are read (cli::xcol::ColumnReader, checksum checked
  per column block). Where: try_xcol_aggregate in
  src/cli/sqlsel_statement.cpp, called from execute_aggregate_term in place
  of the source scan; the rest of the aggregate code (result columns,
  formatting, the per-item "carried a value" lines) runs unchanged and
  takes the counts, sums and extremes from it.
- Falls back WHOLE to the row path (ruling C2b-d) on: a block the WHERE
  leaves undecided, any other item shape, a C field, a subquery, an index
  seek, staged rows in an SQL transaction, a stale or old-format copy, SET
  PARALLEL, SET COLUMNAR OFF, or a cell the copy holds as not-a-number that
  is not blank on its record ('1e5' in an N field).
- Why the answer cannot change:
  - deleted rows never count (SQLSEL never reads them);
  - NULL cells are counted apart; a status-2 cell is checked on its record,
    so blanks are counted exactly as the row path counts them;
  - format v3 gives N/F status 0 only for plain decimal text ([+-]digits
    [.digits] padded), the text value_less compares as numbers, so the
    stored double is the double std::stod reads from it (fast-number parse,
    DQ-0122: 5.3M strings, 0 differ);
  - SUM / AVG add those doubles in record order, as the row path streams;
  - MIN / MAX keep the FIRST record holding the extreme (strict compare;
    D as its YYYYMMDD number, which is how value_less compares eight
    digits) and print that record's own text.
- Trace: BUILDCOL TRACE ON prints "XCOL: SQLSEL aggregate read from the
  column copy (k of n blocks skipped)" or "... not read from the column copy
  (why)"; SET COLUMNAR ON prints only the second. Default output unchanged
  (ruling C2b-c).
- Format: .xcol v3. A v2 copy reads as unusable ("unknown .xcol version 2")
  until BUILDCOL is run again; FOR and SQLSEL then read rows, with the same
  answers.
- Proof (cloud Linux, 2026-12-19 PT): spec XCOL_SQLSEL_AGG (registry 202,
  12 blocks); a differential of 4,200 generated statements over 70 random
  tables (0 to 41,000 rows; NULLs, blanks, deleted rows, negative and
  descending keys, alias and table-qualified items, AND/OR/NOT, BETWEEN,
  IN, dates), each run with SET COLUMNAR AUTO and OFF: 0 differences,
  about 40% answered from the copy. Byte-patched '1e5' in an N field falls
  back with the row path's answer.
- Linux 1M (CD1M, 123 blocks), wall time incl. start-up, AUTO vs OFF:
  SUM(C) 0.02 vs 0.54 s; six MIN/MAX 0.05 vs 1.87 s; COUNT(C), AVG(C)
  0.03 vs 0.55 s. WHERE A < 500000 still 0.53 vs 0.88 s: the block that
  straddles 500000 is undecided, so the statement falls back (C2b-1
  skipping only).

## Step 3 I1: MIN and MAX from index tags (DQ-0144)

Plan: Claude Doc "Index-only answers" (2026-12-19 PT). Owner chose
"Accept all, start I1" on the card: rulings I-a..I-e as recommended.

- Prior art: INDEX RIDE (ORDER BY f LIMIT n on the ACTIVE tag) and the
  WHERE seek (any tag, switches and restores). Both trust an incremental
  LMDB CDX with SET INDEXTXN ON and no staged rows; I1 trusts tags the
  same way (ruling I-c).
- Shape: items are MIN / MAX / COUNT of bare (or alias.) N, F or D fields
  that each have a tag named after the field, plus COUNT(*); at least one
  MIN or MAX; one table; no WHERE, GROUP BY, HAVING, ORDER BY, LIMIT or
  DISTINCT; SET PARALLEL below 2. Tried after the column copy (C2b-2)
  declines. CLI only (sqlsel_statement.cpp, try_index_aggregate, under
  ifndef SQLSEL_CORE_ONLY). No engine core change.
- Measured first (ruling I-e): a tag files the NULL class (0x00) first,
  then blank keys (all spaces), then values; negative numbers order
  correctly; duplicates are in record order; deleted rows ARE keyed.
- Algorithm: one pass over the deleted flags counts the live rows. Per
  field: from the tag's low end, count live NULL and blank keys; MIN is the
  first live value entry; MAX is the lowest live record of the highest live
  key (the row path keeps the first record on ties). The chosen record's
  own text is printed, so the answer is the row path's text.
- Falls back to the rows (ruling I-d): the chosen text is not a plain
  number (N/F) or an 8-digit date; an N/F field wider than 15 digits; more
  than 100,000 deleted entries passed over; any shape above not met.
- State: the active tag and the record pointer are restored. Under natural
  order the index is open for upkeep with NO tag and setTag cannot select
  "no tag", so the container is reopened tagless (as SET ORDER does);
  without that STATUS showed "tag=<last tag read>".
- Switch: DOTTALK_INDEX_AGG=0. BUILDCOL TRACE ON prints "INDEX: SQLSEL
  aggregate read from tag(s) ..." or "... not read from a tag (why)".
- Proof (cloud Linux, 2026-12-19 PT): spec INDEX_AGG (registry 203, six
  blocks; lines captured from the row path, DOTTALK_INDEX_AGG=0 gives the
  same lines but the INDEX one); a differential of 2,000 generated
  statements over 80 random tables (NULLs, blanks, deleted rows, negatives,
  later REPLACE/APPEND, alias items) with the switch on and off: 0
  differences.
- Linux 1M (CT1M, tag on A): MIN(A), MAX(A) 0.78 -> 0.05 s.
- Noted, not changed: a REPLACE under natural order (with_tag_switched_
  upkeep in xindex) leaves the manager on the last tag it touched, because
  the saved tag was empty: measured, STATUS then shows "tag=N". Engine-side
  (xindex), so its own ticket. The WHERE seek had the same pattern: fixed
  in DQ-0146 (below).

## Step 3 I2: ORDER BY ... LIMIT rides any tag (DQ-0145)

- Prior art: INDEX RIDE (2026-12-10) rode only the ACTIVE tag; under
  natural order or another tag, ORDER BY f LIMIT n read and sorted every
  row.
- Change: when the active order is not on f, a tag NAMED after f (as the
  WHERE seek and I1 find tags) is switched in for the walk, under the
  ride's own conditions (CLI, LIMIT, N/F/I/B/Y/D, default NULL placement,
  incremental LMDB CDX, file-scan branch = no staged rows) plus SET
  INDEXTXN ON. A guard drops the cursor and puts the old state back
  (restore_index_tag, shared with I1), also when the walk is not entered.
  The ride line says "(not the active order)". CLI only.
- Switch: DOTTALK_INDEX_RIDE_ANY=0 (only the active tag, as before).
- Proof (cloud Linux, 2026-12-19 PT): spec INDEX_RIDE_ANY (registry 204,
  four blocks); a differential of 1,950 generated ORDER BY ... LIMIT
  statements over 78 random tables (NULLs, blanks, deleted rows,
  negatives, WHERE, ASC/DESC, NULLS FIRST, natural / other active order),
  switch on vs off, rows and STATUS compared: 0 differences, 866 switched
  rides.
- Linux 1M (CT1M, natural order): ORDER BY A DESC LIMIT 5 0.38 -> 0.03 s.
- Seen: after a REPLACE under natural order the upkeep index stays on the
  last tag it touched (see I1), and the old active-tag ride then rides that
  tag without a switch. The rows are the same; the spec clears it with SET
  ORDER TO 0 so it grades the switched ride.

## Fix: the WHERE seek left a tag behind (DQ-0146)

- Found by Check-IDXRIDE on Grimwood (2026-12-19 PT): after SELECT ...
  WHERE C > 50 ORDER BY A LIMIT 5 under natural order, STATUS showed
  "tag=C". Reproduced in the cloud with the ride switched off and with a
  plain COUNT(*) WHERE C > 50: the WHERE seek (plan_where_seek_terms and
  the text seek) switches to the WHERE field's tag and restored only a
  non-empty saved tag. Pre-existing, not from I2; the I2 ride then saved
  "C" as the state to put back.
- Fix: both seek sites call restore_index_tag (CLI only); under
  SQLSEL_CORE_ONLY (the ODBC driver) the old restore stays.
- Cost: the tagless reopen is about 0.25 ms per seek statement (cloud
  Linux, 200 seeks 0.025 -> 0.07 s); rows unchanged.
- Proof: INDEX_RIDE_ANY block R5 (the pre-fix build reads tag=N in both
  STATUS lines); all specs same verdicts; I2 differential 1,000 statements
  0 differences.

## C2b-3: an undecided block is decided row by row (DQ-0148)

- Owner "go all three" (2026-12-19 PT). Before this, one block whose
  min/max straddled the WHERE boundary sent the whole aggregate to the
  rows (C2b-2 ruling C2b-d).
- Now such a block is read from the copy together with the WHERE fields
  (zone_fields(bound)), and each live row is judged by the same block test
  over a single value (zone_verdict with mn == mx == the row's value). The
  rows that pass are added in record order like a true block, so SUM and
  first-wins MIN/MAX are unchanged.
- A row the test cannot decide (a NULL or blank WHERE cell, a cell the copy
  does not hold as a plain number, a term the copy never judges) still
  sends the whole statement to the rows, with "WHERE is undecided for
  record N (block b of n)". Answers stay identical (ruling C2b-d).
- Trace: "read from the column copy (s of n blocks skipped, u decided row
  by row)". Switch DOTTALK_XCOL_UNDECIDED=0 restores the old rule.
- No engine core; CLI only, like C2b-2.
- Proof: XCOL_SQLSEL_AGG G3 (a NULL in a WHERE field still falls back,
  record 37) and G9 (a straddled block now from the copy, same 9901 |
  192213.60), XCOL_SQLSEL_SKIP S5; all specs same verdicts; differential
  4,800 statements (seeds 101-180, COLUMNAR AUTO vs OFF) 0 differences,
  205 of them decided row by row.
- Linux 1M (CT1M, cloud): COUNT/SUM/MIN/MAX WHERE A < 500000 plus SUM WHERE
  A >= 123457 AND A < 876543 in one run: 0.04 s, vs 1.56 s with the old
  rule and 2.00 s with SET COLUMNAR OFF.

## Fix: REPLACE under natural order left a tag behind (DQ-0150)

- Seen during step 3 (2026-12-19 PT): after REPLACE N WITH ... under SET
  ORDER TO 0, STATUS showed "tag=N", and a later ORDER BY N LIMIT ride took
  N as the active order. Cause: xindex with_tag_switched_ (index upkeep for
  REPLACE, APPEND, DELETE/RECALL) put back only a NAMED saved tag, and
  natural order has none.
- Engine-core fix, approved by the owner on a card 2026-12-19 PT:
  CdxBackend::clearTag() (the four resets open() does),
  IndexManager::clearTag(), and in with_tag_switched_
  `else if (saved_tag.empty()) im.clearTag();`. No reopen, so a write
  costs the same. The RAM-disk and CNX backends always report a tag and are
  unchanged.
- Proof: INDEX_RIDE_ANY R6 (the build before reads tag=N and its ride line
  lacks "(not the active order)"); all specs same verdicts; ODBC driver
  8/8.

## C3a: the write hook and the per-session delta file (DQ-0151)

- Plan: C3 plan doc (Claude Doc, 2026-12-19 PT), rulings C3-a..C3-h. Owner
  chose "Accept all, start C3a" on a card 2026-12-19 PT; that also approved
  the engine-core seam (CS-h) below. C3a writes the record; reads do not
  use it yet (C3b), and MERGECOL is C3c.
- Core seam, include/xbase/write_hooks.hpp + src/xbase/write_hooks.cpp,
  the same pattern as index_hooks (an upper layer installs function
  pointers; nothing installed = no cost but one null test):
  session_start in DbArea::bumpWriteGeneration_ (once per writing
  session, with the new generation), row_write in DbArea::writeCurrent
  (before the row bytes, every in-place write and append funnels there),
  session_close in DbArea::close (while the file is still open).
- Delta file <table>.xcold beside the copy, written only at session close
  (temp file + rename): a header naming the copy (generation, build time,
  rows), then one entry per closed session: generation before and after,
  record count, size, mtime, fingerprint, and the sorted distinct record
  numbers written. FNV-1a footer. A delta that names another copy is
  started afresh; BUILDCOL and DROPCOL remove it; ERASE removes it (table
  companions).
- Complete = every generation after the copy's has a closed session, the
  newest session's generation is the table's now, and its stamps equal the
  table's now. A crash (no close), PACK, ZAP or a writer without the hook
  (DOTTALK_XCOL_DELTA=0, older builds, other tools) leaves a generation
  with no closed session or stamps that differ, so the delta reads
  "incomplete" and the copy stays stale, as today.
- Output: STATUS and BUILDCOL STATUS add one line after the XCOL line:
  "XCOL DELTA  : S session(s), C changed row(s) in B block(s), N new
  row(s); generation X -> Y, complete" (or ", incomplete (why)"), plus
  "; open session here: R row(s)" while this process is writing.
- Switch DOTTALK_XCOL_DELTA=0 installs no hook.
- Proof: spec XCOL_DELTA (registry 205; D1 one session, D2 two areas closed
  in either order, D3 append = new rows, D4 PACK = incomplete, D5 writer
  with the switch off = incomplete, D6 BUILDCOL/DROPCOL reset); XCOL_BUILD
  and XCOL_FRESHNESS graders skip the new line; all specs same verdicts;
  ODBC driver 8/8 (it compiles the hook file, installs nothing). By hand:
  kill -9 mid-session leaves no entry, copy stays stale.
- Write cost, Linux cloud, 200,000 row writes (SQLSEL UPDATE in 10,000-row
  statements on a 1M copy, two runs each): hook on 23.6 / 18.5 s, switch
  off 21.0 / 18.0 s, build before C3a 19.2 / 17.6 s. About 3 %, inside the
  run-to-run spread. The delta for 200,000 rows is 1.6 MB.
- Open for C3b: Windows may move a file's mtime after close (NTFS lazy
  LastWriteTime); Check-C3A reports whether the delta line reads "complete"
  after close there.

## C3b: reads use the delta (DQ-0152)

- Owner "goo" (2026-12-19 PT), after C3a passed on Grimwood: carry on through
  C3b and C3c, each its own PR. CLI only, no engine core.
- A STALE copy is still read when its delta is complete and its stamps
  match the table now (the test that makes the XCOL DELTA line say
  "complete"). The blocks holding a changed row are dirty: load_zone_map
  marks every cell of a dirty block unusable, so SQLSEL WHERE skipping and
  COUNT FOR never pass one over, and try_xcol_aggregate reads a dirty block
  from the table, encoded as BUILDCOL would (new cli::xcol::encode_rows,
  the same encode_value), deciding it row by row like a C2b-3 undecided
  block. Rows past the copy's end (appends) are read the same way, in
  block-sized units.
- The writer's own open session (ruling C3-c): this process's open write
  session on the area is read too; its rows are dirty, once every earlier
  generation has a closed session and the session found the table as the
  last closed session (or the copy) left it (record count, size,
  structure; not mtime, which its own generation bump has moved). The
  XCOL DELTA line then ends "; open session here: R row(s), read here".
  Specs XCOL_SKIP K6/K7, XCOL_SQLSEL_SKIP S9 and XCOL_SQLSEL_AGG G9 wrote
  and read in one open and expected "stale": they now read the copy.
- Not rescued (stale exactly as before, same reason text): an incomplete or
  damaged delta, another writer's open session (another area or process),
  a changed structure, fewer rows than the copy.
- Ruling C3-f: past 25% dirty blocks the trace adds "; MERGECOL
  suggested".
- Trace: aggregate line adds "; d changed block(s) and n new row(s) read
  from the table"; skip lines add "(d changed since the copy, n new
  row(s))". Switch DOTTALK_XCOL_DELTA_READ=0.
- Proof: spec XCOL_DELTA_READ (registry 206: R1 one changed row, R2
  appends, R3 WHERE skip + COUNT FOR, R4 DELETE/NULL/date in a changed
  block, R5 open session stays stale, R6 PACK stale then BUILDCOL fresh;
  the build with the switch off fails it); all specs same verdicts as
  C3a; ODBC driver 8/8; differential with write sessions between BUILDCOL
  and the reads (UPDATE, REPLACE, DELETE, RECALL, APPEND; seeds 1-100,
  6,000 statements, COLUMNAR AUTO vs OFF) 0 differences, about 1,250 of
  them read with changed blocks or new rows.
- Linux 1M (CT1M, cloud), COUNT/SUM/MIN/MAX plus a WHERE SUM in one
  process (start-up included), after one closed session that changed:
  100 rows 0.03 s (switch off 1.7 s, copy off 1.7 s); 1% contiguous (2
  dirty blocks) 0.03 s vs 1.8 s; 10% contiguous (13 blocks) 0.06 s vs
  1.6 s; 1% scattered (every block dirty) 0.18 s vs 1.8 s. Same answers in
  every case.
- Second differential, half the seeds reading inside the writer's own open
  session: seeds 201-300, 6,000 statements, 0 differences.

## C3c: MERGECOL (DQ-0153)

- Ruling C3-e (C3 plan accepted 2026-12-19 PT; owner "goo" to carry on).
  New command MERGECOL [VERIFY] (cmd_xcol.cpp usage contract; registry,
  dotref). CLI only.
- Runs only when the copy is fresh (says so, writes nothing) or its delta
  covers every write (copy_usable, the C3b test, the writer's own open
  session included). Blocks holding a changed row, and blocks whose row
  count changed (the last block when rows were appended) plus new blocks,
  are encoded from the table; every other block's values come from the old
  copy (ColumnReader, checksums checked). The rest is BUILDCOL's own writer
  (build_impl): same zones, checksums, temp file + rename, table lock, the
  same "table moved" refusal, plus a refusal when the table moved after the
  delta was read. The delta is removed only after the rename.
- A delta that does not cover the writes (crash, PACK, a writer without the
  hook) is refused with the reason: run BUILDCOL.
- Proof: spec XCOL_MERGE (registry 207, M1-M6); all specs same verdicts;
  ODBC driver 8/8; differential seeds 1-100 (gen4: the C3b writes, then
  MERGECOL VERIFY on 70 % of seeds): answers AUTO vs OFF 0 differences,
  VERIFY PASS on every merge, and the merged file equals a fresh BUILDCOL
  byte for byte except the build time and the header checksum (71 of 71
  merges). kill -9 during MERGECOL (1M, four timings) leaves the old copy
  and its delta, still read correctly; the next MERGECOL completes.
- Linux 1M (CT1M, 5 columns, start-up included): MERGECOL 0.34 s (1 block
  encoded, 122 kept), 0.31 s (1 %: 2 / 121), 0.32 s (10 %: 13 / 110) vs
  BUILDCOL 0.34-0.40 s. On a narrow table writing the whole 54 MB file
  dominates; MERGECOL reads the copy instead of every row, which matters
  more for wide rows.
- Check-C3C PASSED on Grimwood 2026-12-19 PT: all specs, test_xcol_cli
  14/14, 1M after a 100-row UPDATE MERGECOL VERIFY encoded 1 of 123 blocks
  and kept 122, the merged 53.4 MB file equals a fresh BUILDCOL outside the
  build time and header hash, MERGECOL 0.52 s vs BUILDCOL 0.82 s (command's
  own time); curated 39/39; ODBC 255/263 both flavors. DQ-0153 done; C3
  (C3a delta, C3b reads, C3c MERGECOL) complete.

## Demo stopping point (2026-12-20 PT, DQ-0205)

Owner 2026-12-20 PT: "let's finish columnar to a reasonable stopping point,
for a demo. Then we will decide later how far to take it." No new phase; three
pieces:

- Demo `dottalkpp/data/scripts/demos/columnar_tour.dts` (+ golden), run by
  `tools/demos/run_demo.py` (demos ruling option C, 2026-12-09). It builds a
  100,000-row table in the engine, BUILDCOL (13 blocks), asks a date-range
  aggregate with SET COLUMNAR OFF then AUTO (11 of 13 blocks skipped), an
  AMOUNT question (nothing skipped, still read from the column values), the
  same on a copy SORTed by AMOUNT (12 of 13 skipped: clustering on a sort key),
  a 50-row UPDATE (1 changed block read from the table), MERGECOL VERIFY
  (1 block encoded, 12 kept). Times are normalized out of the golden.
- Fix found while measuring the evaluator vs index vs column copy comparison
  (X64BASE_EVALUATOR_VS_INDEX_VS_COLUMN_COPY_2026-12-20.md beside this file):
  a lone `SELECT COUNT(*) ... [WHERE ...]` took the single-table COUNT(*) scan
  and never the copy's aggregate. It now calls try_xcol_aggregate first (same
  rules; trace "XCOL: SQLSEL COUNT(*) read from the column copy (...)"), and
  anything the copy does not decide takes the scan unchanged. Linux 1M,
  C > 50: 0.36 -> 0.04 s. Spec XCOL_SQLSEL_SKIP S1/S3/S6/S8/S9 expectations
  moved; S4/S7/S11 and the S9 UPDATE/DELETE sources keep the row-path skip.
  Linux: all specs same verdicts as development cc17bfa33; differential seeds
  401-460 (3,600 statements, 723 lone COUNT(*) read from the copy, writes
  between) 0 differences AUTO vs OFF.
- TPC-H: the copy answers only plain one-table aggregates of bare fields and
  WHERE block skipping; TPC-H's queries are joins, GROUP BY and expressions,
  and lineitem is not clustered on a date, so little change is expected. The
  Windows check measures SF0.01 and SF1 with and without copies (Check-COLDEMO).

Follow-up 2026-12-21 PT. On Grimwood the demo took about 510 s and
run_demo.py's 300 s limit killed it (PR 605's check showed "RUN"). Almost all
of it was the ten 10,000-row setup UPDATEs: with record-level write locks on
(the default since 2026-12-19) every staged row creates and removes its own
lock file, about 4 ms a row on Windows (Linux strace: 400,362 opens and
200,096 unlinks for the fill). A run killed mid-fill also leaves thousands of
SALES.dbf.lock.<recno> files behind. The demo now fills under LOCK TABLE:
SQLSEL borrows a lock the caller already holds and takes no row locks
(sqlsel_statement.cpp enlist_sql_transaction, "borrowed"). Linux: 347 opens,
60 unlinks, demo 10.6 -> 5.4 s. The 50-row UPDATE in part D still takes the
normal row-lock path. The per-row cost itself is a record-locks question
(escalation past N rows), raised with the owner, not changed here.

## Step 2 CG-1: one batch evaluator; expression sums from the copy (DQ-0245)

Plan: Claude Doc "Columnar GROUP BY in batches: plan"
(https://claude.ai/artifact/V4EytCKEeXp5LPm8JevxX5). Owner card 2026-12-21
3:11 PM PT "Accept all, start CG-1": rulings CG-a..CG-f as recommended
(one table, bare-field keys, plain aggregates plus + - * / arguments;
answers byte-identical to the row path, any doubt goes to rows; keep the
six-decimal per-row rounding; one batch evaluator in src/cli/expr, reused
by Rangefinder step 4e; 10,000-group limit; order CG-1, CG-2, CG-3). CLI
only, no engine core.

Prior art: the column-at-a-time engines MonetDB/X100 (Boncz, Zukowski,
Nes, CIDR 2005) and DuckDB (2,048-value vectors with selection vectors);
in our tree BoundPredicate/zone_verdict (block skipping), PreparedNumeric
(the row path's expression program) and try_xcol_aggregate.

What CG-1 adds (include/cli/expr/typed_batch.hpp, src/cli/expr/typed_batch.cpp):

- TypedBatch: one block's typed cells (8-byte doubles for N/F, YYYYMMDD
  digits for D, text otherwise) with their status bytes and deleted flags.
- batch_verdicts / select_batch: the WHERE decided per row from the typed
  cells, with the same True / False / Defer rules as zone_verdict; the first
  live undecided row sends the statement to the rows.
- BatchNumeric: + - * / over N/F fields and numbers, a column at a time.
  A NULL operand, a function call, a non-N/F field or RECNO()/DELETED()
  sends the statement to the rows. (An alias-qualified field did too until
  DQ-0234, 2026-12-21 PT; both paths now answer it.) A division by 0 or a
  blank goes to the rows, which refuse it or give NULL (AIF-117, 2026-12-24 PT; it gave 0).
- Rounding (ruling CG-c): the row path stores each expression value as
  std::to_string text and sums std::stod of it. include/cli/expr/text_round.hpp
  gives the same double without the text when it can prove it (|v*1e6| <
  2^52 and not near a half), else does the text round trip.
  dottalkpp_text_round_test checks 13,000,016 values (TPC-H shapes, random,
  near halves, edges): 0 differ.

try_xcol_aggregate now answers SUM / AVG of such expressions with no
GROUP BY. Spec XCOL_SQLSEL_AGG block G13 (and G9's SUM(A * 2) line moved:
read from the copy).

Measured, Linux cloud, 4 cores, TPC-H-derived SF1 lineitem (6,001,215 rows,
BUILDCOL 6.8 s, 997 MB, 733 blocks), warm cache, same answers AUTO vs OFF:

| Statement | Copy | Rows |
|---|---|---|
| Q06 (123141078.228299) | 0.75 s | 13.8 s |
| SUM(price * (1 - disc)), AVG(price * (1 - disc) * (1 + tax)), COUNT(*) | 0.55 s | 16.5 s |
| Plain sums of bare fields (C2b-2) | 0.45 s | 11.9 s |

Proof, Linux: differential (100 seeds, 8,000 statements over random tables
with writes between, 40% expression aggregates; 2,430 read from the copy,
2,400 of them with changed blocks): 0 differences AUTO vs OFF. All specs:
see the PR. Windows: tools/checks/pr/Check-CG1EVAL-Windows.ps1 (rounding
test, column copy specs, SF1 Q06 and the expression aggregate AUTO vs OFF,
curated suite, ODBC regression).

Merged as PR 649; Check-CG1EVAL passed on Grimwood 2026-12-21.

## Step 2 CG-2: GROUP BY from the copy (DQ-0246)

Same plan and rulings as CG-1 (CG-a bare-field keys, CG-b identical
answers, CG-e 10,000 groups). try_xcol_aggregate takes the GROUP BY text and
files each selected row into a group by one exact key built from the copy's
typed cells, with the row path's equality (row_in_group, value_equal):

- N/F: the stored double (-0 counted as 0; the copy holds status 0 only for
  plain decimal text, so the double is the one value_equal compares).
- D: the eight stored digits.
- C: the trimmed text, upper-cased unless SET CASE ON (sql_text_key). A text
  that looks like a number ('0012' equals '12' on the rows) or holds a byte
  outside printable ASCII goes to the rows.
- NULL: one group per key position, as the rows file NULL kinds together.
- A blank or not-a-number key cell (status 2), an expression key or a select
  alias, a type other than N/F/D/C, or more than 10,000 groups go to the rows.

Groups keep first-record order, as the row path files them. Each group's
key cells are read back from its first record exactly as the row path reads
them (rtrimmed field text, Null where the bit is set). COUNT(*), plain
aggregates and CG-1 expression sums are kept per group in record order.
HAVING, ORDER BY, LIMIT and DISTINCT then work on the group rows unchanged,
so with GROUP BY they no longer send the statement to the rows. Trace:
"XCOL: SQLSEL aggregate read from the column copy (..., N group(s))".
Switch DOTTALK_XCOL_GROUP=0. Spec XCOL_SQLSEL_AGG G9 and G12 lines moved and
block G14 was added.

Measured, Linux cloud, 4 cores, TPC-H-derived SF1 lineitem, warm cache:
Q01 3.2 s from the copy vs 32.1 s on rows, peak memory 19 MB vs 5.1 GB, with
identical result rows. The WHERE (l_shipdate <= a date) leaves every block
undecided (lineitem is not sorted by date), so every row is decided from the
copy's date column.

Proof, Linux: differential of GROUP BY statements (keys G, C with mixed
case, numeric-looking and blank text, D and F with NULLs, B, E, A and pairs;
HAVING, ORDER BY, LIMIT, DISTINCT, SET CASE ON and an active index order in
some seeds; writes between): see the PR for totals. All specs: see the PR.
Windows: tools/checks/pr/Check-CG2GROUP-Windows.ps1.

Merged as PR 651.

## Step 2 CG-3: the docs (DQ-0247)

Teaching document COLUMN_COPY_BATCHES_EXPLAINED_V1.md beside this file (credit, words, a
Mermaid flow, a worked block run as written, the fallback reasons, the proof and the numbers);
SQLsel manual section 11b; performance manual habit 7. Found while writing: a WHERE with
CTOD('...') is not folded into a constant, so the copy cannot use it; DATE '...'
works. Fixed 2026-12-21 PT (DQ-0248): the SQLSEL binder works a constant date out once
(CTOD, GOMONTH, DATEADD, +/- days), spec block G15.

## Next

- Candidate: a NULL WHERE cell decided by SQL three-valued logic instead
  of falling back (needs a go).
- C3 done with C3c. Candidates (each needs a go): MERGECOL on its own past
  a threshold (C3-e other choice); the ODBC driver installs the write hook
  (C3-g); MERGECOL copying kept blocks as raw bytes.

## Step 3: faster joins (plan approved 2026-12-21 PT)

Owner card "Accept all, start J-1" (2026-12-21 8:17 PM PT) approved the plan
"Faster joins from the column copy: plan"
(https://claude.ai/artifact/N9DT4A8C8kudTRzu4mzbHM) and its rulings JN-a to
JN-f. Joins already worked and gave the right answers; this step makes them
faster and smaller. Measured at SF1 on Linux (development 64a8ce9ef5): Q05
140 s (110 s matching rows in a poor join order), Q20 113 s (one grouped
subquery built three times), Q21 73 s, Q09 42 s and 6.5 GB, Q03 28 s
(15 s reading and filtering rows), Q18 26 s.

| Step | What | Uses the column copy |
| --- | --- | --- |
| J-1 | Join order by estimated stage size, equal-key classes | no |
| J-2 | Field pruning with subqueries and derived tables | no |
| J-3 | Filter and read join sources from the column copy | yes |
| J-4 | Subqueries that repeat work (Q20, Q21) | partly |
| J-5 | Join sources held as columns (memory) | yes |

Rulings: JN-a include J-1, J-2 and J-4; JN-b order J-1 to J-5; JN-c answers
byte-identical, any doubt goes to today's path; JN-d estimates from counts
made during the statement, no stored statistics (those stay with Rangefinder
step 4d); JN-e no engine-core change; JN-f peak memory reported in every PR.

### J-1: join order by estimated stage size (DQ-0249)

`execute_multi_join` (src/cli/sqlsel_statement.cpp) orders the planned INNER
prefix (3 to 12 tables) by dynamic programming over table subsets. A subset's
rows are its tables' rows times, along its most selective spanning tree, 1 /
the larger distinct-key count of each linking equality (counted from the
filtered sources). Multiplying every equality instead underestimated the
composite (partkey, suppkey) key of Q09 and made it slower, so the spanning
tree is used. A stage also costs its new table's rows per bucket key part,
and a stage files rows under one key part per new-table column. Equalities
that share a column imply one more when every column in the class has one
field type (text and number equality is not transitive across types).
`DOTTALK_JOIN_ORDER=SIZE` restores the old rule exactly.

Measured, Linux, SF1, one query per process, peak memory unchanged:

| Query | Before (s) | J-1 (s) |
| --- | --- | --- |
| Q05 | 140 | 16 |
| Q09 | 42 | 37 |
| Q21 | 73 | 61 |
| Q03 | 28 | 19 |
| Q18 | 26 | 27 |

Only Q05's order changed in a way that matters; the other rows are within
this machine's run-to-run spread (Q09 under the old rule: 37 s in the same
session). Proof: a differential of 100 seeds and 2,500 random 3-to-6-table
joins (INNER, LEFT at the end, WHERE equalities across tables, mixed N and C
keys, NULL keys, deleted rows), new rule against `DOTTALK_JOIN_ORDER=SIZE`,
gave 0 differences; all six TPC-H answers are identical; every spec gives
the same verdict as development 64a8ce9ef5; new spec `SQLSEL_JOIN_ORDER`
(five row sets equal SQLite). Check: `tools/checks/pr/Check-JOINORDER-Windows.ps1`.

Windows (Grimwood, 2026-12-22 PT, development 84e7df7b1, one run each): the
check passed, with the same answers under both orders. Q05 went from 140.5 to
19.2 s, Q21 from 73.3 to 69.1 s, and Q09 from 38.3 to 43.3 s. One run cannot
say whether the Q09 difference is the new order or run-to-run spread.
