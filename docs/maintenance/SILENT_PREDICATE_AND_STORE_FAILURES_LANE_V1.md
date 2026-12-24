---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20260815-COWORK-010
  recorded_at_utc: 2026-08-15T00:00:00Z
  agent:
    provider: Anthropic
    product: Claude (Cowork)
    model: claude-opus-5
    access_mode: local_write
  git:
    branch: development
    baseline_commit: 57c2d1634
  project:
    id: project.x64base.runtime
  authorization:
    requested_by: maintainer (member.derald), in-session, "go"
    scope: >
      Lane charter. Root cause traced to file:line from runtime observations
      made during the AIF-112 Phase-1 exercise. No source mutation proposed
      here; the remedy options are options. AIF-117 claimed host-side by the
      owner via session_coordinator.py claim-aif; not self-assigned.
  lane: AIF-117
  lane_found_in: AIF-112
  lane_siblings: AIF-116, AIF-114
  report:
    path: docs/maintenance/SILENT_PREDICATE_AND_STORE_FAILURES_LANE_V1.md
    kind: lane_charter
  primary_topics:
    - "FieldRef::eval"
    - "predicate evaluation"
    - "silent failure"
    - "error surfacing"
    - "scan_selector"
---

# Silent Predicate and Store Failures -- the Engine Diagnoses, the Command Discards (Lane V1)

**Status:** G1a (a logical field alone) FIXED 2026-12-23 PT, see 5a and, for
a number alone, 5b, for double fields, 5c, for a blank logical, 5d, for IF between two fields, 5e, for IF with signs, 5f, and for .5 without its zero, 5g; G1b (an
unknown name refuses) was fixed by later work; F1, E2, A3 not re-checked.
**Lane:** AIF-117
(claimed 2026-08-15, run `COWORK-20260815-001`, lane
`silent-predicate-and-store-failures`).
**Evidence class:** `runtime_observed` plus file:line source confirmation.
Runtime observations at banner `fe42666e dirty`, source read at `57c2d1634`.
**Found:** during the AIF-112 Phase-1 exercise, 2026-08-15, by running the
ledger rather than by reading the code.

## 1. The one-sentence version

A bare field used as a predicate is evaluated as **"is this field non-blank"**,
so `COUNT FOR SUP` matches every row whether `SUP` is `T` or `F`; and an
unresolvable field yields the empty string, so `COUNT FOR NOSUCHFIELD` matches
nothing and says so as though it were an answer.

Both return a confident, plausible, wrong number. Neither reports anything.

## 2. Measured

Live, against a five-row `INVCHKOUT` where `SUP` is `T` on three rows and `F` on
two:

```
. count                     -> 4      (at the time, 4 rows)
. count for sup             -> 4      WRONG, should be 2
. count for nosuchfield     -> 0      WRONG, should be an error
. count for sup = T         -> 3      correct (after a 5th row)
. count for state = "held"  -> 2      correct
. ? SUP                     -> T      (record 1)
. ? SUP                     -> F      (record 2)
. displaay                  -> Unknown command: DISPLAAY
```

The last two lines are the shape of the problem. **`?` reads the field
correctly per record**, so nothing is wrong with storage or with the expression
layer's ability to see the value. And an unknown *command* is refused by name
while an unusable *predicate* is not.

## 3. Root cause, file:line

`src/cli/expr/eval.cpp:21`

```cpp
bool FieldRef::eval(const RecordView& rv) const {
  if (!rv.get_field_str) return false;
  auto s = rv.get_field_str(name);
  for (char ch: s) {
    if (!std::isspace(static_cast<unsigned char>(ch))) return true;
  }
  return false;
}
```

That is non-blankness, and it is the only truth test a bare `FieldRef` has.

- `SUP` -> raw byte `'T'` or `'F'` -> both non-whitespace -> **true every row**.
- `NOSUCHFIELD` -> `get_field_str` yields `""` -> loop never runs -> **false
  every row**, and the function never asks whether the field exists.

**Why it reaches that function.** `include/cli/expr/ast.hpp:19` defines
`RecordView` with exactly two accessors:

```cpp
struct RecordView {
    std::function<std::string(std::string_view)> get_field_str;
    std::function<std::optional<double>(std::string_view)> get_field_num;
};
```

No type, no existence. `FieldRef::eval` uses the only tool it has.

**Why nothing complains.** `value_eval.cpp` wraps any non-literal node as a
boolean without inspecting it:

