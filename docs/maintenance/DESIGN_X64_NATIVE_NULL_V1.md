# x64 native NULL: a declared per-row null bitmap (design draft for review)

    status  : RULED 2026-11-28 (R1-R5, section 9); implementation not started. Analysis from source.
    author  : member.ai.claude (cloud thread), 2026-11-28
    owner   : member.derald
    asks    : 5 rulings (section 8); ALL FIVE ruled 2026-11-28 (section 9). No AIF claimed; proposed as a new AIF, sibling to AIF-091 (VFP NULL).
    origin  : owner 2026-11-28: "we always want the gold standard, unless it costs platinum ...
              what is the professional way? We are not tied to VFP."

## 1. Answer in one paragraph

The professional design keeps NULL **separate from any value and separate from any other feature**. That
is what PostgreSQL (tuple null bitmap), SQL Server (NULL bitmap in every row), Arrow (validity bitmap) and
Parquet (definition levels) all do. VFP's `_NullFlags` differs in two ways: it is a hidden *column* whose
meaning is its name, and it shares bits with Varchar lengths. For x64 the gold standard is a per-row null
bitmap whose existence and width are **declared in the x64 header**, with nullability declared **per field
in the X64M metadata**, used **only** for NULL. Varchar gets its own length encoding.

None of the storage work is platinum, because the engine already has most of it (section 3). The costly
part is semantics: SQLSEL three-valued logic everywhere and index key ordering. That is gold-priced work,
not platinum. The one item that is genuinely **platinum** is making the *native xBase language* (REPLACE,
SUM, COUNT FOR, LOCATE, expression arithmetic) fully SQL-NULL-correct. I recommend not doing that (ruling R5).

## 2. What exists today (measured from source)

The three headers already layer this correctly. Only the writer and the declaration are missing.

| Layer | Already there | Source |
|---|---|---|
| `xbase.hpp` (neutral) | `NullFlagsColumn {present, offset, length}`, `NullBitLayout`, `fieldIsNullable`, `fieldIsNullFromBuffer`, `fieldIsNull` (staged), `setFieldNull`, `replaceFieldNull`. Record write **recomputes** the bitmap from `_fd_null` on every store. None of it checks flavor | `include/xbase.hpp:223-525`, `src/xbase/record_view.cpp:368-450` |
| `xbase_vfp.hpp` | Byte-18 descriptor flags decoded for 0x30-0x32 **and 0x64** ("X64 carries flags BY INHERITANCE", unit-tested). Trailing system column partitioned into `NullFlagsColumn` | `include/xbase_vfp.hpp:179, 331, 376` |
| `xbase_64.hpp` | Self-describing header. `LargeHeaderExtension` has `reserved32` and `reserved[3]`. `X64FieldMetaEntry.flags` (u16) has one bit used (PRIMARY 0x0001). **Readers refuse unknown table flags**: `"x64 table_flags contain unknown bits"` | `include/xbase_64.hpp:95-264, 607` |
| Writer | `serialize_x64_dbf` writes `vf.flags = 0` and never builds a bitmap. All x64 creation (CREATE, COPY, DDL, BBS, AUTODBF) goes through `create_dbf`, so there is **one writer** | `src/xbase/dbf_create.cpp:595, 639`; callers in `cmd_create/copy/ddl/autodbf/bbs_store` |
| Record geometry | Field offsets come from accumulating field lengths. Record length comes from `record_size_64`. **Trailing bytes after the last field are already tolerated**, which is how `_NullFlags` works | `include/xbase.hpp:637-671`, `xbase_64.hpp:661` |
| Expression engine | `ISNULL()` reads the bitmap | `src/cli/expr/glue_xbase.cpp:249` |
| Display | `LIST` prints `.NULL.` | `include/cli/null_display.hpp` |
| SQLSEL | 4-state predicate seam (TRUE/FALSE/UNKNOWN/ERROR) built for outer-join absence. `TupleCellKind {Present, ProducedAbsent}`, with comments marking where `StoredNull` goes. `NULL` refused in DML | `src/cli/tuple_types.hpp:61-75`, `sqlsel_statement.cpp:453, 1383, 4042` |
| Indexes | **NULL-unaware for every flavor, VFP included**: no index code reads null state | `git grep` over `src/xindex`, cdx: zero hits |

