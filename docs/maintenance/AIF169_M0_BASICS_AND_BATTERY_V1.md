# AIF-169: M0 basics (NULL, dates, types) and the first Cascade battery

    status  : CANDIDATE. M0 measured outside the engine; battery authored, FIRST ENGINE RUN NOT YET RECORDED
    lane    : AIF-169 cascade_differential (claim AIPR-20260920-001, member.ai.claude.cowork), downstream of AIF-105 (Codex)
    author  : member.ai.claude (cloud thread), 2026-11-28
    AUTHORIZATION: owner, 2026-11-28: "solve the basics first with NULL handling and looking at the date specs",
                   "select several real life looking views ... cover the gamut of erp cascade", "add them as regression tests"
    touched : NEW dottalkpp/data/scripts/sqlsel_cascade_oracle_regression.dts
              NEW tools/cascade_erp/aif169/ (battery.py = single source of the query pairs, gen.py, cmp.py, header.txt)
              nothing else; no C++ change, no commit
    undo    : delete the two new files

## 1. M0: what the two materializations actually hold

The cells were compared with Python (sqlite3 + `tools/fullstack_docs/dbfread.py`), not through the
engine. The comparison was SQLite carrier vs `systems/cascade_erp/dbf/CASCADE_*.dbf`, all 34 base tables
in rowid order.

| Measure | Result |
|---|---|
| Base tables / cells compared | 34 / **3,012** |
| Value mismatches | **0** |
| SQLite NULL cells | **71**, in 11 columns of 6 tables. Every one is stored as a blank in the DBF |
| Zero vs NULL | Distinct. For example, Items.SERV-CAL `Standard_Cost` is stored `0.0`, not blank |
| Empty-string `''` in SQLite | **none**, so blank-as-NULL is lossless on this dataset |
| Mixed storage classes | Only NULL mixed with a value; no text-in-REAL |
| Carrier SHA-256 | `6d488ef6...12dd79`, matching `checksums.sha256` and the 2026-08-10 runtime status |

NULL sites: Employees `Hourly_Rate`(7) `Annual_Salary`(9) `Reports_To`(1). GL_Accounts `Parent_ID`(12 of 12).
Items `List_Price`(14). Price_Lists `Customer_ID`(4) `Expiry_Date`(12 of 12). Sales_Orders `Ship_Date`(4).
Work_Orders `Start_Date`(1) `Completion_Date`(5) `SO_ID`(2).

### Type map as built (all 43 schemas carry the same policies)

`date_policy=ISO`, `null_policy=EMPTY_AS_NULL`, `logical_policy=ZERO_ONE`.

| SQLite | x64 Cascade | Consequence for the oracle |
|---|---|---|
| INTEGER | N(20,0) | Numeric compare; CDX key order is lexicographic (CASCADE_ENV note) |
| REAL | N(20,6), text stored **left-justified as SQLite printed it** (`48.0`) | SQLSEL display format still to be measured (rule N8) |
| TEXT date | **C(10) ISO**, never D | Date compares are string compares on both sides. Correct for ISO, but no date typing |
| INTEGER 0/1 flags | N(20,0) | Not logical L |
| NULL | typed blank | NULL proxy. `EMPTY()` cannot separate it from 0 on N fields |

## 2. NULL handling, decided for this battery

1. The oracle side does the mapping. SQLSEL is never bent to match.
2. Stored NULL becomes `IFNULL(col,'')`.
3. Outer-join absence becomes `IFNULL(col,'<UNMATCHED>')`.
4. An aggregate over no non-blank input becomes `IFNULL(agg,'')`.
5. **VFP NULL is not used yet.** Cascade is x64, and SQLSEL has no `StoredNull` cell kind. A VFP-flavor twin
   would also need an importer and SQLSEL tuple work, both engine work. See the prior-art report.

## 3. Date specs, decided for this battery

- Both sides are ISO text, so `<`, `>` and `=` agree byte for byte. `Ship_Date > Required_Date` behaves the
  same even with NULL/blank Ship_Date: SQLite gives UNKNOWN, and x64 compares `'' > '2026-..'`, which is FALSE.
- **Never `julianday('now')`.** The two aging views use it, so their answers change daily. Every date window
  in the battery is a pinned literal (`'2026-04-01'`, `'2026-04-30'`).
- Not covered yet: date arithmetic (days past due). It needs either D-typed fields or `CTOD()` under a
  pinned `SET DATE`. That is open question Q-D1 below.

## 4. Battery v1: 13 queries across the ERP

The SQLite row counts below were measured on the carrier.