```cpp
try {
    ev.kind = EvalValue::K_Bool;
    ev.tf = prog->eval(rv);
    return ev;
} catch (...) { ... }
```

So a `FieldRef` result is a valid `K_Bool` and never reaches the
`"FOR/WHILE must evaluate to logical/boolean"` guard below it. And in
`src/cli/scan_selector.cpp`, `collect_selected_recnos`:

```cpp
bool result = false;
std::string err;
ok = dottalk::expr::eval_bool_compiled(*compiled, area, result, &err) && result;
if (!ok) continue;
```

**`err` is declared, passed by address, and never read.** An evaluation failure
silently `continue`s, excluding the row. Every selector-backed command inherits
this -- `COUNT`, `LIST FOR`, `SUM`, and the rest -- not just `COUNT`.

### Candidates eliminated on the way, recorded so nobody re-walks them

- **The predicate-chain fast path is not involved.** `predicate_chain.cpp`'s
  `parse_cond` requires `FIELD OP VALUE`; a lone identifier fails at the
  operator, `try_eval_predicate_chain` returns "not a chain", and evaluation
  falls through to `compile_where`.
- **`logical_to_num` is correct** (`glue_xbase.cpp:61`): `T`/`.T.`/`Y`/`1`/`TRUE`
  -> 1.0, `F`/`.F.`/`N`/`0`/`FALSE` -> 0.0. The comparison path is fine, which is
  why `SUP = T` works.
- **Logical storage is correct.** `T`/`F` on disk; `normalize_logical_value`
  accepts the dotted forms and strips them. Nothing to fix in the representation.
- **`eval_bool`'s strict tail is correct** and is simply never reached for this
  input.

## 4. The family -- one defect, four faces

| Finding | Lower layer knows | What the operator sees |
|---|---|---|
| **G1a** bare logical predicate | -- (`FieldRef::eval` has no type) | every row matches |
| **G1b** unknown field in predicate | `filter_registry.cpp:201` has `"unknown field ..."` on the SET FILTER path; this path has nothing | no rows match, reads as a real answer |
| **F1** `REPLACE` with a bad RHS | `validate_field_value_for_store` has `"invalid date for field"` | field silently blank, success reported |
| **E2** `UNLOCK` on an unlocked record | -- | `"record N unlocked"`, indistinguishable from a real release |
| **A3** `APPEND BLANK` | parser rejects `BLANK` | error, then subsequent REPLACEs clobber the current record |

The through-line: **the engine's lower layers usually detect the problem, and
the command layer discards the diagnosis and answers anyway.** `DISPLAAY` proves
the codebase can be strict; it is currently strict about the typo that cannot
hurt you and permissive about the ones that can.

**Why this is not cosmetic.** These were found while building a document-control
ledger. "How many items are still checked out" answered `0` because a column name
was misspelled is not a wrong number, it is a **wrong number that reads as good
news**. An inventory system exists to prevent exactly that.

## 5. Remedy options -- none chosen

**R1. Make `FieldRef::eval` type-aware.** The natural fix. A logical field's
truth value is its value; a numeric field's is `!= 0`; only character and memo
fall back to non-blankness.

The blunt version -- try `get_field_num` first, use `!= 0.0`, else fall back to
non-blank -- is one line and **changes character-field semantics**:
`get_field_num` applies a soft numeric normalization to `C` fields
(`glue_xbase.cpp:223`), so a character field containing `"0"` would flip from
true to false. Small, real, and must be decided rather than discovered.

The clean version adds a third accessor to `RecordView`
(`get_field_type`), populated in both `make_record_view` and
`make_record_view_raw`, and dispatches on it. Slightly larger, unambiguous, and
gives every future node the type information the AST currently lacks.

**R2. Surface the error in `scan_selector.cpp`.** Read the `err` that is already
being filled and report it instead of `continue`. One line to read it, a few to
route it. Independent of R1 and worth doing regardless.

**R3. Make an unresolvable field name an error, not a false.** Requires an error
channel out of `Expr::eval`, which currently returns a bare `bool`. The callers
already `catch (...)`, so an exception would propagate -- but `scan_selector`
turns a caught exception into `ok = false`, silently excluding the row, so **R3
does not work without R2**. Sequence matters.

**R4. Audit the family.** F1, E2 and A3 are separate call sites with the same
shape. Fixing G1 alone leaves the pattern.