## 3. The design

### 3.1 Declaration (header). Old binaries refuse instead of misreading.
- New table flag **`DBF64_FLAG_HAS_NULL_BITMAP = 0x00000010`**. Because readers already reject unknown
  table flags, every existing binary **refuses** a nullable x64 table with a clear error. It cannot misread
  the trailing bytes. No extra mechanism is needed.
- New field flag **`X64_FIELD_FLAG_NULLABLE = 0x0002`** in `X64FieldMetaEntry.flags`. This is the
  authoritative declaration, next to PRIMARY. A PRIMARY field may not be NULLABLE (refuse at CREATE).
- `LargeHeaderExtension.reserved32` becomes **`null_bitmap_bytes`**, the declared width, so a reader never
  derives it. Readers check it against `ceil(nullable_count / 8)` and refuse on mismatch (the house
  "count is a fact about a loop" rule).
- Byte 18 of the compatible descriptor gets 0x02 too, as a courtesy mirror. **X64M is the authority**,
  and a disagreement refuses.

### 3.2 Storage (row)
- Bitmap **trails** the last field: `record_size_64 = 1 + sum(field lengths) + null_bitmap_bytes`. Every
  existing offset computation stays valid. A leading bitmap would shift every field and touch every reader.
- Bit *k* is the *k*-th nullable field in physical order, LSB-first (the same convention
  `assign_null_bits` already proves against VFP bytes). Bit set means NULL.
- **No hidden column.** The bitmap is not in the field list, so no partition step and no `_NullFlags`
  name anywhere in x64.
- When a cell is NULL, its field bytes are written as the typed blank. A NULL-unaware tool (python
  `dbfread`, old exports) degrades to "blank", the honest best-effort reading, and never sees garbage.
- `APPEND BLANK` and `INSERT` without a value: **ruling R2** decides whether a nullable field defaults to
  NULL (SQL) or to blank (xBase).

### 3.3 Varchar is separate
`V`/`Q` on x64 store their own length (for example a 1-2 byte length prefix inside the field) and never
consume null-bitmap bits. That is a separate small lane. It is listed here only so the bitmap is never
shared again.

### 3.4 Reader reuse
The x64 loader sets `_extras[i].nullable` from X64M, then sets `NullFlagsColumn{present=true,
offset=1+sum, length=null_bitmap_bytes}` directly instead of partitioning a column. It builds
`_null_layout` with `varlength=false`. **Everything above that point is reused unchanged:** read,
staged set, recompute-on-write, `ISNULL`, `.NULL.` display, and the AIF-091 write fixes (the null bit
cleared by a value write).

## 4. Semantics (where the real cost is)

| Surface | Gold-standard behaviour | Seam today |
|---|---|---|
| SQLSEL cell | `TupleCellKind::StoredNull`, read via `fieldIsNullFromBuffer` | Planned in comments |
| Comparisons, WHERE, ON, HAVING | NULL gives UNKNOWN. WHERE keeps TRUE only | Exists for ProducedAbsent; extend |
| `IS NULL` / `IS NOT NULL` | New grammar | Missing |
| `COALESCE`, `NULLIF` (and `CASE`) | New functions | Missing (also blocks 3 Cascade views) |
| Aggregates | Skip NULL. COUNT(col) counts non-NULL. **Ruling R3**: a *blank* in a nullable column is a value | Skip-blank rule (OQ-10) exists |
| DISTINCT, GROUP BY, set ops | NULLs group together (SQL rule) | Extend the comparator |
| ORDER BY | **Ruling R4**: NULLS FIRST (VFP/SQL Server) or LAST (PostgreSQL), plus explicit `NULLS FIRST/LAST` | Marked "NULL-READY" at `sqlsel_statement.cpp:1383` |
| JOIN keys | NULL never matches, not even NULL | CDX seek + typed revalidation exists; add the NULL test |
| DML | `NULL` literal allowed on nullable fields, refused on others | Refusal at :4042 becomes conditional |
| Native xBase | `ISNULL()` and `.NULL.` display only. **Ruling R5** | -- |

