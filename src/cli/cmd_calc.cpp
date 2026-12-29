// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ===============================
// FILE: src/cli/cmd_calc.cpp
// CALC routes RHS evaluation through xexpr facade.
// Notes:
// - Supports scalar expressions and field-based expressions.
// - Supports CALCWRITE-style assignment when the LHS is a real field.
// - Result printing preserves Bool / Number / String / Date.
// - No-file-open messaging is intentionally not emitted here anymore;
//   whether a no-area expression can evaluate is decided deeper in the
//   expression layer, not by CALC's final fallback.
// ===============================

// @dottalk.usage v1
// owner: DOT|CALC
// command: CALC
// category: expression
// status: supported
// noargs: value
// effect: evaluate
// mutates: none unless assignment targets an open field
// usage-access: CALC USAGE
// summary:
//   Evaluate an xexpr scalar expression and print the result. When the input
//   is an assignment to a real field in the current area, CALC delegates to
//   CALCWRITE for mutation semantics.
//
// usage:
//   CALC USAGE
//   CALC <expr>
//   CALC (<expr>)
//   CALC <field> = <expr>
//
// examples:
//   CALC 1 + 2
//   CALC DATE()
//   CALC UPPER(LNAME)
//   CALC BALANCE = BALANCE + 10
//
// notes:
//   CALC with an empty expression preserves existing behavior and prints .F.
//   CALC prints Bool, Number, String, and Date results.
//   CALC uses xexpr for scalar and field-aware expression evaluation.
//   CALC assignment mutates only when the LHS is a real field in the open area.
//   Field assignment is delegated to CALCWRITE so table-buffer, memo, validation,
//   and direct-write/index semantics stay centralized.
//   CALC expression-only mode is read-only; CALC field-assignment mode is a data mutation path.
//
// risk:
//   evaluates_expression: yes
//   reads_current_record: when expression references fields
//   writes_table_data: only when assignment targets an existing field
//   delegates_to_calcwrite: for field assignment
//   writes_memo: through CALCWRITE when assigning memo fields
//   table_buffer_semantics: through CALCWRITE
//   no_open_area_allowed: for expressions that do not need fields
//
// related:
//   CALCWRITE
//   REPLACE
//   MULTIREP
//   XEXPR
//

#include "cli/cmd_calc.hpp"
#include "cli/expr/fn_custom.hpp"   // AIF-218

#include <cctype>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

#include "xexpr.hpp"
#include "cli/cli_comment.hpp"
#include "cli/command_output.hpp"
#include "cli/expr/exact_decimal.hpp"
#include "xbase.hpp"

// Forward decl (defined in cmd_calcwrite.cpp in your tree)
void cmd_CALCWRITE(xbase::DbArea& area, std::istringstream& args);