**R5. A gate.** The durable form: no command may discard an error out-parameter
it passed. Approximable by grepping for declared-and-unread error strings at
call sites. Per `PREPUSH_GATE_REFERENCE_V1.md`, "obligations carrying a gate held
83-94 percent compliance; the one without a gate held 33."

## 5a. What was done for G1a (2026-12-23 PT, owner "logical field bug --- yes")

R1's clean form, for logical fields only. `RecordView` had gained
`get_field_type` for other work, so `FieldRef::eval` now asks it: a logical is
true for `T` (or `Y`), false for `F` and for blank, and a stored NULL stays
NULL (taken neither by `ACTIVE` nor by `.NOT. ACTIVE`). One function serves
FOR, WHILE, IF, SET FILTER and SQLSEL, so all of them changed together.

Measured before the fix (cloud Linux, `8f6a613e`): the defect also reached
writes. `REPLACE ... FOR ACTIVE`, `REPLACE ... WHILE ACTIVE`, `SQLSEL UPDATE`
and `SQLSEL DELETE ... WHERE ACTIVE` changed rows holding `F`. `DELETE FOR
ACTIVE` did not: DELETE and RECALL want at least two words after FOR and print
their usage instead. `DELETE FOR ACTIVE .AND. ...` was affected.

Spec `LOGICAL_CONDITION`. `DBASE2_READ` had recorded the wrong count (3 where 2
rows are true) and was corrected.

Left as they were, each a question of its own:

- a character or memo field alone is "not blank" (acceptance 4; graded by K1);
- `ACTIVE = .F.` did not take a blank logical, while `.NOT. ACTIVE` did (now 5d).

## 5b. A number alone means "not zero" (2026-12-23 PT, owner "ok")

The other half of R1. A numeric field (N, F, B, I, Y) standing alone is true
when it is not zero; blank is false and a stored NULL stays NULL. `COUNT FOR
QTY` counted zeros before this. A character `"0"` alone is still "not blank".
Graded by blocks N1 and N2 of `LOGICAL_CONDITION`.

## 5c. Double fields in a condition (2026-12-23 PT, owner "yes")

The record view FOR uses (`glue_xbase.cpp`, `get_field_num`) read every type but
N, D and L as an N of the field's declared decimals. A B (double) field declares
0 by default, and `normalize_for_compare` refuses a fraction there, so 0.5 was
"no number": comparisons fell back to text and arithmetic read 0. Measured
before the fix (cloud Linux; 0.5, 10, -2.75, blank, 1234567.891): `COUNT FOR B =
0.5` answered 0 (1 is right), `COUNT FOR B > 9` answered 1 (2 is right), `COUNT
FOR B * 2 = 1` answered 0 (1 is right).

B, F, I and Y are now read as they are. It reached COUNT, SCAN, LOCATE, SET
FILTER, REPLACE FOR and DELETE FOR. IF, `?`, SQLSEL and the ODBC driver were
right: SQLSEL and the driver use another view, now guarded in
`bindings/odbc/tests/connection_test.cpp`. Spec `DOUBLE_CONDITION`.

Left: a character field that holds a number with a fraction has the same fault
through the same fallback. With C = "10.5", `COUNT FOR C > 9` answers 0 and
SQLSEL answers 1. Queued.

## 5d. A blank logical equals .F. (2026-12-23 PT, owner "ok to do that")

Owner ruling: in the native commands `ACTIVE = .F.` takes a blank, as FoxPro
does; NULL never matches; SQLSEL keeps SQL's reading. So `= .F.` and `<> .F.`
divide the rows between them, and only a NULL row is in neither.

Measured before (cloud Linux, `246a1b6d`), three paths with two answers: the FOR
family passed over a blank; `?` and `.NOT. ACTIVE` read it as `.F.`; `IF` and
`WHILE` compared the stored text with the word, so `IF ACTIVE = .F.` passed over
a blank and `IF ACTIVE = FALSE` was untrue even on a stored `F`.

FOR's record view and IF's chain (`where_eval_shared.hpp`) now share one reader,
`glue::logical_number`: blank, or dBASE's `?`, is 0; a stored NULL is no number.
`sql_to_dottalk_where` can keep `.T.`, `.F.`, TRUE and FALSE unquoted, for IF
only; the older SQL UPDATE and ERASE commands call it as before. No FOR uses an
index lookup on a logical, so there was nothing to align there. SQLSEL and the
ODBC driver compile neither changed file. Spec `BLANK_LOGICAL`.