### Indexes
A NULL key needs a distinct encoding so it never collides with blank and sorts consistently. The gold
form is a 1-byte null-indicator prefix on keys of nullable columns, in the CDX native writer, the CNX
writer and the LMDB key builder. This is new for **every** flavor, since VFP NULL is index-unaware today
too. A safe interim exists: index NULL as its blank key and let SQLSEL's existing post-seek revalidation
drop NULL rows from equality matches. Order then puts NULLs among blanks, which is documented rather
than silent.

**Built in P4 (2026-11-29)** for LMDB CDX, CNX and native CDX, and for INX right after it; see
section 10.

## 5. Migration and other consumers

- **Existing x64 tables:** untouched. No flag, no bitmap, identical bytes. Nullability is opt-in per
  CREATE, or through a rewrite (COPY / MODIFY STRUCTURE).
- **VFP to x64 COPY:** becomes lossless for NULL (bits map one to one). **x64 to VFP:** rebuild `_NullFlags`.
- **SQLite to x64 import:** sets bits. Cascade could be re-imported as nullable later (optional; the
  AIF-169 battery works on blanks today).
- **MINIDB / WRITEBACK / PACK / ZAP:** copy whole records, so the bitmap travels with `record_size_64`.
  One check per path, no redesign.
- **Python readers** (`tools/fullstack_docs/dbfread.py`, datadict parser) and the **pydottalk binding**:
  read `null_bitmap_bytes` and expose None. Until then they see blanks (section 3.2).

## 6. Cost estimate and platinum check

| Phase | Scope | Size | Platinum? |
|---|---|---|---|
| P1 Format | Two flags, `null_bitmap_bytes`, writer, x64 loader wiring, CREATE `NULL` on x64, refusal tests, x64 twin of NULLASSERT, old-binary refusal proof | Small. Most of the machinery is reused | No |
| P2 Conversions | COPY VFP to/from x64, SQLite import, python readers | Small-medium | No |
| P3 SQLSEL semantics | StoredNull, UNKNOWN everywhere, IS [NOT] NULL, COALESCE/NULLIF, aggregates, grouping, ORDER BY, joins, DML NULL. Oracle-gated by the existing SQLite specs plus Cascade | **Medium-large.** The biggest lane, but the seam was built for it | No |
| P4 Index keys | Null-indicator prefix in CDX/CNX/LMDB for nullable columns, both flavors | Medium (three backends, key-order proofs) | No, with the interim in section 4 |
| P5 Native-language NULL | SQL-correct NULL propagation through every xBase command and expression | Large, cross-cutting, changes long-standing xBase behaviour | **Yes, platinum** |

The gold standard (P1-P4) is reachable at gold prices. P5 is the only item that needs the deep discussion.

## 7. What I am not claiming

- Nothing was built or run. The sizes are judgments from source, not measurements.
- The x64 read path of a nullable table is untested, because no such file exists. P1's first proof is
  exactly that.
- I have not audited every consumer of x64 record bytes beyond those named in section 5.

## 8. Rulings needed

- **R1** Adopt the declared-bitmap design (sections 3.1-3.2) over VFP `_NullFlags` for x64? *Recommended: yes.*
- **R2** Default for a nullable field on APPEND/INSERT without a value: NULL (SQL) or blank (xBase)?
  *Recommended: NULL for SQLSEL INSERT, blank for native APPEND BLANK, with each documented.*
