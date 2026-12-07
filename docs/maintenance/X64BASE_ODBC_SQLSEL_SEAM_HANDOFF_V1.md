# SQLsel facts for the ODBC driver: hand-off to Codex (AIF-177)

Status: hand-off reference, review-needed. Documentation only; no source changed.
Updated: 2026-12-03 (PT) by member.ai.claude, on Derald's request "let us see if
codex is ready, update the handoff". What changed is in section 12 and 5.5; the
summary gained items 9 and 10. Sections 1-4 were not re-anchored and still cite
the 2026-12-01 baseline.
Written: 2026-12-01 (PT) by member.ai.claude.cowork, on Derald's request
"provide the sqlsel specifics for codex to use with the odbc driver".
Baseline: `development` at 83afc4490 plus the working tree on Grimwood as of this
date. The files cited below had no uncommitted edits at the time of reading.
Audience: Codex, continuing AIF-177 at its stated next gate, "SQLsel
context/result integration and read-only ODBC SELECT"
(`labtalk/registries/ai_portal_tasks.yaml`, task.x64base.odbc.connection_spike).

Read with: `docs/maintenance/X64BASE_ODBC_PDLC_V1.md`,
`docs/maintenance/X64BASE_ODBC_SESSION_SPIKE_V1.md`,
`docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`, `bindings/odbc/README.md`,
and the user manual `docs/manuals/user/sqlsel.md`.

## How to read the marks

- **[V]** verified in source by reading the cited `file:line` on this date.
- **[V-spec]** verified by a registered regression spec's stated contract (the spec
  header was read; the spec was not run for this document).
- **[I]** inferred: follows from verified lines, but no runtime proof exists and the
  exact behaviour was not traced to the end.
- **[DOC]** stated by a tree document, not re-checked in source.
- **[REC]** a recommendation from this hand-off, not a ruling.

Nothing in this document was compiled or run. Line numbers drift; re-anchor with
the `rg` commands in section 11 before you cite one.

**Re-anchored 2026-12-06 at `13cde100c` (dev-42 survey; cite-only edit).**
`src/cli/sqlsel_statement.cpp` is 6,480 lines at that commit. Every
file-qualified citation below now names its location at `13cde100c`; where a
construct MOVED to another file, the new path is given. Bare `:NNNN` citations
in sections 3 and 4 (the grammar, DML and type tables) were NOT rewritten one
by one and still name the 2026-12-01 file: resolve them through this table or
the `rg` commands in section 11. The prose was not re-verified; only the
anchors moved. Chapter: `docs/manuals/developer/dev/dev-42-sqlsel-internals.md`.

| Construct | At `13cde100c` |
| --- | --- |
| `QueryResult` | `include/sqlsel/query_result.hpp:18-22` (moved out of the .cpp) |
| `TupleColumn`, `TupleCellKind`, `kProducedAbsentMarker`, `render_tuple_cell`, `TupleRow` | `include/sqlsel/tuple_types.hpp:42`, `:70`, `:92`, `:98`, `:110` (`src/cli/tuple_types.hpp` is now a 10-line forwarder) |
| `shell_engine()` symbol | `sqlsel_statement.cpp:78` |
| `print_statement_usage` | `:3265-3321` |
| `execute_select_term` | decl `:1875`, def `:3323` (now takes `QueryExecution&` first) |
| `try_execute_select` (set expressions) | `:6260-6316`; CLI wrapper `:6348` |
| `execute_select(const SelectContext&, ...)` | `:6318` |
| `try_execute_statement` | `:6471-6476` |
| `execute_dml_statement` / `run_dml_statement` | `:6440`, `:6465` / `:6359-6418` |
| INSERT / UPDATE / DELETE bodies | `:5917` / `:6056` / `:6187` |
| `begin_dml_scope` / `enlist_sql_transaction` / `commit_sql_transaction` / `rollback_sql_transaction` | `:5174` / `:4924` / `:5014` / `:4888` |
| `statement_without_semicolon` | `:4433-4437` |
| `store_null_into` | `:5206` |
| single-table `compile_where` | `:3667` |
| `opts.overlay_table_buffer = false` | `:3688` (applies outside a transaction; WM-5 reads staged rows at `:3710`) |
| serial deleted-row skip | `:4078`; parallel worker `:3989`; join sources `:933`, `:1510`, `:1632` |
| cursor guard | `keep_current_area()` hook `:3681` (via `sqlsel_statement_cli.cpp`), usage text `:3312` |
| JOIN CDX probe gate / access-path report | `:1483-1494` / `:1706-1724` |

---

## 0. Summary for the next slice

1. **The typed result already exists.** `QueryResult { ok, columns, rows }` is
   produced internally and can be captured through the `QueryResult* result_out`
   parameter of `execute_select_term` without going through stdout.
   `include/sqlsel/query_result.hpp:18-22`, `src/cli/sqlsel_statement.cpp:3323-3324`, `:6314`. [V]
   The public entry points do not expose it (section 2).
2. **Status is not structured.** Every public entry point returns `true` for
   "handled", including refusals and errors; `false` means only "not
   statement-shaped". Errors exist only as `SQLSEL: ...` lines on `std::cout`.
   `sqlsel_statement.cpp:6260-6316`, `:6471-6476`, `:3337-3342`. [V]
3. **SQLsel reads open work areas of the shell engine, not files.** A table must
   be `USE`d in the current workspace of `shell_engine()`.
   `sqlsel_statement.cpp:78`, `:3547-3553`. [V] The spike's `x64odbc::Session`
   opens `DbArea`s by path with no engine (`bindings/odbc/include/session.hpp`),
   so it cannot feed SQLsel as it stands. [I]
4. **Process-global state blocks per-connection isolation** (section 7): the
   shell engine, the static SQL transaction, the session language mode, the
   per-slot table buffers, the parallel-worker setting, stdout, and a
   process-singleton lock owner. [V for each premise; consequences I]
5. **No parameter markers.** There is no `?` placeholder support anywhere in
   SQLsel (section 4.6). The PDLC forbids literal concatenation for binding, so
   `SQLBindParameter` needs new engine work. [V absence, bounded to this file]
6. **The two buffering findings you may have heard about are fixed in source.**
   Commit success is now read from `GroupCommitResult::committed`, not inferred
   from an empty buffer; a staged INSERT's recno is a buffer key and the real
   record number is minted at COMMIT by an append (section 5.3). [V]
7. **Failed-autocommit continuation: confirmed, then fixed (AIF-177,
   2026-12-02).** A failed autocommit left the implicit scope open and the next
   autocommit DML staged silently. Codex reproduced it; it now refuses instead
   (section 5.2, "Resolution").