namespace {

static inline std::string trim(std::string s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

static std::string strip_outer_parens(std::string s) {
    s = trim(std::move(s));
    for (;;) {
        if (s.size() < 2) return s;
        if (s.front() != '(' || s.back() != ')') return s;

        int depth = 0;
        bool in_s = false, in_d = false;
        bool ok_outer = true;

        for (size_t i = 0; i < s.size(); ++i) {
            const char c = s[i];
            if (c == '"' && !in_s) { in_d = !in_d; continue; }
            if (c == '\'' && !in_d) { in_s = !in_s; continue; }
            if (in_s || in_d) continue;
            if (c == '(') ++depth;
            else if (c == ')') --depth;
            if (depth == 0 && i != s.size() - 1) {
                ok_outer = false;
                break;
            }
        }

        if (!ok_outer || depth != 0) return s;
        s = trim(s.substr(1, s.size() - 2));
    }
}

static std::string up(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}


static bool is_calc_usage_request(std::string raw) {
    std::string t = up(trim(std::move(raw)));

    // Dispatch normally passes only the tail ("USAGE"), but accept full raw
    // input too ("CALC USAGE") for robustness.
    if (t.rfind("CALC ", 0) == 0) {
        t = trim(t.substr(5));
    }

    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_calc_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::CalcUsageText);
}


static bool parse_assign(const std::string& src, std::string& lhs, std::string& rhs) {
    bool in_s = false, in_d = false;
    int depth = 0;

    for (size_t i = 0; i < src.size(); ++i) {
        const char c = src[i];

        if (c == '"' && !in_s) { in_d = !in_d; continue; }
        if (c == '\'' && !in_d) { in_s = !in_s; continue; }
        if (in_s || in_d) continue;

        if (c == '(') { ++depth; continue; }
        if (c == ')') { if (depth > 0) --depth; continue; }

        if (depth == 0 && c == '=') {
            const char prev = (i > 0) ? src[i - 1] : ' ';
            const char next = (i + 1 < src.size()) ? src[i + 1] : ' ';
            if (prev == '<' || prev == '>' || prev == '!' || prev == '=' || next == '=') continue;

            lhs = trim(src.substr(0, i));
            rhs = trim(src.substr(i + 1));
            return !lhs.empty() && !rhs.empty();
        }
    }

    return false;
}

static int field_index_ci(xbase::DbArea& area, const std::string& name) {
    const std::string want = up(trim(name));
    if (want.empty()) return -1;

    const auto defs = area.fields();
    for (size_t i = 0; i < defs.size(); ++i) {
        std::string got = defs[i].name;
        for (char& c : got) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (got == want) return static_cast<int>(i) + 1;
    }
    return -1;
}

static std::string format_number(double v) {
    const double iv = std::floor(v);
    if (std::fabs(v - iv) < 1e-9) {
        std::ostringstream o;
        o.imbue(std::locale::classic());   // AIF-031: no thousands grouping
        o << static_cast<long long>(iv);
        return o.str();
    }

    std::ostringstream o;
    o.imbue(std::locale::classic());       // AIF-031: no thousands grouping
    o << std::fixed << std::setprecision(10) << v;
    std::string s = o.str();

    while (!s.empty() && s.find('.') != std::string::npos && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();

    return s.empty() ? "0" : s;
}

} // namespace

void cmd_CALC(xbase::DbArea& area, std::istringstream& args) {
    std::string expr;
    std::getline(args, expr);
    expr = cliutil::strip_inline_comments(trim(expr));

    if (is_calc_usage_request(expr)) {
        print_calc_usage();
        return;
    }

    if (expr.empty()) {
        cli::cmdout::print_line(".F.");
        return;
    }

    expr = strip_outer_parens(expr);

    std::string lhs, rhs;
    if (parse_assign(expr, lhs, rhs) && area.isOpen() && field_index_ci(area, lhs) > 0) {
        std::istringstream pass(lhs + " = " + rhs);
        cmd_CALCWRITE(area, pass);
        return;
    }

    xexpr::EvalContext ctx;
    ctx.area = area.isOpen() ? &area : nullptr;

    dottalk::expr::UserCallScope user_calls(true);   // AIF-218 sec. 9; the CALCWRITE form above stays refused
    const xexpr::Value ev = xexpr::evaluate_expression(expr, ctx);
    if (dottalk::expr::user_call_suspended()) return;   // the executor resumes this line

    switch (ev.kind()) {
        case xexpr::ValueKind::Bool:
            cli::cmdout::print_line(ev.as_bool() ? ".T." : ".F.");
            return;

        case xexpr::ValueKind::Number:
            cli::cmdout::print_line(ev.exact_digits().empty() ? format_number(ev.as_number()) : ev.exact_digits());
            return;

        case xexpr::ValueKind::String:
            cli::cmdout::print_line(ev.as_string());
            return;

        case xexpr::ValueKind::Date:
            cli::cmdout::print_line(std::to_string(ev.as_date8()));
            return;

        case xexpr::ValueKind::Error:
            if (ev.has_no_answer()) {   // DQ-0235 rule 6, AIF-117
                cli::cmdout::print_line("CALC: " + ev.error_message());
                return;
            }
            // Preserve CALC's prior quiet-failure behavior for now.
            // xexpr carries the diagnostic for later command-level reporting.
            cli::cmdout::print_line(".F.");
            return;

        case xexpr::ValueKind::None:
        default:
            cli::cmdout::print_line(".F.");
            return;
    }
}