- **R3** In a nullable column, is a stored blank a value distinct from NULL? *Recommended: yes. That is
  the point of having NULL.*
- **R4** Default NULL sort position? *Recommended: NULLS FIRST (VFP and SQL Server precedent), with
  explicit NULLS FIRST/LAST syntax in SQLSEL.*
- **R5** Native xBase language: VFP-style (ISNULL, `.NULL.` display, propagation in expressions only) or
  full SQL semantics everywhere? *Recommended: VFP-style for native; full SQL semantics in SQLSEL only.*
  This is the platinum item and the one for our deep discussion.

## 9. Rulings recorded

- **R5 -- RULED 2026-11-28 (owner, member.derald).** Owner's words: "Dotscript is procedural and not
  intensive ... it doesn't mean sqlsel has to follow vfp conventions", then "ignore if else and follow the
  standard sql logic".
  - **SQLSEL follows standard SQL NULL logic, with no VFP conventions.** That means three-valued
    comparisons (`x = NULL` is UNKNOWN, never TRUE), WHERE/ON/HAVING keep TRUE only, aggregates skip NULL,
    `IS [NOT] NULL` / `COALESCE` / `CASE` behave as in the SQL standard, NULLs group together, and a join
    key never matches NULL. Where VFP and the SQL standard differ, SQLSEL takes the standard.
  - **Native commands and DotScript stay VFP-style.** `ISNULL()`, `.NULL.` display, NULL carried through
    expressions; a condition that evaluates to NULL in `FOR` / `WHILE` / `IF` / `ELSE` is not TRUE (the row
    or branch is not taken). SQL three-valued logic is **not** extended to the procedural `IF`/`ELSE` path.
    This is the P5 platinum item, declined.
  - Consequence to document: the same table can answer differently in the two languages (for example
    native `COUNT FOR x = y` versus SQLSEL `COUNT(*) ... WHERE x = y` once stored NULLs exist). The manual
    must say so where each is described.
  - Nothing built for R5 yet. It shapes P3 (SQLSEL semantics, partly done in AIF-169 item 4: IS NULL,
    COALESCE/NVL/IFNULL, CASE, empty aggregate = NULL) and rules P5 out.
  - Built 2026-12-19 PT (DQ-0139, owner "fix"): the native FOR / WHILE / SET FILTER half. A
    stored NULL used to read as its blank in every condition path, so `COUNT FOR C < 50` counted
    NULL rows. Condition record views now report it (glue::make_record_view(area, sql_null)),
    `eval_condition` combines AND / OR / NOT with the VFP tables (NULL AND .F. = .F., NULL OR .T. =
    .T., NOT NULL = NULL) and a NULL condition is not taken. Not changed: display, DotScript
    IF / ELSE, SQLSEL. Known difference from VFP: EMPTY(NULL) is NULL (VFP: .F.). Switch
    `DOTTALK_FOR_NULL=0` restores the old reading. Spec FOR_NULL.
- **R1-R4 -- RULED 2026-11-28 (owner, "all 4"), each as recommended in section 8:**
  - **R1** x64 NULL is the **declared per-row null bitmap** of sections 3.1-3.2 (table flag
    `DBF64_FLAG_HAS_NULL_BITMAP`, field flag `X64_FIELD_FLAG_NULLABLE`, `null_bitmap_bytes` in the header,
    trailing bitmap, no hidden column), not VFP `_NullFlags`. Varchar gets its own length encoding.
  - **R2** A nullable field given no value is **NULL on SQLSEL INSERT** and **blank on native APPEND
    BLANK**. Both documented where the commands are.
  - **R3** In a nullable column a stored **blank is a value, distinct from NULL** (the same principle as
    the 2026-11-28 "blank is a value" card, now extended to nullable columns).
  - **R4** **NULLS FIRST** is the default sort position (VFP and SQL Server precedent), and SQLSEL gains
    explicit `ORDER BY ... NULLS FIRST | NULLS LAST`.