| # | Domain | What it exercises | Rows |
|---|---|---|---|
| Q01 | Inventory | v_Available_Stock: 3-table INNER chain, arithmetic projection | 27 |
| Q02 | Inventory | v_Reorder_Alert: WHERE on a derived quantity | 14 |
| Q03 | Manufacturing | v_BOM_Explosion: Items self-join, 4-table chain | 14 |
| Q04 | Manufacturing | v_Work_Order_Status: LEFT JOIN on a NULL FK, NULL date | 6 |
| Q05 | Sales | v_Open_Sales_Orders: INNER + LEFT, NOT IN as AND, concatenation | 5 |
| Q06 | Sales | Late or unshipped orders: ISO string dates, NULL Ship_Date | 2 |
| Q07 | Finance | v_Trial_Balance: LEFT JOIN + GROUP BY + SUM, accounts with no lines | 12 |
| Q08 | Finance/AR | v_AR_Aging pinned to 2026-04-30: open balance | 2 |
| Q09 | Purchasing | Three-way match (reduced): 3-table LEFT chain + GROUP BY | 6 |
| Q10 | HR/Payroll | COUNT(*) vs COUNT(col), MIN/MAX over half-NULL columns | 2 |
| Q11 | Sales/AR | Correlated EXISTS: customers with unpaid invoices | 4 |
| Q12 | Quality | Results vs spec limits, JOIN | 6 |
| Q13 | Pricing | NULL customer FK through LEFT JOIN, all-NULL Expiry_Date | 12 |

These views could not be translated faithfully. Each one is recorded as a grammar gap rather than worked
around:

- **v_Three_Way_Match** needs `CASE`, `COALESCE`, and `SUM(qty*price)`, and SQLSEL refuses an aggregate of
  an expression.
- **v_AP_Aging and v_AR_Aging** need date arithmetic.
- **v_Trial_Balance** `Net` needs `COALESCE`.

## 5. Open questions for the owner

- **Q-D1 Dates.** Leave Cascade dates as C(10) ISO, or have AIF-105 type them D? D unlocks DATEDIFF and
  date-family typing, but it changes the import and therefore the fixture.
- **Q-N1 NULL test.** SQLSEL has no `IS NULL`. Should `IS NULL` / `IS NOT NULL` be added, meaning "typed blank"
  on x64 and the null bit on VFP? Engine change.
- **Q-G1 Grammar.** `CASE`, `COALESCE` and aggregates over expressions are what the ERP views need next. Engine change.
- **Q-R1 Registration.** Making this a `REGRESSION` spec needs a validator enum plus 13 pairs in
  `src/cli/cmd_regression.cpp` and a rebuild. This is C++, so it waits for an OK. It also waits for the
  first run, to calibrate number rendering (rule N8).

## 6. How to run it (first evidence)

    # the spec runs dottalkpp/data/scripts/sqlsel_cascade_oracle_regression.dts (run 1 used DOTSCRIPT on it directly)
    cd D:\code\ccode; .\datarun.ps1 -CommandLines 'REGRESSION RUN SQLSEL_CASCADE' > dottalkpp\data\tmp\casor_run1.txt

The transcript is the proof. Each `CASOR-Snn` block must match its `CASOR-Onn` block as a multiset.

## 8. Run 2 (2026-11-28, `dottalkpp/data/tmp/casor_run2.txt`, build `0b0b31bb (Nov 28 2026 07:55:17)`)

- Build fix: `kRegressionSpecs` is hand-sized; bumped `std::array<RegressionSpec, 84>` to 85 (C2078 "too many initializers").
- `REGRESSION RUN SQLSEL_CASCADE`: **PASS**, "13/13 Cascade row multisets equal SQLite". `cmp.py` agrees offline, Q01-Q13.
- **F1 reproduces on one table (Q14):** `ALLTRIM(FIRST_NAME) + ' ' + ALLTRIM(LAST_NAME) AS FULL_NAME` on CASCADE_EMPLOYEES
  returns `0.000000` for all 16 rows (SQLite: `Mara Whitcomb` ...). So it is not a join or qualified-name effect: SQLSEL
  projection treats `+` over character operands as numeric. Silent wrong answer, engine finding, not yet fixed.
- Nit: the spec leaves SET PATH DBF/INDEXES/LMDB pointed at the Cascade folders; the harness restores them with a warning.
  The spec should restore its own paths at the end.

## 9. F1 fixed (2026-11-28, owner "yes")

- **Root cause was shared, not SQLSEL's.** `Arith::evalString` (include/cli/expr/ast.hpp) always returned
  `std::to_string(evalNumber())`, so every `+` in the fallback expression AST was arithmetic. SQLSEL projection,
  the CALC/`?` fallback (`eval_compiled_program`) and string-function arguments all inherited it. NULLASSERT's
  NL_P2 probe and the metacollect.cpp note had recorded the same behaviour.
