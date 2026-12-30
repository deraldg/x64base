// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "shell_bool_eval_adapter.hpp"

#include <cctype>
#include <cmath>
#include <exception>
#include <iostream>
#include <string>
#include <variant>

#include "xbase.hpp"
#include "cli/scan_selector.hpp"

#include "cli/expr/line_parse_utils.hpp"
#include "cli/expr/normalize_where.hpp"

// Centralize DotScript memory-variable / array predicates on the house expression
// evaluator via the one shared bridge (AIF-041 / AIF-037 Rule of Three) -- the same bridge
// the scan/filter path (predx::eval_expr) uses.
#include "cli/expr/dotscript_predicate_bridge.hpp"

// These are provided by the shell control-flow module.
extern "C" void while_set_condition_eval(bool(*)(xbase::DbArea&, const std::string&));
extern "C" void until_set_condition_eval(bool(*)(xbase::DbArea&, const std::string&));

namespace {

static ShellAstBoolEval g_injected_eval = nullptr;

static bool quick_literals_ci(const std::string& s, bool& out)
{
    auto up = [](char c) { return char(std::toupper(static_cast<unsigned char>(c))); };

    size_t i = 0;
    size_t j = s.size();
    while (i < j && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    while (j > i && std::isspace(static_cast<unsigned char>(s[j - 1]))) --j;
    if (i >= j) return false;

    std::string U;
    U.reserve(j - i);
    for (size_t k = i; k < j; ++k) U.push_back(up(s[k]));

    if (U == ".T." || U == "T" || U == "TRUE" || U == "1" || U == "Y") {
        out = true;
        return true;
    }
    if (U == ".F." || U == "F" || U == "FALSE" || U == "0" || U == "N") {
        out = false;
        return true;
    }
    return false;
}

static bool where_boolean_eval(xbase::DbArea& area,
                               const std::string& expr,
                               bool* result,
                               std::string* err)
{
    if (!result) {
        if (err) *err = "null result pointer";
        return false;
    }

    *result = false;

    // --- fast literal path ---
    bool lit = false;
    if (quick_literals_ci(expr, lit)) {
        *result = lit;
        if (err) err->clear();
        return true;
    }

    try {
        // The row test COUNT, LIST, SCAN and SORT use (DQ-0208), called as LIST
        // calls it. IF had an evaluator of its own, which dropped minus signs
        // and arithmetic and read a field on the right as text (AIF-117).
        const std::string text = normalize_unquoted_rhs_literals(area, strip_line_comments(expr));
        cli::scan::RowMatcher match(area, text);
        *result = match.test(area);
        if (match.eval_error_rows() != 0) {
            *result = false;
            if (err) *err = match.eval_error();
            return false;
        }
        if (err) err->clear();
        return true;

    } catch (const std::exception& e) {
        if (err) *err = e.what();
        return false;
    } catch (...) {
        if (err) *err = "evaluation failed";
        return false;
    }
}

static bool shell_boolean_eval_bridge(xbase::DbArea& area, const std::string& expr)
{
    bool result = false;
    std::string err;

    if (!shell_eval_bool_expr(area, expr, &result, &err)) {
        std::cout << "LOOP CONDITION ERROR: "
                  << (err.empty() ? "evaluation failed" : err) << "\n";
        return false;
    }

    return result;
}

} // namespace

void shell_set_ast_boolean_evaluator(ShellAstBoolEval fn)
{
    g_injected_eval = fn;
}

bool shell_eval_bool_expr(xbase::DbArea& area,
                          const std::string& expr,
                          bool* result,
                          std::string* err)
{
    if (!result) {
        if (err) *err = "null result pointer";
        return false;
    }

    *result = false;

    // --- Expression-path convergence (AIF-041): DotScript memvar / array predicates ---
    // `$name`, `$a[n]`, and `{...}` are resolved by the one shared house evaluator (the
    // same bridge the display path and the scan/filter path use), ahead of both the
    // injected AST evaluator and the WHERE engine. Field-only / `$`-containment predicates
    // never match the bridge, so their behavior is unchanged; a DotScript predicate the
    // house evaluator cannot handle falls through to the normal path -- no regression.
    if (const std::string call = dottalk::expr::user_call_in(expr); !call.empty()) {   // AIF-218 FQ3
        const std::string why = dottalk::expr::refuse_user_call(call, "a WHILE or UNTIL condition");
        if (err) *err = why;
        return false;
    }
    if (dottalk::dotscript::try_eval_dotscript_predicate(area, expr, *result)) {
        if (err) err->clear();
        return true;
    }

    if (g_injected_eval) {
        return g_injected_eval(area, expr, result, err);
    }

    return where_boolean_eval(area, expr, result, err);
}

void shell_eval_register_for_loops()
{
    while_set_condition_eval(&shell_boolean_eval_bridge);
    until_set_condition_eval(&shell_boolean_eval_bridge);
}