- Related ruling already in force (2026-11-28 card, AIF-169): on x64 today a **blank is a value, not
  NULL**; IS NULL on a VFP nullable column refuses in SQLSEL until StoredNull exists.

## 10. Build status

- **Two owner cards, 2026-11-29**, refining R4 and display:
  - **NULL is the lowest value.** It sorts first under ASC and last under DESC, as SQLite and SQL Server
    do. An explicit `NULLS FIRST` or `NULLS LAST` wins in either direction. This sharpens R4, whose
    "NULLS FIRST default" was written with ASC in mind.
  - **SQLSEL displays NULL as `.NULL.`**, the same token LIST uses. This covers computed NULLs (CASE with
    no ELSE match, all-NULL COALESCE, empty SUM/AVG/MIN/MAX), which printed blank before. An outer-join
    absence still prints `<UNMATCHED>`.
- **P1 (format): committed 792f6a04a.** Covers the declared bitmap, reader refusals and PRIMARY on a NULL
  field. Graded by ctest `dottalkpp_x64_null_format_test` and `REGRESSION RUN X64NULLASSERT`.
- **P3a (SQLSEL reads stored NULL): built 2026-11-29.**
  - The tuple builder marks a stored NULL cell (the x64 bitmap or VFP `_NullFlags`) as
    `TupleCellKind::Null`, the same kind computed NULLs use. A TABLE-buffered value overrides the stored
    bit.
  - The SQLSEL join row sources (two-table and multi-join) carry the same masks. An equi-join never
    matches a NULL key.
  - Every ORDER BY site uses one comparator with the rule above. The IS NULL refusal on VFP nullable
    columns is retired.
  - Graded by `REGRESSION RUN SQLSEL_STORED_NULL` (24 SQLite pairs). `SQLSEL_NULL_CASE`,
    `SQLSEL_AGGREGATES` and `SQLSEL_CASCADE` were updated for the `.NULL.` display.
  - Known wording gap: the R28 aggregate report still counts a NULL cell under "blank".
- **P3b (SQLSEL writes NULL): built 2026-11-29** (owner "approved", with the TableTalk check).
  - `ChangeEntry` gains `null_fields` beside `new_values`. A staged NULL keeps a `""` value, so older
    consumers see the field changed and at worst a blank.
  - The WAL writes a NULL as `<field>:~` inside `I`/`U` records. A log carrying one is promoted in place to
    TBJ3; logs without one stay TBJ1. A P record never demotes.
  - COMMIT and replay write fields through `apply_staged_field`: a value clears the null bit, a NULL sets
    it.
  - **Two pre-existing defects were found and measured on the VM against the old `table_state.cpp`,
    14 of 16 new ctest markers red:**
    - a value committed or replayed over a NULL cell read back as NULL, because `DbArea::set()` never
      clears the bit;
    - a multi-column SQLSEL INSERT replayed as one row per column, and a `U` for an inserted key landed on
      the live record with that number.
  - SQLSEL INSERT/UPDATE store literal or computed NULL in a field declared NULL and refuse elsewhere,
    naming the field. R2 makes an omitted nullable column NULL.
  - `TABLE BUFFER DUMP` shows a staged NULL as `#f=.NULL.` and a staged blank as `#f=""`.
  - Graded by `REGRESSION RUN SQLSEL_DML_NULL` and ctest `dottalkpp_journal_version_gate_test` (arms
    N0-N6, 80 markers).
- **P3b step 2 (native buffered NULL): owner card 2026-11-29, "lift the refusal".** It needs the
  native overlay readers (SmartList, the table-object overlay) to see a staged NULL too.
- **P3 committed:** engine 83ace38c2 and 8aa02f05f (COMMIT's value write moved back inline so the
  field-write gate still sees it), site 57cd89ba2.