`IF A = B` between two fields was wrong for a second reason: 5e.

## 5e. IF between two fields (2026-12-23 PT)

`IF A = B` compared the value of A with the text "B": untrue when both held 5,
while `IF A < B` was true. `IF (A = B)` and `IF .NOT. A = B` stopped with an
error. FOR and `?` were right. The cause is in `sql_to_dottalk_where`, which
quotes every bare word and never saw the table. IF, WHILE, UNTIL, WHERE and the
browser filters now tell it which words are fields, and a clause between two
fields goes to FOR's evaluator. Any other bare word is text as before.

No committed .dts or .prg script has an IF, WHILE or UNTIL with a bare word that
is not a logical after `=`, `<` or `>`, so none takes a different branch. Spec
`IF_FIELD_COMPARE`.

The same normalizer also skipped signs and operators: 5f.

## 5f. IF uses FOR's row test (2026-12-23 PT)

IF, WHILE and UNTIL gave three kinds of wrong answer in one day (5d, 5e and this
one: `IF A = -5` true when A is 5, `IF A - 4 = 1` untrue). Prior art: DQ-0208
had already given COUNT, LIST, SCAN and SORT one row test, `RowMatcher`. The IF
adapter now calls it the way LIST does, and so do SIMPLEBROWSER and BROWSE FOR.

Measured, 224 conditions on 4 rows, old IF, new IF, FOR and `?` (cloud Linux):
new IF agrees with FOR on all but four bare words (T, F, Y, N), which IF
reads as logicals, as before, and date arithmetic on a blank date, where one row
that cannot be evaluated makes FOR refuse the whole count. NULL and upper or
lower case answers did not move. One IF costs about 10 microseconds, was 6.

What now says "IF error" instead of answering: a name that is no field, `=<`,
`%`, `^`, a text alone, and `C NOT same`. FOR refuses them too. So did `.5`
without a leading 0, which the old route read as 5; section 5g fixes it.

`where_eval` is left with WHERE's syntax check, WHERECACHE and three helpers
COUNT borrows. Proposed next: move WHERE's check to `RowMatcher` and retire it.
Spec `IF_SHARED_TEST`.

## 5g. A number without its leading zero (2026-12-23 PT)

FoxPro accepts `.5` and `-.5`. Prior art in our own tree: the evaluators behind
`?` and REPLACE already read a dot before a digit as a number. The lexer
under FOR, IF and SQLSEL took everything from one dot to the next as a word, so
`A = .5` said "unknown field '.5'". `Lexer::next()` now uses the same rule. A
dot before a letter is still `.T.`, `.F.`, `.AND.`, `.OR.`, `.NOT.` or `.NULL.`.

Measured (cloud Linux), 42 conditions through IF, COUNT FOR, SQLSEL and `?`,
old against new: every change is from an error to the answer `0.5` gives. `.5.5`,
`..5` and a lone dot are still refused. The ODBC driver and x64base_sqld compile
the same lexer, so they accept `.5` once rebuilt. Spec `LEADING_DOT_NUMBER`.

## 5h. No answer is not the number 0 (2026-12-24 PT, owner "Approve the whole plan")

`A/B` with B = 0 answered 0, and SQLSEL UPDATE and REPLACE saved that 0 over
real data and reported success. `MOD(5,0)` and `CAST('abc' AS INTEGER)` answered
0 too. Our own help for MOD says "Division by zero must be treated as an error."

Owner rulings, from the approval card:

1. Dividing by 0, or MOD by 0, refuses the command and writes nothing.
2. Dividing by a blank gives NULL. A blank passes `B <> 0`, so refusing it would
   defeat the usual guard `B <> 0 AND A/B > 1`.
3. CAST of text that is no number refuses; CAST of a blank gives NULL.
4. NULLIF is added, so `A / NULLIF(B, 0)` is the short guard.
5. VAL("abc") stays 0, as in FoxPro.
6. `DOTTALK_DIV0_ZERO=1` brings the old zero back.

Who relied on the zero (cloud Linux, `f6af80895`, an engine that logs each case):
of 271 registered specs only `XCOL_SQLSEL_AGG` divides by zero (G13, `A / G`),
and `tests/expr/test_expr.cpp` expects `10 / 0` to be 0. Some specs fail in a
bare cloud copy, and scripts kept only on Grimwood were not looked at.

