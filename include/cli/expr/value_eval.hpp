// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace xbase { class DbArea; }

namespace dottalk::expr {

// Forward declarations from your existing expr headers
struct Expr;
struct RecordView;

struct EvalValue {
    enum Kind { K_None, K_Number, K_String, K_Bool, K_Date } kind = K_None;

    double      number = 0.0;
    std::string text;
    bool        tf = false;
    std::int32_t date8 = 0;   // YYYYMMDD
    bool        refused = false;  // K_None because the calculation has no answer (ArithmeticRefusal)
    bool        is_null = false;  // K_None because the value was SQL NULL (R5, 2026-12-19 PT)
    // DQ-0235 step 4: an exact K_Number's own digits; `number` is the double
    // nearest them. Empty for a floating-point result.
    std::string digits;
};

// Evaluate a compiled program (no parsing/compiling here)
EvalValue eval_compiled_program(const Expr* prog, const RecordView& rv);

// Compile a WHERE-style expression to an AST program (moves out the program)
bool compile_where_program(const std::string& exprText,
                           std::unique_ptr<Expr>& programOut,
                           std::string* errOut = nullptr);

// Evaluate a “string value-expr” subset (field refs + string builtins + literals)
// This is the same fallback behavior CALC uses when the generic compiler can’t handle it.
bool eval_string_value_expr(xbase::DbArea& A,
                            const std::string& exprText,
                            std::string& out);

// Full pipeline (mirrors CALC):
// 1) predicate_chain fast path (boolean chains)
// 2) compile_where(...) + eval_compiled_program(...)
 // 3) eval_string_value_expr(...) fallback (string builtins/field refs)
// Returns typed value (bool/number/string/date) or K_None on failure.
EvalValue eval_any(xbase::DbArea& A,
                   const std::string& exprText,
                   std::string* errOut = nullptr);

// Boolean helper (FOR/WHILE):
// Accepts boolean results; also treats numeric as truthy (non-zero).
// `refused`: set true when it failed because a calculation has no answer
// (ArithmeticRefusal), which no command may read as "no match".
bool eval_bool(xbase::DbArea& A,
               const std::string& exprText,
               bool& out,
               std::string* errOut = nullptr,
               bool* refused = nullptr);

// --- Compile-once predicate (scan-evaluator optimization lane, M1) -----------
// A boolean predicate compiled ONCE for repeated per-row evaluation across a
// scan, so the parse/compile pipeline (text expansion, date folding, AST build)
// is not re-run for every record -- that per-row recompile was the dominant scan
// cost. For any predicate that cannot be safely hoisted -- a DotScript/memvar
// predicate ($name / {..}), or any expression whose text preprocessing is not a
// record-independent no-op -- it transparently falls back to per-row eval_bool,
// so results are identical to eval_bool for every input. Build once with
// compile_bool_predicate; evaluate per row with eval_bool_compiled against the
// area's CURRENT record (move the cursor between calls). CompiledPredicate is
// opaque; hold it by the returned shared_ptr.
struct CompiledPredicate;

// allow_raw: when true and the predicate is safely hoistable, the compiled
// predicate is bound to a selective-decode (readCurrentRaw) record view -- the
// caller MUST then advance rows with DbArea::readCurrentRaw() instead of
// readCurrent(). Query compiled_predicate_uses_raw() to find out which view was
// bound (a fallback predicate always uses the normal full-decode path). Only
// pass allow_raw=true when no persistent SET FILTER is active (the filter needs
// the fully decoded record).
std::shared_ptr<CompiledPredicate>
compile_bool_predicate(xbase::DbArea& A, const std::string& exprText,
                       bool allow_raw = false);

// True when the compiled predicate was bound to the selective-decode raw view
// (so the caller must use readCurrentRaw()). False for the fallback/full path.
bool compiled_predicate_uses_raw(const CompiledPredicate& cp);

// Columnar lane C0b (2026-12-18 PT): the compiled program of a predicate bound
// to the selective-decode (raw) view, or nullptr (fallback, full-decode view,
// or nothing compiled). Read-only; cli::expr::bind_predicate uses it.
const Expr* compiled_predicate_raw_program(const CompiledPredicate& cp);

bool eval_bool_compiled(CompiledPredicate& cp,
                        xbase::DbArea& A,
                        bool& out,
                        std::string* errOut = nullptr);

// --- Unknown-name check (2026-12-12, owner card "A + B + C", part C) --------
// The first field name in a FOR/WHILE predicate or SUM-style value that the
// area has no field for, found ONCE before a scan reads any row -- so
// `COUNT FOR NOSUCH + 1 > 0` refuses instead of counting every row, and
// `COUNT FOR NOSUCH > 0` refuses instead of printing 0. It asks the same
// record view the scan evaluates with, so RECNO, DELETED, EOF and every name
// a row answers to today still read. Empty when every name is known, and for
// a predicate the scan does not compile up front (a $memvar / {..} bridge, or
// text the preprocessor rewrites): those keep their per-row behavior.
std::optional<std::string> unknown_name_for_area(xbase::DbArea& A, const Expr* program);
std::optional<std::string> unknown_name_in_predicate(xbase::DbArea& A, const std::string& exprText);
// DQ-0212 plan report: why a compiled predicate runs per row (empty when it
// was compiled once).
std::string compiled_predicate_per_row_reason(const CompiledPredicate& cp);
std::optional<std::string> compiled_predicate_unknown_name(const CompiledPredicate& cp);

} // namespace dottalk::expr