- **P2 (conversions): built 2026-11-29** (owner "continue" on the plan; decision card: a NULL that lands
  where NULL cannot be stored REFUSES, naming field and count, the rule SQLSEL DML follows).
  - Before P2 every rewrite copied each cell as `set(get())`, so a NULL arrived as a blank, silently.
  - `COPY TO ... AS VFP|X64` carries the declaration and every bit. `AS MSDOS|FOX26` refuses a table
    holding NULL before anything is written; a nullable table holding none copies with a note that the
    declaration is dropped.
  - The FIELDMGR rewrite (behind MODIFY STRUCTURE) carries the declaration and the bits. Measured on the
    VM: the old `fields_mgr.cpp` dropped both, on x64 and on VFP.
  - `SORT TO` writes a classic header, so it refuses while an output field holds NULL; the check runs
    before the output file is touched. Making SORT keep NULL needs its writer replaced: a separate item.
    Done 2026-11-29, see "SORT TO keeps NULL" below.
  - DDL schema fields accept `"nullable": true`; the x32 flavors refuse it by name.
  - `IMPORTSQL FILE ... NULL AS <token>` stores NULL where the field is declared NULL and refuses the
    import otherwise. Without the option every cell is data, as before. There is no SQLite import path;
    section 5's line about one described a path that does not exist.
  - `tools/fullstack_docs/dbfread.py` returns `None` for a NULL cell (x64 bitmap, VFP `_NullFlags`). It
    could not read a nullable x64 table at all before, and it misread the name of any flagged x64 field
    (a primary key, for one): it took the u16 name length and u16 flags as one u32.
  - Shared helper `include/xbase/null_carry.hpp`. Graded by `REGRESSION RUN NULL_CONVERT`.
- **P2 committed 7523c1201.**
- **P4 (index keys): built 2026-11-29** (owner "go" on the plan). One rule in `include/xindex/null_key.hpp`.
  - The LMDB-backed CDX stores key bytes, so a tag over a nullable field puts a class byte ahead of each
    key: `0x00` and then `keylen` zero bytes for NULL, `0x01` and then the usual key for any value, blank
    included. NULL sorts below every value and can never collide with a blank. Tags over fields that are
    not nullable keep their exact bytes, so no existing index changes. IndexManager's seam keys,
    `CdxBackend::rebuild`, BUILDLMDB, SEEK's keyed probe and SQLSEL's join probe all use the rule.
  - A NULL cell now has its own seam key, so a blank to NULL edit moves the row. Before, the key did not
    change and the (tag, key) diff skipped the update.
  - An LMDB tag over a nullable field built before P4 holds bare keys. `CdxBackend::setTag` reads the
    largest key; if it does not start with a class byte, the tag refuses with "rebuild it with BUILDLMDB"
    instead of answering. The P4 engine cannot write such a tag, so this check is reviewed, not run.
  - CNX and native CDX-V64 store record numbers and order from the live table. Their comparators gain a
    NULL class ahead of every value.
  - SEEK, INDEXSEEK and FIND confirm a landing against the field, and a NULL cell now equals nothing,
    a blank seek included. Under SET NEAR a NULL is the lowest value.
  - Graded by `REGRESSION RUN NULL_INDEX` (31 markers since 2026-11-30: LMDB CDX 13, CNX 12, native CDX 6).
  - Not done in P4: INX (built next, below). `LMDB DUMP` prints the class byte as is. Separately, and
    older than NULL: CNX and native CDX sorted a blank after every value, while LMDB sorts it before.
    Fixed 2026-11-30 (owner card, option A): CNX and native CDX now sort a blank (an empty or
    unparseable key) after NULL and ahead of every value, the LMDB order.
- **Marker line (2026-11-29, owner chose the fix on the decision card).** The `?` scalar evaluator now
  lexes `.AND.`, `.OR.`, `.NOT.` and evaluates `RECNO()`, `RECCOUNT()`, `EOF()`, `BOF()`, `DELETED()` and
  `ISNULL(field)`. The predicate evaluator joins text + logical as `.T.`/`.F.` and refuses text + number
  with "operator/operand type mismatch" instead of a silent 0. Graded by `REGRESSION RUN FORMULA_MARKERS`;
  NULLASSERT now grades NL_P2 (22 markers).