- **Fix (xBase semantics, decided by operand TYPE, never by value):** `+`/`-` over two character operands
  (string literal, C/M/V field, character-returning builtin, or a nested character Arith) are string operators.
  `+` concatenates as stored; `-` concatenates and moves the left operand's trailing blanks to the end.
  Mixed character/number keeps the old numeric result (VFP would raise a type mismatch; not changed here).
  - `ast.hpp`: `Arith::is_character()`, `evalString` out of line.
  - `eval.cpp`: the type test, the string path, `value_as_number` returns nullopt for character Arith (so `Cmp`
    compares text), `Arith::eval` truthiness for strings.
  - `value_eval.cpp`: character Arith yields `K_String`.
  - `sqlsel_statement.cpp`: projected column type is C, not N, for character Arith.
- Standalone check (g++, the evaluator linked alone): `ALLTRIM(FN)+' '+ALLTRIM(LN)` gives `Mara Whitcomb`, a C
  field holding "12" + '3' gives `123`, `QTY+2` gives 50, and `ALLTRIM(FN)+ALLTRIM(LN) = 'MaraWhitcomb'` is TRUE.
- Battery v1.2: Q14 graded (14 pairs), and teardown `DO x64` restores the DBF/INDEXES/LMDB slots.
- **Not yet run on MSVC.** Next evidence: rebuild, `REGRESSION RUN SQLSEL_CASCADE` (expect 14/14), then
  `REGRESSION CURATED SUITE`, since the evaluator is shared. A spec that graded a numeric `"x"+"y"` would now change.

## 10. Run 3 (2026-11-28, `casor_run3.txt`, build `0b0b31bb (Nov 28 2026 08:19:42)`)

`REGRESSION RUN SQLSEL_CASCADE`: **PASS 14/14**, and cmp.py agrees for Q01-Q14. Q14 returns 16 full names, so F1 is fixed on MSVC.
The harness still logs that path slots were "left": `DO x64` sets them to DBF\\x64 etc., not the harness defaults. That is benign, and the harness restores them.
The commit was blocked by prepush gate 5c-ter: site artifacts still say 84 specs / 13 SQLSEL. They need re-deriving in the site tree.

## 11. Item 4: SQL NULL, CASE, COALESCE, IS NULL and expression aggregates (2026-11-28)

Owner direction: "can we go to 4" (add what the two untranslatable views need). Owner ruling on the decision card:
**blank is a value, not NULL.** On x64 a blank cell is a stored value; SQL NULL exists only as
(a) a LEFT JOIN produced-absent cell, (b) a computed NULL -- the `NULL` literal, CASE with no matching arm and no ELSE,
COALESCE/NVL/IFNULL whose arguments are all NULL, (c) an empty SUM/AVG/MIN/MAX, and later (d) the x64 null bit (design R5).
`IS NULL` on a VFP nullable column **refuses** ("cannot read its stored NULL yet") until SQLSEL's tuple reader carries StoredNull.

What changed (shared expression AST first, then SQLSEL):

- `include/cli/expr/ast.hpp`: `SqlNull` (a `runtime_error`) is how NULL travels through evaluation; `LitNull`, `IsNullTest`,
  `CaseExpr` (searched and simple form); `RecordView::field_null_unreadable` hook for the VFP refusal.
- `src/cli/expr/parser.cpp`: `NULL`/`.NULL.`, `CASE ... WHEN ... THEN ... [ELSE ...] END`, postfix `IS [NOT] NULL` (binding 40).
  Corrective errors: "CASE needs at least one WHEN", "CASE ... WHEN needs THEN", "CASE needs END", "IS must be followed by NULL or NOT NULL".
- `src/cli/expr/eval.cpp`: COALESCE (any arity), NVL/IFNULL (exactly two); CASE typing; simple CASE never matches a NULL subject;
  a searched WHEN that is UNKNOWN is not taken; NULL propagates through every other operator.
- `src/cli/tuple_types.hpp`, `expr_tuple_glue.hpp`, `tuple_builder.cpp`: `TupleCellKind::Null` (renders blank), `TupleColumn::nullable`;
  `ProducedAbsentCellAccess` is now a `SqlNull`, so COALESCE and IS NULL see outer-join absence.