A refusal in the evaluator alone is not enough: tried, REPLACE then stored the
dividend and said "Replaced", and native SUM and AVG skipped the row in silence.

Built 2026-12-24 (step 2), 27 of 33 arms green. `ArithmeticRefusal`
(exact_decimal.hpp) is the family of "no answer" errors; ExactOverflow is one.
A command that catches one must stop. LOCATE and CONTINUE now stop too, where a
row they could not test used to read as no match. A value that is NULL is stored
as NULL by REPLACE, MULTIREP and CALCWRITE, which stored the text of the
expression or refused before. The column copy hands a zero or blank divisor to
the rows. `IIF(B = 0, 0, A/B)` is no guard: IIF works out both answers, and with
a field in its condition it did not work before this either; use CASE.

Step 3, the same day: 33 of 33. CAST to a number type marks its ROUND (or, for
DOUBLE, a COALESCE of one) with `from_cast`; the evaluator checks the operand
there. A blank number field cast to a number is NULL too, not 0.

Step 4, the same day: over ODBC the two are SQLSTATE 22012 and 22018, given in
one place (`refusal_code` in sqlsel_statement.cpp); driver tests Z_S1, Z_S2 and
the SELECT cases of sqlsel_test.cpp. They ship with driver 0.3.12, whose release
is a separate approval.

Steps, one pull request each: the spec `SILENT_ZERO` (0 of 33 arms green when
written); division, MOD and NULLIF; CAST; the ODBC SQLSTATEs and the manuals.

## 5i. A quoted column name is the column (2026-12-24 PT, owner "Approve the fix")

`DELETE FROM T WHERE "SAL" > 250` deleted every row: SQLSEL read `"SAL"` as the
text SAL and compared that with 250. UPDATE did the same, and `SELECT "NAME"`
printed the word NAME. Most SQL tools write column names this way.

Owner rulings, from the approval card:

1. A double-quoted word that is a column of the statement's tables is that column.
2. Otherwise it stays text beside a column (`WHERE MAJOR = "CSCI"`), and in VALUES.
3. With no column beside it, the statement is refused and the word is named.
4. Single quotes are always text. Native commands are unchanged.

SQLite reads quoted words by the same column-else-text rule; PostgreSQL always
reads a name. What changes meaning: text in double quotes that equals a column's
name. One line in the tree's scripts relied on that (SQLSEL_SQL_GAPS, G2), and
its expected answer changed. Scripts kept only on Grimwood were not looked at.

Code: `src/cli/sqlsel_quoted_names.hpp`. Spec: `SQLSEL_QUOTED_COLUMN` (12 row
sets against SQLite, 7 refusals). The ODBC driver gets it with its next version,
a separate approval, and still tells programs not to quote names.

## 6. Not proposed

- No change to logical storage. `T`/`F` on disk is correct and the dotted-form
  stripping is correct.
- No change to `logical_to_num`, `normalize_logical_value`, or the comparison
  path. All three are right.
- No change to the predicate-chain fast path. Not implicated.

## 7. Acceptance

1. `COUNT FOR <logical-field>` equals `COUNT FOR <logical-field> = T`.
2. `COUNT FOR <unknown-field>` reports an error and does not return a count.
3. A `REPLACE` whose RHS fails to evaluate reports the failure and does not
   store blank (F1).
4. Character-field predicate semantics are stated explicitly in a test, whatever
   is decided for the `"0"` case, so the decision is recorded rather than
   implied.
5. `LIST FOR`, `SUM`, and the other selector-backed commands are covered, not
   just `COUNT` -- the defect lives in the shared selector.

## 8. Ties

- **AIF-112** found it. The ledger is the reason it matters.
- **AIF-116** is the same session's other defect and the same shape one layer
  down: a value that could not be trusted, and no gate.
- **AIF-114** (published `SET` options with no implementation) is the
  documentation face of "stated but not enforced".
- `proof.governance.availability_is_not_adoption` -- the registry entry on
  proof failures. This lane is a candidate second entry: **the defect was found
  by an oracle the scribe had openly described as weak**, which is an argument
  about the value of a second opinion even when it is a poor one.

---

Owner `member.derald`. Finder and steward `member.ai.claude.cowork`.
Runtime observations operated host-side by the owner; every source claim
verified against the tree.