8. **Owner rulings D1-D5** are recorded in section 10 (blank dates and
   logicals over ODBC, lock-refusal SQLSTATE, SELECT not seeing its own
   transaction's staged rows, DELETE/UPDATE without WHERE).
9. **D6 (shared reader lock files for JOIN) has landed** in ODBC-007
   (`ac02c2804`): `xbase::locks::try_lock_read` / `reader_lock_holders`
   (`include/xbase_locks.hpp:98-101`), used by the SQLsel join readers. [V
   declarations and call sites; runtime per Codex's ODBC-007 closeout]
10. **New since 2026-12-02: the table-buffer journal can now REFUSE to open**
   (AIF-178, committed `0a85d4046`, 2026-12-03). SQLsel's enlistment already
   handles the `false`, but it throws away the reason. Before ODBC carries any
   DML, the caller must report the refusal with its cause (section 5.5).

---

## 1. Where SQLsel lives

| Item | Location | Mark |
| --- | --- | --- |
| Statement coordinator (parser + executor, one file) | `src/cli/sqlsel_statement.cpp` (5,188 lines at the baseline; 6,480 at `13cde100c`) | [V] |
| Public header | `src/cli/sqlsel_statement.hpp:26-54` | [V] |
| Session language mode | `include/sqlsel/mode.hpp:17-26`, `src/sqlsel/mode.cpp` | [V] |
| Typed row carrier | `include/sqlsel/tuple_types.hpp:42-134` | [V] |
| Shell verb that calls it | `src/cli/cmd_sql_select.cpp:187-200` (`sqlsel::try_execute_statement`, `:197`) | [V] |
| Expression engine and function catalog | `src/cli/expr/` ; catalog `src/cli/expr/function_catalog.cpp` | [V] |
| Field value codecs (I/B/Y/T) | `src/xbase/field_codec.cpp:439-452` | [V] |
| CREATE type gate per flavour | `src/xbase/dbf_create.cpp:735-801` | [V] |
| Group commit result | `include/cli/table_buffer.hpp:105-124` | [V] |
| Commit apply (insert identity) | `src/cli/cmd_commit.cpp:363-418` | [V] |
| Library target | `src/sqlsel/CMakeLists.txt` (`add_library(sqlsel STATIC ...)`) | [V] |
| Owning lane / charter | AIF-074, `docs/maintenance/SQLSEL_PDLC_LANE_V1.md` | [DOC] |

**Correction (2026-12-01, after Codex's integration note):** an earlier version
of this paragraph said SQLsel is not a separate library target. That was wrong.
`src/sqlsel/CMakeLists.txt` builds a `sqlsel` STATIC library from `mode.cpp` and
`../cli/sqlsel_statement.cpp`, linking `xbase`, `xexpr`, `xindex` and `memo`. [V]
What stays true: the source sits in `src/cli` and includes CLI headers
(`cli/settings.hpp`, `cli/table_buffer.hpp`, `workarea_util.hpp`,
`sqlsel_statement.cpp:26-76`) [V], and resolves `shell_engine()` by symbol
(`:78`) [V]. So the library exists, but it still depends on CLI state the ODBC
DLL does not have. Codex's `X64BASE_ODBC_SQL_INTEGRATION_V1.md` makes the same
point ("Its CLI dependencies must be separated"). [DOC]

---

## 2. Entry points a driver would call

### 2.1 What is public today [V]

```cpp
namespace sqlsel {
bool try_execute_select(const std::string& tail);       // sqlsel_statement.hpp:30
bool try_execute_statement(const std::string& stmt);    // :35
bool transaction_active() noexcept;                     // :46
void print_statement_usage();                           // :52
enum class SessionMode { Native, Sql, Other };          // mode.hpp:17
SessionMode session_mode() noexcept; void set_session_mode(SessionMode) noexcept;
bool sql_mode() noexcept;                               // mode.hpp:23-25
}
```

`try_execute_statement` dispatch (`sqlsel_statement.cpp:6471-6476`, through
`execute_dml_statement` `:6440` and `run_dml_statement` `:6359`) [V]:

| Leading word | Handler | Line |
| --- | --- | --- |
| `INSERT` | `execute_insert_statement` | 6361, body 5917 |
| `UPDATE` | `execute_update_statement` | 6362, body 6056 |
| `DELETE` | `execute_delete_statement` | 6363, body 6187 |
| `BEGIN [TRANSACTION]` | `begin_dml_scope(true)`; **requires `sql_mode()`** | 6365-6382 |
| `COMMIT` | `commit_sql_transaction` | 6384-6401 |
| `ROLLBACK` | `rollback_sql_transaction` | 6403-6415 |
| anything else | `try_execute_select` (set expressions, then `execute_select_term`) | 6473, 6260 |

A single trailing `;` is stripped (`statement_without_semicolon`, 4433-4437). [V]
One statement per call; there is no batch splitter. [I]

### 2.2 The internal seam that already returns a typed result [V]

```cpp
struct QueryResult {                       // include/sqlsel/query_result.hpp:18-22
    bool ok = false;
    std::vector<dottalk::TupleColumn> columns;
    std::vector<dottalk::TupleRow>    rows;
};
bool execute_select_term(QueryExecution& execution, const std::string& tail_in,
                         QueryResult* result_out); // sqlsel_statement.cpp:1875 decl, :3323 def
```

When `result_out` is non-null, single-table SELECT moves the result into it
instead of printing it (`:3937-3940`); joins (`:3337-3357`), set operands
(`:5083-5090`), expression projection and aggregates take the same pointer. [V]
Set operations are computed on `QueryResult` values and only printed at the end
(`:5109-5118`). [V]

What `result_out` does **not** capture [V]:

- refusals and errors (still `std::cout`, and `ok` stays `false`);
- informational lines such as `DISTINCT reduced N row(s)` (`:3352`, `:3931`),
  `LIMIT reached; N more row(s) available` (`:3359-3362`, `:3944`), access-path
  and parallel decline reports (`:3640`, `:3742`), subquery evaluation counts
  (`:3913`), set-operation counts (`:5102`, `:5114`).

DML has no result object at all: the affected count is only printed by
`finish_dml_statement` (`:4720-4736`). [V]

### 2.3 Recommended seam [REC]

Matches the spike document's "Proposed executable spike contract":

```cpp
namespace sqlsel {
struct Diagnostic { enum Level { Info, Warning, Error } level; std::string sqlstate_hint; std::string text; };
struct StatementResult {
    enum Kind { Rows, RowCount, TransactionControl, Refused, NotAStatement } kind;
    QueryResult rows;                 // Kind::Rows
    std::uint64_t affected = 0;       // Kind::RowCount
    std::vector<Diagnostic> diagnostics;
};
struct Session;                       // owns engine/workspace, transaction, mode, settings, sink
bool execute(Session&, const std::string& statement, StatementResult& out);
}
```

Keep the CLI as a thin renderer over the same call (`emit_query_result` at
`:483-497` becomes the CLI's renderer) so the 18 SQLSEL specs stay the net
(section 9). Do not write a second SQL implementation (spike doc, step 7). [DOC]

---

## 3. Supported grammar

Source of truth for the shape: `print_statement_usage`, `sqlsel_statement.cpp:3265-3321`
[V]; detail from the executor as cited. The user manual sections 3-12 agree except
where flagged.

### 3.1 SELECT

```text
[SELECT] [DISTINCT] <select-list> FROM <source>
    [WHERE <predicate>] [GROUP BY <list>] [HAVING <predicate>]
    [ORDER BY <item> [ASC|DESC] [NULLS FIRST|NULLS LAST] [, ...]]
    [LIMIT <n>]
<select> UNION [ALL] | INTERSECT | EXCEPT <select>
```

| Feature | State | Evidence |
| --- | --- | --- |
| `SELECT` keyword optional (the verb is SQLSEL); statement identified by top-level `FROM` | yes | `:3149-3163` [V] |
| `*`, bare columns, `table.col` | yes | `:3400-3420`, `is_bare_column :128-138` [V] |
| Expressions with `AS` alias | yes (expression-projection path) | `:3208-3235`, `:2246`, `:2352` [V] |
| `DISTINCT` | yes | `:3171-3179` [V] |
| `WHERE` | yes, fail-closed compile | `:3260-3270`, `:3473` [V] |
| `ORDER BY` multi-key, `ASC/DESC`, `NULLS FIRST/LAST` | yes; single key on the fast path, multi-key routes to expression projection | `:215-246`, `:3224-3235`, `:3272-3314` [V] |
| Default NULL order | NULL is lowest: ASC first, DESC last (R4) | `nulls_sort_first :184-188` [V] |
| `LIMIT n` | yes, non-negative integer, cuts the sorted set | `:3316-3327`, `:3494-3496` [V] |
| `OFFSET`, `TOP` | **no** | no `"OFFSET"`/`"TOP"` token in the file [V absence] |
| `GROUP BY`, `HAVING` | yes | `:3181-3206`, `execute_aggregate_term :2476` [V] |
| Aggregates `COUNT(*)`, `COUNT/SUM/AVG/MIN/MAX(x)` | yes; argument may be "one column or expression" | `:1623`, `:1701-1775` (msg at `:1758`) [V] |
| Expressions over aggregates (`SUM(a)-SUM(b)`) | yes | `:3199-3202` [V] |
| INNER/LEFT/RIGHT/FULL two-table join, `ON a.f = b.f` | yes | usage `:3096-3103`, `JoinKind :629` [V] |
| CROSS JOIN | yes | usage `:3104` [V] |
| Join chains of three or more | INNER/LEFT/CROSS only; RIGHT/FULL in a chain refused | `:724`, usage `:3122-3123` [V] |
| Self-join, composite ON | yes | manual s12 [DOC] |
| Subqueries: scalar, `IN`, `NOT IN`, `EXISTS`, `NOT EXISTS` | yes, single-table outer scope only | `:1806-2012`, refusal `:3331-3336` [V] |
| Set ops `UNION [ALL]`, `INTERSECT`, `EXCEPT` | yes; INTERSECT binds tighter; operands may not carry ORDER BY/LIMIT | `:5064-5120` [V] |
| Ordering/limit on a set expression | **refused** | `:5074-5080` [V] |
| Table alias `t a` / `t AS a` | yes | `parse_table_ref :274-300` [V] |
| Schema/catalog/workspace-qualified names | **no** | manual s12 [DOC]; `parse_table_ref` accepts 1-3 words [V] |
| Quoted identifiers | **no**: identifiers are `[A-Za-z_][A-Za-z0-9_]*`; `'...'` and `"..."` are both string quoting to the scanner | `is_identifier :252-257`, `find_kw :76-100` [V] |
| Keywords | case-insensitive, word-bounded, ignored inside quotes and parentheses | `find_kw :76-100` [V] |
| Comments (`--`, `/* */`) | not handled | no handling found [I] |
| Without ORDER BY, row order | not a contract | manual s3 [DOC]; parallel path walks recno ranges `:3570-3573` [V] |

**Doc drift to note:** the user manual says `SUM(SALARY+1)` is refused
(`docs/manuals/user/sqlsel.md:293-294`) but the parser now accepts "one column or
expression" (`:1758`), consistent with AIF-169 item 4. Treat the manual line as
stale. [V both; which one the specs exercise: I]

### 3.2 Predicates and expressions

- Expressions compile through the house engine `dottalk::expr`
  (`compile_bool_predicate`, `compile_where`; `sqlsel_statement.cpp:19-21`,
  `:3667`). [V]
- Literals are xBase-flavoured: `.T.`/`.F.` logicals, `'text'` or `"text"`, dates
  through `CTOD()` (no `{^...}` literal) [I from manual examples and project notes].
- Three-valued logic: WHERE keeps only TRUE; NULL and outer-join absence evaluate
  UNKNOWN (`PredicateState :470`, usage `:3124-3126`). [V]
- `IS [NOT] NULL`, `CASE`, `COALESCE`, `NVL`, `IFNULL` exist (`projected_expression_type
  :2207-2237`). CASE/COALESCE/NVL/IFNULL are handled before the builtin catalog
  lookup, so they are not in `function_catalog.cpp` (`include/cli/expr/function_catalog.hpp:36`). [V]
- Builtin functions, from `src/cli/expr/function_catalog.cpp` [V]:
  `UPPER LOWER ALLTRIM LTRIM RTRIM PROPER PADL PADR PADC STUFF LEFT RIGHT SUBSTR
  LEN SOUNDEX AT ATC RAT LIKE STR VAL CONCAT ASC CHR CHRTRAN EMPTY FILE REPLICATE
  SPACE STRTRAN TRANSFORM DATE UDATE UTIME UNOW UDATETIME TODAY NOW DATETIME TIME
  SECONDS CTOD DTOC DTOS DAY MONTH YEAR DOW CDOW CMONTH DATEADD DATEDIFF GOMONTH
  ABS INT ROUND MIN MAX MOD SQRT LOG LOG10 EXP SIN COS TAN ASIN ACOS ATAN CEILING
  FLOOR BETWEEN RAND DELETED RECNO RECCOUNT ISNULL`.
  `SQLGetInfo` string/numeric/timedate function bitmasks should be generated from
  this catalog, not hand-listed. [REC] `FILE()` touches the filesystem and should be
  reviewed against the ODBC trust contract. [I]
- Date arithmetic: date-date = days, date+/-N = date; arithmetic on a blank date
  refuses (AIF-169 Q-D1, spec `SQLSEL_DATE_ARITH`). [DOC, project memory; not re-read]

### 3.3 DML and transaction control

```text
INSERT INTO <table> (<f>[,...]) VALUES (<v>[,...])[,(...)...]
UPDATE <table> [[AS] <a>] SET <f>=<expr>[,...] WHERE <predicate>
DELETE FROM <table> [[AS] <a>] WHERE <predicate>
BEGIN [TRANSACTION] | COMMIT | ROLLBACK        (BEGIN requires SET MODE SQL)
```

| Rule | Evidence |
| --- | --- |
| INSERT needs an explicit parenthesised field list; target is one unaliased table | `:4764-4777` [V] |
| Multi-row VALUES | `split_value_groups :4203`, loop `:4828` [V] |
| No `INSERT ... SELECT` | grammar `:4751-4811` [V absence] |
| UPDATE and DELETE **require** WHERE | `:4882-4900`, `:5005-5007` [V] |
| NULL literal or computed NULL stores NULL only in a field declared NULL; else refuses naming the field | `store_null_into :4515-4527`, `:4537-4556` [V] |
| INSERT omitting a nullable column stores NULL (R2); non-nullable omitted stays blank | `:4847-4857` [V] |
| Memo-field DML refused | `:4541-4543` [V] |
| C value wider than the field refused (no silent truncation) | `:4566-4570` [V] |
| Type validation and field constraints applied | `:4571-4580` [V] |
| Writing a declared PRIMARY key refused; keys minted at append | manual s11-12 [DOC] |
| DELETE is logical (`CHANGE_DELETE`), no purge | `:5049` [V] |

**Usage-text drift:** `print_statement_usage` still says "Stored NULL and
memo-field DML are refused" (`:3140-3141`) and mentions "TBJ2 WAL" (`:3137`),
while P3b made NULL DML legal (`:4513-4556`) and NULL-carrying logs are TBJ3
(project notes). The executor is right; the usage text is stale. [V the drift]

---

## 4. Result-set shape and type mapping

### 4.1 Row carrier [V `include/sqlsel/tuple_types.hpp`]

```cpp
struct TupleColumn { std::string name; int area_slot; std::string field;
                     char ftype = ' '; int flen = 0; int fdec = 0; bool nullable = false; }; // :42-56
enum class TupleCellKind : uint8_t { Present, ProducedAbsent, Null };                  // :70-85
inline constexpr bool is_null_cell(TupleCellKind k) { return k != TupleCellKind::Present; } // :88-90
struct TupleRow { std::vector<TupleColumn> columns; std::vector<std::string> values;
                  std::vector<TupleCellKind> cell_kinds;   // empty = all Present
                  std::vector<TupleFragment> fragments; };  // provenance: area_slot, recno, deleted
```

- **Every value is a string.** Typed meaning comes from `TupleColumn::ftype/flen/fdec`.
  The driver converts strings to C types in `SQLGetData`/`SQLBindCol`. [V]
- **Read `cell_kinds`, never the rendered text.** `render_tuple_cell` turns
  `Null` into `.NULL.` and `ProducedAbsent` into `<UNMATCHED>` (`:92-108`). Those
  are display tokens; a driver that went through rendering would return them as data. [V]
- **Both non-Present kinds are SQL NULL** (`SQL_NULL_DATA`). [V `:87-90`]
- **Blank is a value, not NULL** (R3). An empty string with kind `Present` is a
  DBF blank and must not be reported as NULL. The PDLC says the same: "never ...
  silently convert blanks to NULL" (`X64BASE_ODBC_PDLC_V1.md`, type contract). [V]
- `TupleColumn::nullable` is true only for a stored-NULL-capable source field.
  Outer-join sides and computed expressions can yield NULL in a non-nullable
  column, so report `SQL_NULLABLE_UNKNOWN` (or `SQL_NULLABLE`) for those, and
  `SQL_NO_NULLS` only for a plain stored column with `nullable == false` and no
  outer join. [I]
- `TupleRow::fragments[].recno` carries the source record number of committed
  rows; it is an identity only until PACK (PDLC: "RECNO64 is not a stable SQL key
  across compaction"). [V carrier; DOC caveat]
- SELECT reads committed table truth: `opts.overlay_table_buffer = false`
  (`sqlsel_statement.cpp:3688`), and the default-suite spec `SQLSEL_BUFFER_VIS`
  asserts it. [V, V-spec]
- Deleted rows are skipped unconditionally on the serial single-table scan
  (`if (area->isDeleted()) keep = false;`, `:4078`). This is not gated on
  `SET DELETED`. [V for that path; joins and parallel path: I]
- Cursor neutrality: SELECT saves and restores the current area and record
  pointers (`ScopedEngineArea` behind the `keep_current_area()` hook, `:3681`;
  usage `:3312`). [V]

### 4.2 Column metadata for computed columns [V]

- Expression columns get `ftype` from `projected_expression_type`
  (`:2192-2244`): `C`, `N`, `D`, `L`; unknown falls back to `C`.
- Computed `N` columns get `fdec = 6` (`:2613`); aggregates carry the source
  decimals, AVG differs (`:2853-2856`).
- **`flen` is never assigned anywhere in `sqlsel_statement.cpp`**, so computed
  columns report width 0. The driver must choose `SQLDescribeCol` column sizes
  for them (max observed length over the materialized rows, or a declared
  default). [V absence of assignment; consequence I]

### 4.3 Storage types per flavour [V `src/xbase/dbf_create.cpp:735-801`]

| Flavour | CREATE accepts |
| --- | --- |
| MSDOS / FOX26 | C N F D L M |
| VFP | C N F D L M I B Y T **V** |
| X64 | C N F D L M I B Y T |

**The VARCHAR gap:** x64 has no `V`. The comment at `:756-761` records it as an
open design question (VFP keeps varchar lengths in the hidden `_NullFlags`
column; whether x64 wants that is undecided). No AIF owns it. `Q` (Varbinary)
is in neither list. [V] Runtime-registered custom field types can also be
accepted at CREATE when registered for the flavour
(`src/cli/cmd_create.cpp:310-340`). [V]

### 4.4 Proposed ODBC mapping [REC, with evidence for the value format]

| DBF | Engine text format (what `values[i]` holds) | Proposed SQL type | Notes |
| --- | --- | --- | --- |
| C(n) | right-trimmed bytes (`getFieldAsString` = `rtrim_copy(raw)`, `include/xbase_field_getters.hpp:254-256`) [V] | `SQL_CHAR(n)`/`SQL_WCHAR(n)` | Code page of DBF bytes is not established; the W API needs a declared conversion [I]. Trailing spaces are lost; pad back for `SQL_CHAR` if required. |
| N(n,d) | ASCII decimal [I] | `SQL_DECIMAL(n,d)` / `SQL_NUMERIC` | Optionally `SQL_BIGINT` when d=0 and n<=18 (spike already proved >32-bit values). |
| F(n,d) | ASCII decimal [I] | `SQL_DOUBLE` or `SQL_DECIMAL(n,d)` | Pick one and declare it. |
| D | `YYYYMMDD`, blank = empty [I: classic DBF; the T codec documents the same canonical date form, `field_codec.cpp:280-281`] | `SQL_TYPE_DATE` | Blank date: section 10 decision. |
| L | `T`/`F`, blank possible [I] | `SQL_BIT` | Blank logical: section 10 decision. |
| M | resolved memo text (tuple builder resolves x64 memo object ids) [I] | `SQL_LONGVARCHAR`/`SQL_WLONGVARCHAR` | Needs `SQLGetData` chunking. DML refused. |
| I | int32 decimal text (`field_codec.cpp:204`) [V] | `SQL_INTEGER` | |
| B | double, fixed 10dp then trimmed (`fmt_double_canonical :106-116`) [V] | `SQL_DOUBLE` | Text round-trip loses bits beyond 10dp; consider reading binary for B. [I] |
| Y | int64/10^4 as 4dp decimal, trimmed (`fmt_scaled_1e4 :119-131`) [V] | `SQL_DECIMAL(19,4)` | |
| T | `YYYYMMDDHHMMSS`; all-zero = blank (`dt_decode :282-296`) [V] | `SQL_TYPE_TIMESTAMP` | **Milliseconds are stored but dropped by the decoder** (`:289`). [V] |
| V (VFP tables only) | text | `SQL_VARCHAR(n)` | Not creatable on x64. |
| custom registered | codec text | `SQL_VARCHAR` fallback | Needs a declared mapping per registered type. [I] |
| expression `L` (comparisons, `ISNULL`, `EMPTY`) | [I] | `SQL_BIT` | |

---

## 5. INSERT, buffering, commit

### 5.1 Autocommit vs explicit transaction [V]

- **Autocommit is the default.** A DML statement outside a transaction opens an
  implicit scope, enlists the table, stages, and commits at the end of the
  statement (`prepare_dml_table :4738-4749`, `finish_dml_statement :4720-4736`).
  This maps to `SQL_AUTOCOMMIT_ON`.
- **Explicit `BEGIN` requires `sql_mode()`** (`:5134-5138`), a process-global
  mode (`mode.hpp:23-25`). `SET MODE` away from SQL is refused while a SQL
  transaction is active (`src/cli/cmd_set.cpp:730`). Native `COMMIT`/`ROLLBACK`
  refuse during a SQL transaction (`cmd_commit.cpp:1325`, `:1476`;
  `cmd_rollback.cpp:178`). For `SQL_AUTOCOMMIT_OFF` the driver should call the
  scope functions through the new seam rather than toggling a global mode. [REC]
- Tables **enlist lazily**, per statement; each enlistment takes a
  **non-blocking table lock** (`try_lock_table`), turns on the table buffer in
  `RamJournal` persistence and opens the write-ahead journal
  (`enlist_sql_transaction :4326-4395`).
- A table that already has buffered changes from outside the SQL transaction
  refuses enlistment (`:4354-4357`).
- **Multi-table transactions commit as one decision** through
  `cli::commit::commit_group` (`:4404-4425`). One-table transactions take the
  same path. A crash before the decision row leaves none applied (usage `:3137-3141`).
- Capacity: a transaction refuses beyond `TableBuffer::kMaxChanges` per table
  (`:4615-4617`; constant `include/cli/table_state.hpp:65`, set from the build
  vector). The driver should surface it as a distinct diagnostic. [V]

### 5.2 Commit verdict [V]

`commit_sql_transaction` reads `GroupCommitResult::committed`
(`:4424-4451`; struct `include/cli/table_buffer.hpp:110-119`):

| Outcome | Meaning | Proposed ODBC [REC] |
| --- | --- | --- |
| `committed == false` | no decision row; **transaction stays open**; the message tells the user to retry or end with SQL COMMIT/ROLLBACK (`:4438-4450`) | `SQL_ERROR`; the connection is still in the transaction |
| `committed == true`, `error` empty | done; state released (`:4483`) | `SQL_SUCCESS` |
| `committed == true`, `error` non-empty | decided, but a member's apply did not finish; the next `USE` replays it (`:4453-4461`) | `SQL_SUCCESS_WITH_INFO`; do **not** report failure (the transaction happened) |

Autocommit uses the same function; on failure it prints `<VERB> commit failed`
(`:4729-4731`) and `finish_dml_statement` does not release the scope. Reading
the lines together: `commit_sql_transaction` returns false without calling
`release_sql_transaction` (`:4438-4450`), so `state.active` stays true with
`explicit_scope == false`; the next DML then sees an active transaction in
`prepare_dml_table` (`:4742`) and **stages instead of autocommitting**. That is
the same trap the comment at `:4441-4443` describes for a native COMMIT. [I:
not run; write a failing-commit test before the driver relies on autocommit
recovery, and route the result to the SQLsel lane, not this one]

**Resolution (AIF-177, 2026-12-02, owner option A).** Confirmed by Codex's red
test (`tools/odbc/check_autocommit_failure.py` exit 1), then fixed in
`sqlsel_statement.cpp`:

- `SqlTransactionState::held_after_failed_autocommit` is SET by
  `finish_dml_statement` where the refused commit is known -- recorded, not
  inferred from `active && !explicit_scope`.
- While it is set, `prepare_dml_table` refuses every INSERT/UPDATE/DELETE
  (`SQLSEL: <VERB> refused -- an earlier autocommit failed and its transaction
  is still held open; ...`) and `BEGIN` refuses with the same reason.
- Held work is never discarded or retried automatically. SQL `COMMIT` retries
  it, SQL `ROLLBACK` discards it; `release_sql_transaction` clears the flag
  with the rest of the state.
- The commit-failure text no longer says "retry the statement" (that would now
  be refused) and no longer describes native COMMIT as applying the buffer
  (AIF-159 s3/s7.6 made it refuse).

Driver consequence [REC]: the refusal is `SQL_ERROR`, suggested SQLSTATE
`25000` (invalid transaction state), and the connection is still inside the
held transaction until `SQLEndTran`. Measured: grader exit 0, TRIGGERVETO arm
PASS (T1 retry committed, T2 journal cleared, T3 scope released).

### 5.3 The two known findings, current state [V]

1. **"COMMIT success inferred from an empty buffer"**
   (knowledge file `FINDING_SQLSEL_INFERS_COMMIT_SUCCESS_FROM_AN_EMPTY_BUFFER.md`):
   **fixed.** The proxy is gone; the code reads the verdict (`:4427-4437`, AIF-159).
2. **"A buffered SQL INSERT eats any record appended before its COMMIT"**
   (`FINDING_A_BUFFERED_SQL_INSERT_EATS_ANY_RECORD_APPENDED_BEFORE_ITS_COMMIT.md`):
   **fixed by owner ruling 2026-09-19 (OI-043 option A).** A staged insert's recno
   is a buffer key from `next_insert_key` (`include/cli/table_state.hpp:340-356`,
   `src/cli/table_state.cpp:1284-1296`), and COMMIT always appends and mints the
   record number then (`src/cli/cmd_commit.cpp:363-418`).

**Driver consequence:** inside a manual-commit transaction there is no final row
identity for an inserted row. Do not return the staged key as a bookmark, rowid
or "last insert id"; identities exist only after COMMIT. Gaps are possible. [V premise; I consequence]

### 5.4 Read-your-own-writes is asymmetric [V lines; I consequence]

- DML sources fold the transaction's own staged changes into what they read
  (`materialize_dml_source :4660-4718`), so an UPDATE after an INSERT in the
  same transaction sees the new row.
- SELECT does not: it reads committed truth (`:3492`). A SELECT issued inside an
  open SQL transaction will not show that transaction's own staged inserts,
  updates or deletes. Standard SQL clients expect to see their own writes. This
  needs a ruling before ODBC-03 (section 10).

### 5.5 The journal owner lock: a new refusal at enlistment (AIF-178) [V lines; I consequences]

Committed by Derald in `0a85d4046` (2026-12-03 08:57 PT), "AIF-178 WAL stage
0". Closeout: `docs/maintenance/X64BASE_WAL_S0_AIF178_CLOSEOUT_V1.md`, which
names this caller under "Caller to know about".

What changed underneath SQLsel:

- A transaction's `<table>.dbf.tbj` now has an owner lock
  `<table>.dbf.tbj.lock` (same atomic-create sidecar and AIF-116 stale rule as
  table locks; `xbase::locks::try_lock_path`, `include/xbase_locks.hpp:118`).
  The name is deliberately outside the `<table>.dbf.lock.` namespace, so it
  does not collide with the D6 reader sidecars.
- `journal_note_buffer_on` (`src/cli/table_state.cpp:668`) now returns `false`
  in three refusal cases, each printed to `std::cout` by `journal_refuse_open`
  (`:655`) as `TABLE BUFFER: journal NOT opened -- <path>` plus a reason:

  | Case | Line | Meaning | Retry helps? |
  | --- | --- | --- | --- |
  | R1 same process, other area | `:702` | another work area **of this process** has an open transaction journaled in the same file | yes, after that transaction ends |
  | R2 foreign owner | `:713` | another live session holds `<log>.lock` | yes, after that session ends its transaction |
  | R3 kept committed log | `:729` | the log on disk holds a `C` or `P` marker that has not been recovered | **no**: someone must close and `USE` the table to replay it |
  | (R4) I/O | the `fopen`/header `fwrite` failures after the checks | the log cannot be created or written; returns `false` with **no** printed reason | no |

- A refusal is sticky for the transaction (`open_refused`):
  `journal_note_change` (`:785`), `journal_begin_commit` (`:840`) and
  `journal_begin_prepare` (`:897`) all return `false` until the state is cleared.

What SQLsel does with it today (working tree, ODBC-008 applied; `HEAD` line in
brackets): `enlist_sql_transaction` (`src/cli/sqlsel_statement.cpp:4456`)
checks the return at `:4515` [`HEAD` `:4469`; the closeout's "around :4381" is
an older anchor; at `13cde100c` the function is `:4924` and the check is
`:5000-5008`], sets the generic error `could not open the table-buffer
write-ahead journal`, and calls `release_sql_transaction(true)`. So the CLI is
safe (the cause is printed above the SQLSEL line, the whole transaction dies,
and nothing is applied without a log). Over ODBC it is not good enough:

- the cause goes to stdout, which the driver never sees (PDLC: no stdout parsing);
- the generic text cannot be mapped to a SQLSTATE, and R1/R2 (retryable) must
  not look the same as R3/R4 (not retryable).

This code is inside `#ifndef SQLSEL_CORE_ONLY` (`:4243`-`:5221`), so the
ODBC-008 read-only `sqlsel_native` library does not compile it. **It becomes
the driver's problem the first time ODBC carries INSERT/UPDATE/DELETE or a
manual-commit transaction**, not before. [V the guard; I the timing]

Required before ODBC DML [REC]:

1. Give the refusal a category. Smallest change: an optional out-parameter on
   `journal_note_buffer_on` (for example `JournalOpenRefusal* why`, an enum
   `{None, SameProcessArea, ForeignOwner, UnrecoveredCommit, Io}` plus the
   reason text). Default `nullptr`, so every existing caller and the 102-marker
   `test_journal_version_gate` stay unchanged. `table_state.cpp` is the AIF-178
   lane's file: keep the edit to the signature and the four return sites, state
   it in the closeout's Good Neighbor block, and run
   `test_journal_version_gate` after it.
2. In `enlist_sql_transaction`, put the category and text into `error` (and,
   through the seam, a `Diagnostic` with a SQLSTATE hint) instead of the
   generic sentence. Keep the existing CLI wording on the SQLSEL line if any
   spec grades it (section 6, last row); add the cause rather than replacing it.
3. Map it (section 6): R1 and R2 -> `40001` (contention, retryable, per D2);
   R3 -> `HY000` with the reason text and no retry advice, because a retry
   will be refused again until recovery runs; R4 -> `HY000`.
4. Add a driver test for R2 (second process holds `<table>.dbf.tbj.lock`,
   expect `40001` and no table bytes changed) and one for R3 (a log with a `C`
   marker left on disk, expect the non-retryable error).

Note on two connections in one process: table locks are re-entrant for the
same process owner, so enlistment treats them as borrowed (section 7). R1 is
now the first check that stops two connections in one process from buffering
the same table at once. That is protective, but its text says "of this
session" while over ODBC it means "another connection in this process". [I,
from `area_writing_log` scanning the process-global `state_store()`]

---

## 6. Error reporting

| Fact | Evidence |
| --- | --- |
| All refusals/errors are `std::cout` lines beginning `SQLSEL: ` | throughout; e.g. `:3254`, `:3370-3373`, `:4815` [V] |
| Return value `true` = handled (success or refusal); `false` = not statement-shaped | `:5064-5186`, `:3157-3163` [V] |
| A malformed SELECT also prints the full usage block | `:3160-3161`, `:3167-3168` [V] |
| No `try/catch` in the public entry points; exceptions propagate to the caller | `:5064-5186` [V absence] |
| Commit failure strings are composed text (cause + "the transaction is still open ...") | `:4444-4449` [V] |
| Some regression arms grade exact message text, so wording changes break specs | comments `:213-214`, `:4467-4477` [V] |

Proposed SQLSTATE mapping [REC]. Producing these needs error *categories* from
the seam, not message parsing (the PDLC requires "no stdout parsing"):

| Category (from source) | SQLSTATE |
| --- | --- |
| parse / grammar refusal | `42000` |
| table not open / unknown table | `42S02` |
| unknown column | `42S22` |
| ambiguous column | `42000` (or `42S22`) |
| NULL into NOT NULL field (`store_null_into`) | `23000` |
| value too wide (`:4566`) | `22001` |
| type validation / constraint failure (`:4571-4580`) | `22018` / `23000` |
| table lock refused (`:4363-4365`) | `40001` (owner ruling D2) |
| journal refused: other connection/area in this process, or another live session owns `<table>.dbf.tbj.lock` (5.5, R1/R2) | `40001` (retryable, as D2) |
| journal refused: an unrecovered committed log is on disk (5.5, R3) | `HY000`, not retryable until the table is reopened |
| journal could not be created or written (5.5, R4) | `HY000` |
| buffer capacity (`:4615`) | `HY000` with a specific message, or `54000` |
| commit not decided | `40000`-class, transaction still open (not `40003`) |
| committed with apply warning | `01000` with `SQL_SUCCESS_WITH_INFO` |
| feature refused by design (RIGHT/FULL in chain, memo DML, joined-scope subquery, UPDATE/DELETE without WHERE) | `0A000` |

Informational lines (DISTINCT reduction, LIMIT more rows, access path) map to
`SQL_SUCCESS_WITH_INFO` records or a trace, never to errors. [REC]

---

## 7. Process-global state (the isolation blockers)

Each premise is verified; the multi-connection consequence is inferred.

| State | Where | Why it matters |
| --- | --- | --- |
| Shell engine | `extern "C" shell_engine()` `:69`; used by `resolve_sqlsel_area :265-272` | Table names resolve through one global engine's current area/workspace |
| Workspace scoping | `engine->area(current).wsHandle()` `:270`; `cli::find_open_area_in_workspace_ci` `src/cli/workarea_util.cpp:171` | A per-connection workspace is a plausible isolation unit [I] |
| SQL transaction | `static SqlTransactionState state;` `:4154-4157` | One transaction per process |
| Session language mode | `include/sqlsel/mode.hpp:23-25` | `BEGIN` depends on it |
| Table buffer state | `state_store()[area0]` `src/cli/table_state.cpp:1272-1275`, keyed by work-area slot | Buffers belong to slots, not connections |
| Lock owner | `const Owner& current_owner();` "singleton per process", `include/xbase_locks.hpp:47-48` | Enlistment treats a lock held by the same owner as **borrowed** (`:4359-4366`): two connections in one process would not refuse each other [I]. Matches the PDLC warning "a process ID is not a connection ID". |
| Parallel workers | `cli::Settings::parallelWorkers()` `:3576` | Process setting; workers open private DbAreas and print nothing (`:3550-3568`) |
| Output | `std::cout` throughout | Diagnostics must move to a sink |

Already recorded by Codex (`X64BASE_ODBC_SESSION_SPIKE_V1.md`, "Reproducible
evidence"); those line citations still hold at this baseline (`:69`, `:266`,
`:480-496`, `:4126-4157`). [V]

---

## 8. Not in SQLsel (the driver must supply or refuse)

| Need | State | Mark |
| --- | --- | --- |
| Parameter markers `?` / `SQLBindParameter` | absent; PDLC forbids literal concatenation | [V absence] |
| Prepared statements (`SQLPrepare` reuse) | none; every call re-parses text | [I] |
| Catalog functions (`SQLTables`, `SQLColumns`, `SQLStatistics`, `SQLPrimaryKeys`) | not in SQLsel; derive from the engine's open areas/`DbArea::fields()` and the data dictionary | [I] |
| Opening tables | SQLsel never opens a table; the caller must `USE` it into the workspace first | `:3370-3373` [V] |
| `OFFSET`, `TOP`, `INSERT ... SELECT`, DDL | absent | [V absence] |
| Streaming / server-side cursor | results are fully materialized (pass 1 collects matches, pass 2 projects) | `:3494-3499` [V] |
| ODBC escape sequences `{d ...}`, `{fn ...}`, `{oj ...}` | absent; translate in the driver or refuse | [I] |
| Unicode | strings are bytes; no encoding layer in SQLsel | [I] |

---

## 9. Regression net to keep green

Registered SQLSEL specs (`src/cli/cmd_regression.cpp`) [V]: `SQLSEL_ADVANCED_JOIN
SQLSEL_AGGREGATES SQLSEL_BUFFER_VIS SQLSEL_CASCADE SQLSEL_DATE_ARITH SQLSEL_DML
SQLSEL_DML_NULL SQLSEL_INNER_JOIN SQLSEL_JOIN_EDGES SQLSEL_JOIN_FAMILY
SQLSEL_LEFT_JOIN SQLSEL_NULL_CASE SQLSEL_PARALLEL SQLSEL_SELECT_V1 SQLSEL_SET_OPS
SQLSEL_STORED_NULL SQLSEL_SUBQUERIES SQLSEL_WORKSPACE`. Scripts are in
`dottalkpp/data/scripts/sqlsel_*_regression.dts`. Several compare row sets against
SQLite in-run (`validate_sqlsel_oracle_rows` in `cmd_regression.cpp`) [DOC]; those
pairs are a ready oracle for an ODBC-vs-native comparison test. [REC]

When the seam changes, the CLI transcript must stay byte-compatible where specs
grade exact text (section 6).

---

## 10. Owner rulings (Derald, decision cards, 2026-12-01 PT)

All five were decided by the owner on decision cards in the project thread. Each
took the recommended option. These are binding on the driver design.

| # | Question | Ruling |
| --- | --- | --- |
| D1 | Blank date / blank logical over ODBC (ODBC has no "blank"; R3 says blank is not NULL) | **Error on fetch by default.** A connection attribute lets a client opt in to receiving the blank as NULL with an info diagnostic. No sentinel values. |
| D2 | SQLSTATE for a refused table lock (locks never wait, `:4130-4150`) | **`40001`** serialization failure, retryable. |
| D3 | SELECT inside an open SQL transaction does not see that transaction's staged rows (5.4) | **Yes, it must see them.** Inside an open SQL transaction SELECT overlays the connection's own staged changes (reuse the fold in `materialize_dml_source`). Outside a transaction SELECT keeps reading committed truth. This is a SQLsel engine change; route it through the AIF-074 lane and keep `SQLSEL_BUFFER_VIS` green for the non-transaction case. |
| D4 | UPDATE/DELETE without WHERE (some clients issue them) | **Keep refusing**, reported as `0A000`. Same rule as the CLI. |
| D5 | x64 VARCHAR gap | **Report x64 C columns as `SQL_CHAR`.** Do not advertise `SQL_VARCHAR` storage for x64. The x64 V design question stays open and the driver does not depend on it. |

Where the SQLSTATE table in section 6 says "section 10 decision", read D2.

**D6 (decision card, 2026-12-02 PT): shared lock files for JOIN reads.** JOIN
currently takes the exclusive table lock (`JoinReadTransaction`,
`sqlsel_statement.cpp` near `:395` and `:645`), and `try_lock_table` refuses
every read-only area (`src/xbase/xbase_locks.cpp:489`), so every ODBC JOIN
fails. Ruling: add a shared reader lock file kind (for example
`TABLE.dbf.lock.r<owner>`, exclusive-create per owner). Readers coexist;
writers are refused while a foreign reader lock exists, checked at the existing
choke points (`try_lock_table`, `table_lock_allows_owner`); readers are
refused while a foreign table or record lock exists, reported as `40001` per
D2. A read-only connection MAY create lock sidecar files; it still never writes
table bytes. If the data folder cannot hold the reader file, report a
non-retryable error, not `40001`. JOIN moves from the exclusive to the shared
lock in both CLI and ODBC. Single-table SELECT stays unlocked for now. Keep pid
stale-lock reclamation and make `LOCK WHO` show readers. Options considered and
rejected: OS byte-range locks, an optimistic commit counter, keeping JOIN
refused; MVCC snapshots parked as too costly for in-place DBF storage.

**D6 status (2026-12-03):** implemented in ODBC-007 (`ac02c2804`):
`try_lock_read` and `reader_lock_holders` in `include/xbase_locks.hpp:98-101`,
called by the join readers in `sqlsel_statement.cpp` (`:476`, `:727` in the
working tree). [V the calls exist; behaviour per Codex's closeout, not re-run here]

**D7 (owner ruling, project thread, 2026-12-03 PT): memo and binary columns
over ODBC use the traditional mapping.** Derald: x64's memo "is definitely
different from standard memos, but for the purpose of odbc we can set them to
work traditionally". Ruling:

- **Text memo (M) -> `SQL_WLONGVARCHAR`** (or `SQL_LONGVARCHAR` where a narrow
  type is reported). It is read in chunks with repeated `SQLGetData` calls on
  the same column: each partial chunk returns `SQL_SUCCESS_WITH_INFO` with
  `01004` and the remaining length in the indicator (or `SQL_NO_TOTAL` when the
  length is not known up front); the last chunk returns `SQL_SUCCESS`; a further
  call returns `SQL_NO_DATA`. This is the same chunk contract the CHAR path
  already honours (connection test, `01004` on `LABEL`).
- **Binary memo and General fields -> `SQL_LONGVARBINARY`**, same chunked
  `SQLGetData` contract with `SQL_C_BINARY`.
- **x64's native memo model stays behind the driver.** The sidecar format,
  memo pointers and any x64-specific memo semantics are resolved inside the
  session; clients see only the traditional long-data types above. No x64 memo
  concept is exposed through ODBC metadata.
- **A memo column must not block its table when it is not selected.** Today any
  undecodable column refuses the whole table with `0A000`
  (`Field needs a lossless session-owned ODBC decoder`), even when the query
  does not name it. The refusal, while a type still has no decoder, belongs to
  the selected columns only.
- Read-only rules are unchanged: reading a memo never writes the memo sidecar
  or the table, and the harness's byte-identical guard covers the `.dtx` file.

Acceptance: the inspection harness probes `type.memo` and
`type.memo-not-selected` (`tools/odbc_inspect/probes.psd1`, section 12.4) turn
from KNOWN-GAP to GAP-CLOSED; then delete their `Known = 'gap'` lines so they
guard the ruling. Add a long-memo probe (text larger than one `SQLGetData`
buffer, expecting `01004` then `SQL_NO_DATA`) with the decoder. The harness
fixture generator does not yet confirm that it writes memo text (no `.dtx`
appeared beside `t_memo.dbf` at the baseline); fix the fixture when the decoder
lands, so the probe reads real memo content.

---

## 11. Re-anchor commands

```powershell
Push-Location D:/code/ccode
try {
  rg -n 'struct QueryResult|bool execute_select_term|void emit_query_result' src/cli/sqlsel_statement.cpp
  rg -n 'bool try_execute_statement|bool try_execute_select|sql_transaction_state\(\) \{' src/cli/sqlsel_statement.cpp
  rg -n 'overlay_table_buffer|isDeleted\(\)|result\.committed|next_insert_key' src/cli/sqlsel_statement.cpp
  rg -n 'enum class TupleCellKind|struct TupleColumn|render_tuple_cell' include/sqlsel/tuple_types.hpp
  rg -n 'bool supports_type_now' -A 66 src/xbase/dbf_create.cpp
  rg -n 'dt_decode|fmt_scaled_1e4|fmt_double_canonical' src/xbase/field_codec.cpp
  rg -n 'current_owner' include/xbase_locks.hpp
  rg -n 'OFFSET|"TOP"|\?' src/cli/sqlsel_statement.cpp   # expect no parameter/OFFSET/TOP handling
} finally { Pop-Location }
```

## 12. Status and next slice (2026-12-03 PT)

### 12.1 Where things stand [V git log / git status on Grimwood, 2026-12-03 ~11:55 PT]

| Item | State |
| --- | --- |
| ODBC-006 carriers + autocommit red test | committed `255a04c23` |
| ODBC-007 contexts, diagnostics, shared reader locks (D6) | committed `ac02c2804` |
| Autocommit continuation fix (5.2) | committed `0f35465a7` |
| AIF-178 WAL stage 0 (journal owner lock, 5.5) | committed `0a85d4046` (Derald) |
| **ODBC-008** standalone `sqlsel_native` + read-only execute/fetch | **built and green, NOT committed** |

ODBC-008 in the working tree: `bindings/odbc/CMakeLists.txt`,
`bindings/odbc/include/session.hpp`, `bindings/odbc/src/{driver.cpp,driver.def,session.cpp}`,
`bindings/odbc/tests/connection_test.cpp`, new `bindings/odbc/tests/{fixture.hpp,sqlsel_test.cpp}`,
`src/cli/sqlsel_statement.cpp` (every hunk is the `SQLSEL_CORE_ONLY` split),
`src/cli/tuple_builder.cpp`, `src/cli/expr/eval.cpp`, `src/cli/expr/fn_string.cpp`, `src/cli/expr_tuple_glue.hpp`
(the same split: fixed case policy, `FILE()` excluded, ambiguity throws),
`docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md` (the ODBC-008 preflight
section). The uncommitted diff in `docs/maintenance/X64BASE_ODBC_SQL_INTEGRATION_V1.md`
is NOT ODBC-008: it is member.ai.claude.cowork's 2026-12-01 co-worker note and
goes with this hand-off's commit. Last ODBC ctest:
`build-odbc-spike`, 2026-12-02 15:48 PT, `odbc_standalone_sqlsel` PASS
("standalone SQLsel roots, NULLs, JOIN, aggregate, errors and immutable files"),
and the 18 SQLSEL specs PASS on the ODBC-008 CLI build
(`build-odbc-spike/008-sqlsel-suite.txt`, 2026-12-02 15:49 PT).
The main build's 39/39 curated suite and 102/102 journal gate (2026-12-02
~17:27 PT, during AIF-178) ran with the ODBC-008 `sqlsel_statement.cpp` edits
already in the tree. [I from timestamps; the curated suite does not exercise
the ODBC targets]

**Do not stage these with ODBC-008; they belong to other sessions:**
root `CMakeLists.txt` (AIF-176 `bbs_exchange_guard_smoke`),
`src/tests/CMakeLists.txt` (workspace persistence grader), and every other
modified file outside the list above.

Codex's own daily tracker, board.worklog post 2026-12-03 05:57 PT: "ODBC
context proof/fix landed locally; WAL gate 102/102. Next: full CTest, ODBC
fetch, E8." No report was posted for 2026-12-02.

### 12.2 Readiness

Codex is **ready to resume**. Nothing is waiting on an owner ruling for the
read-only path: D1-D6 are decided, the autocommit defect is fixed, and AIF-178
does not touch the code `sqlsel_native` compiles. Two housekeeping steps come
first, then the slice.

### 12.3 Ordered next steps for Codex

1. **Commit ODBC-008** with only the files in 12.1. Message suggestion:
   `Standalone SQLsel core and read-only ODBC execute/fetch (ODBC-008)`.
2. **Rebuild `build-odbc-spike` on top of `0a85d4046`** and re-run its three
   tests. That build predates AIF-178, and the `xbase` library it links gained
   `try_lock_path` and changed `dbf_file.cpp`. Then the full ctest that both the
   AIF-178 closeout ("full ctest after the final test-only edit was not rerun")
   and the tracker list as next.
3. **ODBC-009, read-only completeness** (no new rulings needed):
   `SQL_SUCCESS_WITH_INFO` for informational lines (2.2, 6); wider types
   beyond char/integer per 4.4 with D1 blank handling and D5 `SQL_CHAR`;
   `SQLPrepare`/`SQLExecute` as re-parse (8); catalog calls (`SQLTables`,
   `SQLColumns`, then `SQLStatistics`/`SQLPrimaryKeys`) for Excel and Access.
4. **Before any ODBC DML or `SQL_AUTOCOMMIT_OFF`:** the 5.5 work (refusal
   category, SQLSTATE mapping, two tests), plus D3 (SELECT sees its own
   transaction's staged rows) and the held-autocommit `25000` mapping (5.2).
   Raise it as its own ODBC step; it touches the AIF-178 lane's
   `table_state.cpp`, so say so in the Good Neighbor block.
5. **Later lane, after ODBC-009: cross-database networked queries** (owner
   approved, project thread 2026-12-03 PT). Goal: other database engines and
   heterogeneous clients query x64base through this driver, for example a SQL
   Server linked server (`OPENQUERY` / four-part names over MSDASQL), or a
   reporting or ETL tool joining x64base tables with its own. Prerequisites,
   each already a harness probe (12.4, 12.5):
   - `SQLColAttribute(W)` (`dotnet.read-values`): .NET System.Data.Odbc, and
     the OLE DB bridge such hosts use, call it for every column's name and type;
     without it a client connects and executes but cannot read a value.
   - `?` parameter markers with `SQLBindParameter` (`prepare.parameter-marker`):
     linked servers and ORMs send parameterized SQL rather than literals.
   - `SQLTables` / `SQLColumns` (`catalog.tables`, `catalog.columns`): a remote
     host discovers tables and columns through the catalog before it queries.
   Then test against a real host (a SQL Server linked server, or an OLE DB
   consumer) and add its findings as probes. Network reach itself is the client
   host reading a shared data folder, so AIF-178 F-4 (lock-stale rule across
   hosts on network shares) becomes a prerequisite once the client and the data
   are on different machines.

**Owner's priority view (Derald, 2026-12-03 PT, after the first harness run):**
the remaining type conversions (12.5: date and logical as text, double) are
"easy stuff"; `SQLTables` / `SQLColumns` "should be a slam dunk" without the
tuple system, because they describe the files and DBF headers under the data
root rather than evaluating a query; the cross-database lane in step 5 is
wanted.

**Work split (owner approved, project thread 2026-12-03 ~15:00 PT).** Two
agents, disjoint probe sets, so each step is judged by the harness (12.4):

| Owner | Scope | Acceptance (harness probes) |
| --- | --- | --- |
| Codex (member.ai.codex) | Finish ODBC-009 and commit it. Then the remaining type conversions: date and logical as text (ODBC `yyyy-mm-dd`, `1`/`0`) and B double; memo columns per D7, including an unselected memo no longer blocking its table. | `type.date-as-text`, `type.logical-as-text`, `type.double`, `type.memo`, `type.memo-not-selected`, plus a new long-memo probe |
| Claude (member.ai.claude) | `SQLColAttribute(W)`; `SQLTables`, `SQLColumns`, `SQLPrimaryKeys` (metadata only; no tuple system) | `dotnet.read-values`, `catalog.tables`, `catalog.columns`, plus a new primary-key probe |
| Claude (member.ai.claude), assigned by Derald 2026-12-03 ~19:00 PT | `?` parameter markers with `SQLBindParameter` (ODBC-012, done: 12.8) | `prepare.parameter-marker`, plus the `params.*` probes and `dotnet.parameter` |

Ordering rule: **Claude's part starts only after ODBC-009 is committed.** The
uncommitted ODBC-009 tree (`driver.cpp`, `session.cpp`, `session.hpp`) contains
half-written catalog code and over-advertises the catalog functions in
`SQLGetFunctions`; Claude builds on the committed state and does not edit an
uncommitted Codex hunk. Codex: when committing ODBC-009, either finish the
catalog code or remove it, and say which in the closeout, so the catalog work
starts from a clean base. Each side commits only its own hunks, re-runs the
harness, and commits the report with its step. Both sides touch `driver.cpp`
and `driver.def`; whoever commits second rebases onto the first and re-runs the
harness.

Still open and not blocking the read-only slice: `?` parameter markers (8);
per-connection isolation of process-global state (7); the x64 V design (D5);
lock-stale rule across hosts on network shares (AIF-178 F-4), which matters for
ODBC clients reading a shared data folder.

### 12.4 Inspect each ODBC step with the harness [V run on Grimwood, 2026-12-03 14:21 PT]

`tools/odbc_inspect/` (member.ai.claude, 2026-12-03) is a repeatable inspection of
the driver through the Windows Driver Manager. It builds `bindings/odbc` **as it
stands, without editing it** into `build-odbc-inspect`, runs this suite's ctest,
generates its own fixtures, runs a probe matrix (`probes.psd1`) and writes a dated
report to `tools/odbc_inspect/reports/` that is compared with the previous report.
Full description: `tools/odbc_inspect/README.md`.

**After each ODBC-0xx step, before its commit**, run:

```powershell
cd D:\code\ccode
& 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\odbc_inspect\Invoke-OdbcInspection.ps1 -Label 'ODBC-0xx'
```

and commit the new report with the step. Exit 0 is the gate. A probe whose
verdict turns GAP-CLOSED is a gap the step closed: delete its `Known = 'gap'` line
in `probes.psd1` so it becomes a regression guard. A new capability gets a new
probe stating correct ODBC behaviour. The default `pwsh` on Grimwood is 32-bit
and cannot load the x64 driver; the script relaunches itself in 64-bit
PowerShell 7.

Baseline `ODBC_INSPECTION_20261203-142130` (committed ODBC-008 plus the
uncommitted ODBC-009 tree): gate PASS, 34 PASS, 9 KNOWN-GAP, 0 FAIL. The gaps
are recorded in the report and in 12.5 below, so ODBC-009's remaining work
can be read off it.

### 12.5 Known gaps at the baseline [V same run]

| Probe | Gap |
| --- | --- |
| `dotnet.read-values` | .NET System.Data.Odbc connects and executes, but every read fails IM001: `SQLColAttribute(W)` is not exported. Likely the same for Excel/Access [I, not tested]. |
| `catalog.tables`, `catalog.columns` | IM001: not exported. `SQLGetFunctions` through the Driver Manager reports them FALSE, so the over-advertisement in `driver.cpp` does not reach clients [V]. |
| `prepare.parameter-marker` | `?` refused with HYC00; `SQLBindParameter` not exported. |
| `type.double`, `type.memo` | B and M fields refused with 0A000. Memo target mapping: D7 (section 10). |
| `type.memo-not-selected` | A table with ANY undecodable column is refused whole, even when that column is not selected. Ruled against by D7 (section 10). |
| `type.date-as-text`, `type.logical-as-text` | Character conversion returns `20240229` and `T`/`F`; ODBC specifies `2024-02-29` and `1`/`0`. The typed C conversions (`SQL_C_TYPE_DATE`, `SQL_C_BIT`) are correct. |

Integer (I), currency (Y) and float (F) were measured PASS for the first time
in this run.

### 12.6 Housekeeping: the commit gate flags the ODBC-007 fixture [V gate output 2026-12-03 PT; source read]

Every commit's gate output reports `src/cli/sqlsel_context_regression.cpp:39-42`
as NEW direct writes: `appendBlank()` (`tools/staging/check_append_callers.py`)
and `set()` / `setFieldNull()` (`tools/staging/check_field_write_callers.py`).
This is ODBC-007's `REGRESSION SQLCONTEXT` fixture. `fixture()` (`:32`) creates
its own throwaway DBFs under `fs::temp_directory_path()/sqlcontext_*` (`:61`,
`:68`) and fills them below the funnel on purpose: it seeds the standalone
read-only SQLsel path with no shell work area. The warning is noise, but it
repeats on every commit and hides real NEW lines.

Fix (Codex, next ODBC commit) [REC]: add the file to `EXEMPT_FILES` in BOTH
gate scripts, with a reason comment in the style of the existing entries.
For example: "REGRESSION SQLCONTEXT fixture: builds and fills its own
temp-directory tables before the read-only SQLsel context runs; no user table
is ever written." Do not add the lines to `field_write_callers_baseline.txt`;
both gates say a deliberate below-the-funnel writer goes in `EXEMPT_FILES`.
Routing through `xbase::cli::replaceFieldStored` / `replaceFieldNull` is the
alternative, but it needs a CLI work area the standalone fixture deliberately
lacks, so exemption is the better fit. Verify by running the two scripts:
the NEW block for this file should be gone and nothing else should change.

### 12.7 ODBC-011: column attributes and catalog functions (Claude's half of the split) [V harness run ODBC_INSPECTION_20261203-182757, Grimwood, 2026-12-03 18:27 PT]

Built on committed ODBC-010 (`17927ba93`); no Codex hunk was edited.

- `SQLColAttributeW`: the ODBC 3 `SQL_DESC_*` fields and the ODBC 2
  `SQL_COLUMN_*` ids the Driver Manager forwards. One helper, `facts()` in
  `driver.cpp`, now describes a column for `SQLDescribeColW`,
  `SQLColAttributeW` and `SQLColumnsW`, so the three cannot disagree.
- `SQLTablesW`, `SQLColumnsW`, `SQLPrimaryKeysW`: catalog result sets are
  synthesized into the statement's existing `QueryResult`, so `SQLFetch`,
  `SQLGetData`, `SQLBindCol` and `SQLDescribeColW` serve them unchanged. The tuple
  system is not involved. Facts come from `Session::list_tables()` (simple-named
  `*.dbf` directly under the data root) and `Session::describe_table()` (DBF
  header only, ReadOnly, no rows decoded, no type refusal).
- Patterns: `%` and `_` with a backslash escape, case-insensitive;
  `SQL_SEARCH_PATTERN_ESCAPE` reports `\`. The driver has no catalogs or
  schemas: `TABLE_CAT` and `TABLE_SCHEM` are NULL, and a catalog or schema
  argument other than empty or `%` matches nothing. `SQLPrimaryKeys` takes an
  exact (not pattern) table name.
- Primary key: the durable x64 PRIMARY designation (`primaryFieldIndex()`,
  AIF-156). `KEY_SEQ` is always 1; `PK_NAME` is NULL.
- Memo (D7): `SQLColumns` describes an `M` field as `SQL_LONGVARCHAR` (-1),
  `TYPE_NAME` `MEMO`, size 2147483647, even though SELECT does not read memos
  yet. Codex's memo step should keep that mapping or change both together.
  A field type outside `CNFDLIYBM` reports `SQL_UNKNOWN_TYPE` with `TYPE_NAME`
  `X64_<code>`.
- Nullability matches `SQLDescribeColW`: a nullable field is `SQL_NULLABLE`
  and `IS_NULLABLE` `YES`; any other field is `SQL_NULLABLE_UNKNOWN` and `''`,
  because a blank date or logical can become NULL under the blank policy (D1).
- Catalog SMALLINT columns use an internal type code `s` (never a DBF code), and
  the driver now converts to `SQL_C_SSHORT`/`SHORT`/`USHORT`/`LONG`/`ULONG` as
  well. `SQLGetInfo` adds `SQL_DBMS_VER` and `SQL_CATALOG_NAME` (`N`).

Harness: gate PASS, 48 PASS, 3 KNOWN-GAP, 0 FAIL. `catalog.tables`,
`catalog.columns` and `dotnet.read-values` closed. New probes: a table pattern
with an escaped `_`, a DECIMAL column, a memo column, a primary key on the
second field (new fixture `t_primary`), a table with no primary key, .NET typed
reads (Int64 and Decimal), and .NET `GetSchema("Tables")` and
`GetSchema("Columns")`. Remaining gaps: `type.memo`, `type.memo-not-selected`
(Codex) and `prepare.parameter-marker` (unassigned).

### 12.8 ODBC-012: parameter markers (Claude) [V harness run ODBC_INSPECTION_20261203-190914, Grimwood, 2026-12-03 19:09 PT]

Owner assigned this to member.ai.claude in the project thread (2026-12-03 ~19:00 PT).

- `SQLBindParameter` (input parameters only; INPUT_OUTPUT and OUTPUT are
  HYC00), `SQLNumParams`, and `SQLFreeStmt(SQL_RESET_PARAMS)` now clears
  bindings. Values are read at execute time, as ODBC requires. A marker with no
  binding is 07002. `SQLDescribeParam` is NOT offered: SQLsel cannot say what
  type a marker expects, and an invented answer would mislead clients.
- **Seam: a typed literal, never the value's own text.** SQLsel has no bind
  slot; it parses SQL text, and its keyword scanners (`find_kw`, `split_csv`)
  and its expression lexer disagree about backslash escapes. Measured
  2026-12-03: `'a\''` is one string to the lexer and a closed string plus
  stray text to the scanners. So `bind_markers()` in `driver.cpp` replaces each
  marker with a literal that contains **no quote and no backslash at all**:
  text is split into quoted runs of safe printable ASCII plus `CHR(n)` for every
  other character (`O'Brien` -> `('O' + CHR(39) + 'Brien')`); numbers are plain
  decimals (no exponent: the lexer reads `1E3` as `1` plus stray text),
  parenthesized when negative; dates are `('YYYYMMDD')`; logicals `.T.`/`.F.`;
  NULL is `NULL`. Every literal is padded with spaces. Markers are found with
  the scanners' own quote-toggle rule, so a `?` inside a string is text.
- The rendered form follows the declared SQL type, not the C type: text bound
  to a numeric parameter must parse as a decimal (else 22018); a date parameter
  takes `SQL_C_TYPE_DATE` or `yyyy-mm-dd` text (else 22007 / 07006); a bit takes
  0 or 1. Non-ASCII `SQL_C_WCHAR` is 22018, as for reads.
- DML is still refused: preparation is SELECT-only and execution goes through
  `execute_select`.
- Codex's `connection_test.cpp` asserted that `?` is refused; that assertion
  now checks the new contract instead (prepare, `SQLNumParams` = 1, unbound
  execute fails, bound execute returns the row, reset).
- [REC] A real bind slot in `SelectContext` (values carried beside the text and
  resolved by the lexer) would retire the literal rendering. It touches every
  SQLsel parse path, so it belongs to the SQLsel owner, not to the driver.

Harness: gate PASS, 63 PASS, 2 KNOWN-GAP (the two memo probes), 0 FAIL.
`prepare.parameter-marker` closed. New probes: two markers, NULL, type
mismatch, unbound marker, quote and backslash injection attempts (both stay
one literal and match no row), a `?` inside a string literal, apostrophe and
backslash values that match their stored row exactly (new fixture `t_text`),
`SQL_C_WCHAR`, date, bit, a negative double after a minus, and a .NET
`OdbcCommand` parameter. The engine's SQLSEL specs are unaffected by
construction: no file the `dottalkpp` build compiles changed.

### 12.9 ODBC-013: what a general client reads at connect (Claude) [V harness run ODBC_INSPECTION_20261203-210158, Grimwood, 2026-12-03 21:01 PT]

Trigger: Derald registered the driver for Excel (2026-12-03 evening) and
Power Query's From ODBC stopped at connect with
`ERROR [HYC00] Info type is not implemented`. The driver answered only ten
SQLGetInfo ids; Power Query reads a broad set and gives up on the first refusal.

- **SQLGetInfoW now answers every id 0-126 and 10000-10005** with the type the
  ODBC spec gives each one (string, SQLUSMALLINT or SQLUINTEGER). Ids 3, 4, 5
  and 76 are handle ids the Driver Manager answers itself. An id still unknown
  is HYC00 **with the number in the message** (`Info type 9999 is not
  implemented`), so the next client that stops says what to add.
- **Capabilities are understated on purpose.** Aggregates, UNION, joins,
  scalar functions, CONVERT and datetime literals all report 0, though SQLsel
  has some of them. A client told a capability generates its own SQL for it
  (Power Query calls this folding), in a dialect SQLsel has not been measured
  on; told nothing, it pulls rows and does the work itself. Claimed and
  measured: correlation names (`SQL_CN_ANY`), `IN (SELECT ...)`
  (`SQL_SQ_IN`), comparison and `IS NULL` predicates. No identifier quote
  character (a space): SQLsel reads `"x"` as text, not as a name.
  [REC] Advertise more only per capability, each with a harness probe that
  runs the SQL a client would generate.
- **SQLGetTypeInfoW**: nine rows in DATA_TYPE order, exactly the types
  SQLDescribeCol and SQLColumns return, with the same names (LOGICAL, BIGINT,
  MEMO, CHAR, CURRENCY, DECIMAL, INTEGER, DOUBLE, DATE). DATE has no literal
  prefix or suffix, because SQLsel compares a date with `'YYYYMMDD'`, not with
  an SQL date literal. An ODBC 2 `SQL_DATE` (9) request finds DATE.
- **SQLSetStmtAttrW** (none existed): query timeout and max length are
  substituted with 0 (01S02); `SQL_ATTR_MAX_ROWS` is honoured by SQLFetch;
  forward-only / read-only / one-row-array requests succeed and anything wider
  is substituted (01S02) or refused (HYC00, attribute number in the message);
  `ROWS_FETCHED_PTR` and `ROW_STATUS_PTR` are filled on every fetch;
  `RETRIEVE_DATA` off skips bound columns. SQLGetStmtAttrW reads the same set
  back. SQLSetConnectAttrW accepts a zero `SQL_ATTR_CONNECTION_TIMEOUT` and
  substitutes any other.
- Not yet measured: what Power Query asks for AFTER connect (navigator,
  preview). The numbered messages are how that list gets found; a driver trace
  (`X64BASE_ODBC_TRACE`) logs function names only.

Harness: gate PASS, 71 PASS, 2 KNOWN-GAP (the memo probes), 0 FAIL. New
probe kinds `infosweep`, `typeinfo`, `stmtattr`; new probes for the info sweep,
an unknown id, type info (all, ODBC 2 date, none), query timeout, max rows and
a refused scrollable cursor.

### 12.10 ODBC-014: Excel end to end, and NOT precedence in the engine (Claude) [V Excel 16.0 64-bit via COM on Grimwood, and harness run ODBC_INSPECTION_20261203-214806, 2026-12-03 ~21:50 PT]

Driven from `tools/odbc_inspect/Test-ExcelPowerQuery.ps1` (hidden Excel, COM,
Power Query, the driver registered under `C:\ProgramData\x64base\odbc`):

- `Odbc.Query` with a SELECT (Excel's From ODBC, Advanced): 4 rows, correct.
- `Odbc.DataSource` navigator, table `customers`: 4 rows, correct.
- Navigator plus a filter `[STATE] = "WA"`: **0 rows and no error** before the
  fix, 2 rows after. The driver trace (new: `X64BASE_ODBC_TRACE` now also logs
  the SQL text after markers are bound, and the row count) showed what Power
  Query sends: a multi-line `select CUST_ID, NAME, STATE, CREDIT from customers
  where STATE = ? and not STATE is null`, with the value bound as WCHAR.
- **Root cause was the engine, not the driver.** `src/cli/expr/parser.cpp` bound
  unary NOT tighter than everything (binding power 90), so `NOT STATE IS NULL`
  was `(NOT STATE) IS NULL` and `NOT STATE = 'WA'` was `(NOT STATE) = 'WA'`:
  silent wrong answers in SQLSEL and in xBase FOR clauses alike. NOT now parses
  its operand at 30, between the comparisons (40) and AND (20), which is the
  SQL rule and the FoxPro rule. Engine check: `REGRESSION CURATED SUITE` 39
  passed, 0 failed, on the rebuilt `dottalkpp` (MSVC Release).
- Not changed: `src/cli/expr/rhs_eval.cpp` has its own scalar evaluator whose
  `parse_unary` also binds NOT tightly. It serves value expressions, not WHERE;
  [REC] align it in the evaluator's own lane.
- Still loud, not silent (SQLsel 42000), so Power Query surfaces them: quoted
  identifiers (`"customers"`), derived tables (`FROM (SELECT ...) _`), and
  `SELECT _.X AS X ... FROM t AS _` ("column '_.X' was not found in the
  aggregate source"). The driver advertises no quote character and no derived
  tables, and Power Query did not generate any of the three here.

Harness: gate PASS, 74 PASS, 2 KNOWN-GAP (memo). New probes
`select.not-comparison`, `select.not-is-null`, and `client.powerquery-filter`
(the exact text Power Query sent).

### 12.11 ODBC-016: client result labels (Codex, 2026-12-04)

Following ODBC-015 (`49b9c7456`), ODBC metadata now reports `SKU` for
`I.SKU`. SQLDescribeColW and SQLColAttributeW NAME/LABEL share a presentation
helper which shortens only two simple identifiers separated by one dot.
SQLSEL's qualified names, resolution and row values remain unchanged. Explicit
AS identifiers and expression labels remain intact; duplicate bare labels are
not renamed. This relies on the current SQLSEL grammar: AS labels are simple
identifiers, not quoted names containing dots. Revisit this boundary if that
grammar expands.

Inspection 20261204-081156: 78 PASS, two known memo gaps, zero FAIL; binding
CTest 3/3, exact SQLSEL specs 18/18, full CTest 45/45. Evidence and ownership:
`docs/maintenance/SESSION_CLOSEOUT_ODBC016_2026-12-04.md`.
No memo or parameter changes; no push. A separate SQLSEL limitation surfaced:
`SELECT r.ID AS ITEM_ID FROM rows r WHERE r.ID=0` fails to resolve `r.ID` in
the aggregate source before ODBC metadata. It remains outside this label fix.

### 12.12 ODBC-017: D7 text memos (Codex, 2026-12-04)

Session-owned read-only DTX resolution now serves M(8) object IDs and M(16)
reference tokens. Clients see SQL_LONGVARCHAR text; SQL_C_WCHAR converts UTF-8
strictly to UTF-16. Real fixture memo payloads are written and read back through
MemoStore. Repeated SQLGetData checks remaining byte lengths, 01004, final
SUCCESS and terminal NO_DATA. NULL and empty memo are distinct. Missing or
corrupt selected sidecars fail; unselected memos in direct projections do not
open the sidecar. No DBF or DTX bytes are changed by reads.

Inspection 20261204-111602 recorded both original memo probes GAP-CLOSED;
their Known lines were removed. Final inspection 20261204-111935 has 82 PASS,
zero gaps and zero FAIL. Evidence and broader suites are in
`docs/maintenance/SESSION_CLOSEOUT_ODBC017_2026-12-04.md`.

Remaining D7 scope: binary-flagged M / General and SQL_C_BINARY are not
implemented. JOIN/expression materialization can still decode unselected
fields; dependency pruning is needed to avoid touching invalid or unsupported
payloads in those source rows. The original two probes cover text and a direct
single-table projection, not those broader cases. No push.

### 12.13 ODBC-018: D7 binary memo, General and JOIN-source pruning (Claude, 2026-12-04)

Done while Codex was out of usage, on Derald's request to finish the remaining
D7 scope from ODBC-017. A binary-flagged x64 memo (descriptor flag 0x04) now
reads its payload bytes through a new read-only `MemoStore::get_payload_id`;
ODBC reports it as SQL_LONGVARBINARY (BLOB) with chunked SQL_C_BINARY and hex
for character targets. General has no storage convention in any flavour, so it
describes as SQL_LONGVARBINARY (GENERAL) and is refused 0A000 only when
selected; real G reads need a VFP FPT reader (separate lane). JOIN sources now
decode only fields whose names appear in the statement (a conservative
superset; `*`, `alias.*`, `&`, FIELD/EVAL keep every field). Contract text:
`docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`, "ODBC-018". Evidence and
ownership: `docs/maintenance/SESSION_CLOSEOUT_ODBC018_2026-12-04.md`.

Still open after D7: VFP-flavour memo/General (FPT) over ODBC; the ODBC-016
empty-result qualified-AS finding; T (datetime) has no ODBC decoder yet.
### 12.14 Write mode landed: WM-1..WM-9 (Claude, 2026-12-04..05)

The read-only next steps in 12.3 are done, and the driver now writes. The
scoping and the record of every step are in
`docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` (rulings OW1-OW13 in
s3, progress in s15.1); the contract is
`docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`, "Write mode"; the user
page is `docs/manuals/user/odbc.md`. What changed in THIS document's facts:

- s2 (entry points): `execute_dml_statement` returns a `StatementResult`
  (WM-2); a created `sqlsel::DmlContext` carries its own resolver, sink, lock
  owner and table-state store (WM-3a..3e-3). s2.3's recommended seam exists.
- s5.1 / s5.2: autocommit and manual commit map onto the context (WM-7b); a
  commit that reaches no decision rolls back in a created context and holds in
  the CLI (WM-4c); `01000` means decided but not fully applied.
- s5.4 (read-your-own-writes asymmetric): closed by WM-5; a SELECT in a
  transaction sees its own staged rows, CLI and driver alike.
- s6 (error reporting): SQLSTATEs come from diagnostic categories, never
  from text; `22007` / `22003` / `22018` split (WM-3e-2c); `25006`, `25000`,
  `40001` for contention.
- s7 (process-global state, the isolation blockers): resolved. Buffers,
  journals, the transaction and the lock owner are per context; the SYS slot
  is set per statement under the driver's global lock.
- s8 (not in SQLsel): memo writes remain refused (WM-10 owns them); the rest
  is the scoping doc's s13.
- The harness grew to 164 probes (`write.*`, `txn.*`, `lock.*`, `journal.*`,
  `index.*`, `crash.*`); the crash points exist only in its build.

Next steps in the lane, in the scoping doc's order: WM-10 (memo writes),
WM-11 and WM-12 as ruled there, then LMDB in the driver (WM-14) when the
owner says the write release is smooth. The CLI gains this work produced are
listed in `docs/maintenance/X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md`.

## Good Neighbor / ownership

WHAT_CHANGED: one new documentation file, this one. No source, registry, spec,
build or website file was changed.
WHOSE_AREA: AIF-177 (steward member.ai.codex); reads SQLsel (AIF-074) and engine
sources only.
AUTHORIZATION: Derald, project thread request 2026-12-01 "provide the sqlsel
specifics for codex to use with the odbc driver".
VERIFY: re-run section 11 and compare the cited lines.
UNDO: delete this file. Nothing else to revert.
RESIDUE: none.

UPDATE 2026-12-03: member.ai.claude added summary items 9-10, section 5.5,
three SQLSTATE rows in section 6, the D6 status note, and section 12, on
Derald's request "let us see if codex is ready, update the handoff". Read-only
checks only (git log/status, file reads, ctest logs, board.worklog). No source
changed. UNDO: `git checkout -- docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`.

UPDATE 2026-12-03 (later): member.ai.claude added sections 12.4 and 12.5 (the
inspection harness and its baseline gaps), on Derald's requests to make the ODBC
demo "inspectable by me", "a repeatable inspection harness of your and codex's
work", and "document it". No file under `bindings/odbc` was changed; the harness
lives in `tools/odbc_inspect/`. Closeout:
`docs/maintenance/SESSION_CLOSEOUT_ODBC_INSPECTION_HARNESS_2026-12-03.md`.
UNDO: remove sections 12.4-12.5 and this paragraph.

UPDATE 2026-12-03 (D7): member.ai.claude recorded owner ruling D7 (memo and
binary columns over ODBC use the traditional long-data mapping) in section 10,
on Derald's approval in the project thread. Docs only. UNDO: remove the D7
paragraph in section 10 and this paragraph.

UPDATE 2026-12-03 (roadmap): member.ai.claude added 12.3 step 5 (the
cross-database networked query lane, owner approved) and the owner's priority
view below it. Docs only. UNDO: remove step 5, the priority paragraph and this
paragraph.

UPDATE 2026-12-03 (work split): member.ai.claude recorded the owner-approved
Codex/Claude split and its ordering rule in 12.3. Docs only. UNDO: remove the
"Work split" paragraph and table and this paragraph.

UPDATE 2026-12-03 (late): member.ai.claude added section 12.6 (commit-gate
exemption for the ODBC-007 SQLCONTEXT fixture). Docs only.

UPDATE 2026-12-03 (ODBC-011): member.ai.claude implemented SQLColAttributeW,
SQLTablesW, SQLColumnsW and SQLPrimaryKeysW (`bindings/odbc`), extended the
harness (`tools/odbc_inspect`: primary-key fixture, `primarykeys` and
`dotnet-schema` probe kinds, table pattern argument) and added section 12.7.
UNDO: revert those files to `17927ba93` and remove 12.7 and this paragraph.

UPDATE 2026-12-03 (ODBC-012): member.ai.claude implemented parameter markers
(`bindings/odbc`: SQLBindParameter, SQLNumParams, literal binding), updated the
marker assertion in `bindings/odbc/tests/connection_test.cpp`, extended the
harness (`params` probe kind, `t_text` fixture, .NET parameters,
`Run-OdbcInspection.cmd`), reassigned the parameter row in 12.3 and added 12.8.
UNDO: revert those files to the ODBC-011 commit and remove 12.8 and this paragraph.

UPDATE 2026-12-03 (ODBC-013): member.ai.claude extended SQLGetInfoW, added
SQLGetTypeInfoW and SQLSetStmtAttrW (`bindings/odbc`), extended the harness
(`infosweep`, `typeinfo`, `stmtattr` probe kinds) and added 12.9, after the
Excel / Power Query HYC00 Derald hit. UNDO: revert those files to the ODBC-012
commit and remove 12.9 and this paragraph.

UPDATE 2026-12-03 (ODBC-014): member.ai.claude fixed unary NOT precedence in
`src/cli/expr/parser.cpp` (engine; owner member.derald, asked through the
project thread "can you do this" for the Excel test), added SQL text to the
driver trace, added three probes and `tools/odbc_inspect/Test-ExcelPowerQuery.ps1`,
and added 12.10. UNDO: revert those files to the ODBC-013 commit and remove
12.10 and this paragraph.

UPDATE 2026-12-05 (WM-13): member.ai.claude added section 12.14 (the write
release, WM-1..WM-9) on Derald's "green -- go" for WM-13. Docs only. UNDO:
remove 12.14 and this paragraph.