- **INX keys (2026-11-29, after the marker line).** `INDEX ON` and `REINDEX INX` use the P4 rule through
  `include/cli/inx_null.hpp`. Over a nullable field a 2INX key is `0x00` plus `fd.length` zero bytes for
  NULL and `0x01` plus the padded key for a value, so the header keylen is `fd.length + 1`; a 1INX key is
  the single byte `0x00` for NULL and `0x01` plus the key for a value. Fields that are not nullable keep
  their exact bytes. INDEXSEEK on an INX probes with the value class byte, so it never lands on a NULL.
  An INX over a nullable field written before this (2INX keylen equal to the field length, or a 1INX key
  not starting with a class byte) is refused by `SET INDEX` and `INDEXSEEK` with "rebuild it with REINDEX
  or INDEX ON". Unlike the P4 LMDB check, this one is run: the spec attaches an INX built on a table whose
  field is not nullable. Not covered: `USE ... INDEX` and WORKSPACE restore attach an INX without that
  check. INX attaches to classic tables only. Graded by `REGRESSION RUN NULL_INX` (19 markers, 3
  INDEXSEEK results, both refusals).
- **SORT TO keeps NULL (2026-11-29, after INX).** SORT used to write every output as a hand-built
  dBase III header, whatever the source. Now a VFP or X64 source sorts into its own format through
  `dbf_create::create_dbf`, with the field specs COPY TO ... AS uses (moved unchanged from `cmd_copy.cpp`
  into `include/xbase/rewrite_specs.hpp`, with a field list for SORT's FIELDS). NULL cells are staged
  with `setFieldNull`, as COPY does. Classic sources keep the old writer byte for byte, and the P2 refusal
  stays for them. Side effects: an X64 sort keeps field lengths over 255 and long names, and a VFP or X64
  memo field is created as a real memo field (no spec measures that yet). Graded by NULL_CONVERT (NC_T17 through NC_T17F).
- **Small items (2026-11-29, after SORT).**
  - `tools/staging/check_field_write_callers.py` now tracks direct `setFieldNull()` calls as it tracks
    `set()`; the four existing callers (two in COMMIT, one each in COPY TO ... AS and SORT) are in the
    baseline, IMPORTSQL and table_state are exempt as whole files.
  - SQLSEL's aggregate split names NULL apart from blank ("4 of 6 row(s) carried a value; 2 NULL.").
    With no NULL the line reads exactly as before. Graded in SQLSEL_STORED_NULL.
  - Plain `COPY TO` is a byte copy, so the null bits travel; now measured (NC_T17G/H). `COPY TABLE` is the
    same byte copy between workspaces and is not armed.
  - DDL's positive X64 path is graded (NC_T17I): the spec points TMP at the sandbox for that command.
    NULL_CONVERT is 30 markers.
  - Left as found, with reasons: `LMDBDUMP` is a raw byte tool with no table context, so it cannot know
    whether a leading 0x00/0x01 is a class byte or part of a binary key; it keeps printing bytes. The
    schema `null_policy` EMPTY_AS_NULL would govern SEED CSV, which is still unimplemented, so there is
    nothing for it to act on yet. The P4 LMDB old-tag refusal stays reviewed, not run: the engine cannot
    make a tag on a non-nullable field and then make that field nullable.
- **Soak and promotion (2026-11-30).** NULL_INDEX, NULL_CONVERT, NULL_INX and FORMULA_MARKERS each
  passed twice on build a5c14ecc (Nov 30 2026 05:48:12), recorded in `coordination/SOAK_EVIDENCE.md`,
  and the owner chose to promote all four into the curated suite. X64NULLASSERT (P1) followed the same
  day: two passes on build 0c098c84 (Nov 30 2026 06:03:08), promoted on the owner's "yes".