- `src/cli/sqlsel_statement.cpp`: predicate leaves map NULL to UNKNOWN; projections record Null cells; an empty aggregate is a Null cell;
  `SUM/AVG/MIN/MAX(expression)` materialize the argument per row into a hidden `__AGGX_n` column (NULL rows skipped);
  a select item over aggregates and grouped columns (`COALESCE(SUM(x),0)`, `ROUND(SUM(a*b),2)`, `CASE WHEN SUM(q) >= 10 ...`) is
  evaluated per group over the group key plus hidden `__AGG_k` cells. `COUNTRY`/`SUMMARY` stay column names (word boundary).
  `SUM(a,b)` refuses: "aggregate argument 'a,b' must be one column or expression".

Regression evidence (not yet run on MSVC; g++ syntax-clean, standalone evaluator test 22/22):

- **New spec `SQLSEL_NULL_CASE`** (`sqlsel_null_case_regression.dts`, explicit-run, SQL_QUERY group): 12 SQLsel/SQLite pairs over a SANDBOX
  fixture, plus 3 refusals (VFP IS NULL, CASE without THEN, two-argument SUM). Registry now 86 specs.
- **`SQLSEL_AGGREGATES`**: its `SUM(SALARY+1)` refusal now succeeds by design, so that arm is `SUM(SALARY,SCORE)` with the new wording.
- **`SQLSEL_CASCADE` v1.3, 16 pairs**: Q15 = full `v_Three_Way_Match` (5 tables, 3 LEFT JOINs, ROUND/COALESCE/CASE over `SUM(qty*price)`),
  Q16 = full `v_Trial_Balance` (COALESCE over sums, Net, 3 accounts with no lines). Both oracles SELECT the shipped SQLite views directly.
  SQLSEL adds `P.TOTAL_AMOUNT` to Q15's GROUP BY (standard SQL; SQLite tolerates the bare dependent column). Rendering rule N9: a ROUND result
  prints in shortest form (2600, 2586.4, 0), so the oracle wraps it in `printf('%.15g',..)`.
  Expected Q15: 6 rows, PO-260003 the only MATCHED. Expected Q16: 12 rows, Cash net -6303.500000.

Next evidence: rebuild, then `REGRESSION RUN SQLSEL_NULL_CASE`, `SQLSEL_CASCADE` (expect 16/16), `SQLSEL_AGGREGATES`, then the curated suite,
since the evaluator is shared.

## 12. Q-D1: typed date arithmetic (2026-11-28)

Owner direction: "clean up date arithmetic". Owner card the same day: arithmetic on a blank date **refuses with a clear error**.

Before: `D - D` subtracted the stored YYYYMMDD numbers (2026-03-02 minus 2026-01-31 gave 71, not 30); `DATEDIFF` answered 0
and `DATEADD` a blank date on blank or unreadable input. Both are silent wrong answers.

Now (shared evaluator, decided from operand TYPES like the F1 character rule):

- `date - date` is whole days (N). `date + N`, `N + date`, `date - N` are dates (D).
- A date operand is a D field or a `CTOD`/`DATE`/`TODAY`/`DATEADD`/`GOMONTH` result (or a nested date expression).
  **ISO text in a C field is not a date**: `CTOD(due_date)`. That matches SQL (no implicit text-to-date in arithmetic)
  and SQLite's own `julianday()`.
- Refusals: a blank or unreadable date, `date + date`, `N - date`, a fractional day count, `*` or `/` on a date, a date
  combined with character text, and `DATEDIFF`/`DATEADD` over a blank or unreadable date. `CTOD` itself keeps its VFP
  behaviour (unreadable text gives a blank date); the refusal happens when that blank date is used in arithmetic.
- SQLSEL types date results D and day counts N. A D value prints YYYYMMDD; a day count prints %.6f like any computed number.
- Files: `include/cli/expr/ast.hpp` (`Arith::date_kind`), `src/cli/expr/eval.cpp`, `src/cli/expr/fn_date.cpp`,
  `src/cli/sqlsel_statement.cpp` (projection typing).
- Not changed: `CTOD` reads year-first text only and ignores SET DATE; there is no `{^yyyy-mm-dd}` literal; the native
  CALC path's text-level constant date folding (`fold_constant_date_algebra_in_text`) is untouched.

Regression: new explicit-run spec **`SQLSEL_DATE_ARITH`** (8 oracle pairs over D fields and ISO text, including a leap day
and month/year boundaries, plus 5 refusals; SQL_QUERY group; 87 specs). **`SQLSEL_CASCADE` v1.4, 18 pairs**: Q17 full
`v_AR_Aging` and Q18 full `v_AP_Aging`, as of 2026-04-30, oracle = each view's SQL with `julianday('now')` pinned.
Standalone evaluator check: 26/26 cases as intended. Not yet run on MSVC.
