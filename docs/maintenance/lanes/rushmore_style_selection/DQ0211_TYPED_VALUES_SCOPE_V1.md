# DQ-0211 scope: typed values parsed once (V1, 2026-12-21 PT)

Index-assisted selection lane, step 2 of the clarity-first order (owner, 2026-12-20 8:28 PM PT). This is a read-only survey for the owner's scope check. No code has been written. The technique credit stays with Rushmore (the Fox Software development team led by Dr. David Fulton, FoxPro 2.0; later Microsoft).

## What "parsed once" means here

A FOR condition should be turned into a typed program once, before the first row. Each row then only reads field values and compares them. Today that holds for plain comparisons, which is why `COUNT FOR C > 50` takes 0.1 s on 1M rows. It does not hold once a function call appears.

Worked example, `COUNT FOR LEFT(G,2) = "G0"`:
1. Before the scan, `compile_bool_predicate` asks `hoistable_predicate_source` whether the text can be compiled once.
2. That function first runs `expand_value_builtins_in_text`, a TEXT rewriter. It evaluates `LEFT(G,2)` for the CURRENT row and pastes the answer into the text, giving `"G0" = "G0"`.
3. The result depends on the row, so the predicate cannot be hoisted, and the scan falls back to `eval_bool(text)` for EVERY row: rewrite the text, parse it again, evaluate it.
4. The AST already has a `FunctionCall` node, and SQLSEL evaluates `LEFT(G,2)` through it without any rewriting. So the typed path exists. The xBase FOR path just does not use it for functions.

## Measured, 1M rows, cloud Linux (COUNT FOR, whole command including start-up)

| Predicate | Time | Path |
| --- | --- | --- |
| `C > 50`, `A >= 500000`, `G = "G0777"`, `D > CTOD('1995-01-01')`, `NOT A > 5`, `C IN (1,2,3)` | 0.09-0.26 s | compiled once, bound |
| `C BETWEEN 10 AND 20` | 0.79 s | compiled, not bound |
| `RECNO() < 1000` | 0.60 s | compiled, not bound |
| `C > -1` | 1.33 s | compiled, but the unary minus is evaluated on every row and the leaf is not bound (`C > 0-1` takes 0.11 s) |
| `LEFT(G,2) = "G0"`, `"077" $ G`, `UPPER(B) = ...`, `DTOS(D) > ...`, `YEAR(D) = 1995`, `EMPTY(B)`, `BETWEEN(C,10,20)`, `MOD(A,2) = 0` | 2.4-3.9 s | text rewritten and re-parsed every row |
| `!(A > 5)`, `!L` | refused | the lexer has no `!` (FoxPro's NOT); `NOT` and `.NOT.` work (DQ-0224) |

The same function predicates through SQLSEL's typed path: `LEFT(G,2) = 'G0'` 1.45 s, `YEAR(D) = 1995` 1.08 s. SQLSEL's row path costs more per row, but it does no re-parsing.

## Proposed scope (recommendation: all three, one PR each)

1. **Functions in the compiled program (the main item).** When every call in a FOR is one the AST evaluates itself (`FunctionCall`), compile it once and skip the text rewriter. Rows the AST cannot answer keep today's per-row path. Proof: a differential that runs every builtin the rewriter knows, over C/N/F/D/L fields with NULLs, blanks and padding, old path against new, in COUNT, LIST, SCAN, SORT, LOCATE and SUM, identical before shipping, with a switch to the old path (like DOTTALK_CONST_FOLD=0). Risk: the rewriter and the AST may disagree on edge cases (padding, dates as text, numeric text). The differential is there to find those, and any disagreement found gets its own card. This touches `src/cli/expr/value_eval.cpp`, the shared evaluator every command uses, and that is why it needs your scope check. `src/xbase` stays untouched.
2. **Fold a negative literal at compile time.** `-1` becomes one number before the scan, so `C > -1` binds like `C > 50` (expected about 1.3 s -> 0.1 s). This is small and lives in the same file. SQLSEL's seek keeps refusing negative bounds until it is measured separately.
3. **`!` as NOT** (DQ-0224). One lexer rule, as FoxPro has it. It turns a refusal into an answer, so the change is visible: a script that relied on the refusal would now run.

Not in scope: `{^yyyy-mm-dd}` date literals, `INLIST()`, and `%` as modulo. These are language features rather than parsing-once fixes, and today they refuse cleanly.

Held as before (DQ-0213): bitmaps, OR/NOT sets, the stats planner, the vectorized evaluator.
