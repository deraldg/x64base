// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/expr/value_eval.cpp
#include "cli/expr/value_eval.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "xbase.hpp"

// IMPORTANT: compile_where lives here
#include "cli/expr/api.hpp"

#include "cli/expr/ast.hpp"
#include "cli/expr/exact_decimal.hpp"
#include "cli/expr/fn_date.hpp"
#include "cli/expr/fn_string.hpp"
#include "cli/expr/fn_numeric.hpp"
#include "cli/expr/fn_error.hpp"
#include "cli/expr/fn_custom.hpp"                     // RUNTIME_DEF_FAMILY runtime custom fns
#include "cli/expr/glue_xbase.hpp"
#include "cli/expr/dotscript_predicate_bridge.hpp"   // AIF-041 scan/filter $name convergence

// value_eval.cpp is in src/cli/expr/, predicate_chain.hpp is in src/cli/
#include "../predicate_chain.hpp"

namespace {

// -------------------- tiny text helpers --------------------

static inline std::string ltrim(std::string s) {
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}

static inline std::string rtrim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

static inline std::string trim(std::string s) { return rtrim(ltrim(std::move(s))); }

static inline std::string up(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

static int resolve_field_index_by_name_ci(const xbase::DbArea& A, const std::string& nameIn) {
    const std::string want = up(trim(nameIn));
    const auto F = A.fields();
    for (int i = 0; i < static_cast<int>(F.size()); ++i) {
        if (up(trim(F[static_cast<size_t>(i)].name)) == want) return i + 1; // 1-based
    }
    return -1;
}

static std::optional<bool> try_eval_predicate_chain_fast(const xbase::DbArea& A, const std::string& src) {
    bool out = false;
    std::string err;
    if (!::try_eval_predicate_chain(A, src, out, &err)) return std::nullopt;
    return out;
}

static bool predicate_chain_fast_allowed(const std::string& src) {
    // Only allow the predicate-chain shortcut for simple WHERE-style predicates.
    // Complex expressions (parens, arithmetic, quotes, function calls) must go through compile_where.
    for (char c : src) {
        if (c == '"' || c == '\'' || c == '(' || c == ')' || c == ',' || c == '+' || c == '*' || c == '/')
            return false;
    }
    // '-' usually indicates arithmetic (or unary minus); keep it on the slow path.
    if (src.find('-') != std::string::npos) return false;
    return true;
}

// -------------------- "value-expr to string" subset --------------------
// Field refs + literals + string/date/numeric builtins. No arithmetic operators.
//
// AIF-120 R115. Because this subset has NO operators, its lexer stops at the
// first character it does not know -- and `+` is one of them. It used to stop
// SILENTLY and append End, so a truncated token stream was indistinguishable
// from a complete one and at_end() reported true on a PREFIX. eval_any() then
// returned that prefix as the value of the WHOLE expression, which is why
// `? "TAG:[" + RECNO() + "]"` printed `TAG:[` -- no closing bracket, no error
// and no failure. Measured 2026-08-22 (probe 2 Q2/Q3/Q5/Q6/Q11/Q12/Q13).
//
// This is AIF-074 ED-01b one evaluator over. api.cpp:16-27 describes the same
// shape it closed there: a predicate whose valid PREFIX parsed was accepted
// and its remainder discarded without a word. The lexer now REPORTS that it
// stopped early and every caller refuses the parse, so the class is closed on
// this path too.

struct Tok {
    enum Kind { Ident, Number, String, LParen, RParen, Comma, End } kind{};
    std::string text;
};

static bool is_ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}
static bool is_ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

static std::vector<Tok> lex_value_expr(const std::string& src,
                                       bool* stopped_early = nullptr) {
    if (stopped_early) *stopped_early = false;
    std::vector<Tok> out;
    out.reserve(src.size() / 2 + 8);

    auto skip_ws = [&](size_t& i) {
        while (i < src.size() && std::isspace(static_cast<unsigned char>(src[i]))) ++i;
    };

    for (size_t i = 0; i < src.size();) {
        skip_ws(i);
        if (i >= src.size()) break;

        const char c = src[i];

        if (c == '(') { out.push_back({Tok::LParen, "("}); ++i; continue; }
        if (c == ')') { out.push_back({Tok::RParen, ")"}); ++i; continue; }
        if (c == ',') { out.push_back({Tok::Comma, ","}); ++i; continue; }

        if (c == '\'' || c == '"') {
            const char q = c;
            ++i;
            std::string s;
            while (i < src.size()) {
                char d = src[i++];
                if (d == q) {
                    if (i < src.size() && src[i] == q) { s.push_back(q); ++i; continue; }
                    break;
                }
                s.push_back(d);
            }
            out.push_back({Tok::String, std::move(s)});
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(c)) ||
            (c == '.' && i + 1 < src.size() && std::isdigit(static_cast<unsigned char>(src[i + 1])))) {
            size_t j = i;
            bool dot = false;
            while (j < src.size()) {
                const char d = src[j];
                if (std::isdigit(static_cast<unsigned char>(d))) { ++j; continue; }
                if (d == '.' && !dot) { dot = true; ++j; continue; }
                break;
            }
            out.push_back({Tok::Number, src.substr(i, j - i)});
            i = j;
            continue;
        }

        if (is_ident_start(c)) {
            size_t j = i + 1;
            while (j < src.size() && is_ident_char(src[j])) ++j;
            out.push_back({Tok::Ident, src.substr(i, j - i)});
            i = j;
            continue;
        }

        // Unknown character. Report it: what follows is a PREFIX of the input,
        // and the End pushed below is about to make it look complete.
        if (stopped_early) *stopped_early = true;
        break;
    }

    out.push_back({Tok::End, ""});
    return out;
}

class ValueParser {
public:
    ValueParser(xbase::DbArea& A, const std::vector<Tok>& t) : area_(A), toks_(t) {}

    bool parse_expr(std::string& out) { return parse_primary(out); }
    bool at_end() const { return peek().kind == Tok::End; }

private:
    xbase::DbArea& area_;
    const std::vector<Tok>& toks_;
    size_t pos_{0};

    const Tok& peek() const { return toks_[pos_]; }

    bool accept(Tok::Kind k) {
        if (peek().kind == k) { ++pos_; return true; }
        return false;
    }

    bool expect(Tok::Kind k) { return accept(k); }

    bool parse_primary(std::string& out) {
        const Tok& t = peek();

        if (t.kind == Tok::String || t.kind == Tok::Number) {
            out = t.text;
            ++pos_;
            return true;
        }

        if (t.kind == Tok::Ident) {
            std::string ident = t.text;
            ++pos_;

            if (accept(Tok::LParen)) {
                std::vector<std::string> args;
                if (!accept(Tok::RParen)) {
                    while (true) {
                        std::string a;
                        if (!parse_expr(a)) return false;
                        args.push_back(a);
                        if (accept(Tok::Comma)) continue;
                        if (!expect(Tok::RParen)) return false;
                        break;
                    }
                }

                const std::string fn = up(ident);

                // string fns
                {
                    const auto* specs = dottalk::expr::string_fn_specs();
                    const std::size_t n = dottalk::expr::string_fn_specs_count();

                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& s = specs[i];
                        if (fn == s.name) {
                            const int argc = static_cast<int>(args.size());
                            if (argc < s.minArgs || argc > s.maxArgs) return false;
                            out = s.fn(args);
                            return true;
                        }
                    }
                }

                // date fns
                {
                    const auto* specs = dottalk::expr::date_fn_specs();
                    const std::size_t n = dottalk::expr::date_fn_specs_count();

                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& s = specs[i];
                        if (fn == s.name) {
                            const int argc = static_cast<int>(args.size());
                            if (argc < s.minArgs || argc > s.maxArgs) return false;
                            out = s.fn(args);
                            return true;
                        }
                    }
                }

                // numeric fns
                {
                    const auto* specs = dottalk::expr::numeric_fn_specs();
                    const std::size_t n = dottalk::expr::numeric_fn_specs_count();

                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& s = specs[i];
                        if (fn == s.name) {
                            const int argc = static_cast<int>(args.size());
                            if (argc < s.minArgs || argc > s.maxArgs) return false;
                            out = s.fn(args);
                            return true;
                        }
                    }
                }

                // error probe fns (AIF-219 M5)
                {
                    const auto* specs = dottalk::expr::error_fn_specs();
                    const std::size_t n = dottalk::expr::error_fn_specs_count();

                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& s = specs[i];
                        if (fn == s.name) {
                            const int argc = static_cast<int>(args.size());
                            if (argc < s.minArgs || argc > s.maxArgs) return false;
                            out = s.fn(args);
                            return true;
                        }
                    }
                }

                // custom fns (runtime-registered -- RUNTIME_DEF_FAMILY lane)
                if (const auto* c = dottalk::expr::find_custom_fn(fn)) {
                    const int argc = static_cast<int>(args.size());
                    if (argc < c->minArgs || argc > c->maxArgs) return false;
                    out = c->eval(args);
                    return true;
                }

                return false;
            }

            // field reference?
            int fld = resolve_field_index_by_name_ci(area_, ident);
            if (fld > 0) {
                try { out = area_.get(fld); }
                catch (...) { out.clear(); }
                return true;
            }

            // bare identifier => literal text
            out = ident;
            return true;
        }

        return false;
    }
};

// ------------------------------------------------------------
// Builtin expansion + constant date algebra folding helpers
// ------------------------------------------------------------

struct FnCallSpan {
    size_t start = 0;
    size_t end   = 0; // inclusive
    int    depth = 0;
    std::string nameUpper;
};

static bool is_known_value_fn_upper(const std::string& nameUpper) {
    const auto* s = dottalk::expr::string_fn_specs();
    for (int i = 0; i < static_cast<int>(dottalk::expr::string_fn_specs_count()); ++i) {
        if (nameUpper == s[i].name) return true;
    }

    const auto* d = dottalk::expr::date_fn_specs();
    for (int i = 0; i < static_cast<int>(dottalk::expr::date_fn_specs_count()); ++i) {
        if (nameUpper == d[i].name) return true;
    }

    const auto* n = dottalk::expr::numeric_fn_specs();
    for (int i = 0; i < static_cast<int>(dottalk::expr::numeric_fn_specs_count()); ++i) {
        if (nameUpper == n[i].name) return true;
    }

    const auto* e = dottalk::expr::error_fn_specs();
    for (int i = 0; i < static_cast<int>(dottalk::expr::error_fn_specs_count()); ++i) {
        if (nameUpper == e[i].name) return true;
    }

    if (dottalk::expr::find_custom_fn(nameUpper)) return true;

    return false;
}

static bool is_numeric_literal(const std::string& s) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '+' || s[0] == '-') i = 1;
    bool any = false;
    bool dot = false;
    for (; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (std::isdigit(c)) { any = true; continue; }
        if (c == '.' && !dot) { dot = true; continue; }
        return false;
    }
    return any;
}

static std::string quote_for_expr(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 2);
    out.push_back('"');
    for (char ch : raw) {
        if (ch == '\\' || ch == '"') out.push_back('\\');
        out.push_back(ch);
    }
    out.push_back('"');
    return out;
}

static std::vector<FnCallSpan> find_value_fn_calls(const std::string& s) {
    std::vector<FnCallSpan> calls;

    bool in_dq = false;
    bool in_sq = false;
    int depth = 0;

    for (size_t i = 0; i < s.size();) {
        const char c = s[i];

        // quote state
        if (in_dq) {
            if (c == '\\' && i + 1 < s.size()) { i += 2; continue; }
            if (c == '"') in_dq = false;
            ++i;
            continue;
        }
        if (in_sq) {
            if (c == '\\' && i + 1 < s.size()) { i += 2; continue; }
            if (c == '\'') in_sq = false;
            ++i;
            continue;
        }
        if (c == '"') { in_dq = true; ++i; continue; }
        if (c == '\'') { in_sq = true; ++i; continue; }

        // depth tracking for surrounding parens
        if (c == '(') { ++depth; ++i; continue; }
        if (c == ')') { if (depth > 0) --depth; ++i; continue; }

        // identifier -> possible call
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            const size_t start = i;
            size_t j = i + 1;
            while (j < s.size()) {
                const char cj = s[j];
                if (std::isalnum(static_cast<unsigned char>(cj)) || cj == '_') ++j;
                else break;
            }
            const std::string ident = s.substr(start, j - start);

            // skip ws before '('
            size_t k = j;
            while (k < s.size() && std::isspace(static_cast<unsigned char>(s[k]))) ++k;

            if (k < s.size() && s[k] == '(') {
                const size_t open = k;

                // find matching ')', respecting quotes and nested parens
                int p = 1;
                bool dq = false;
                bool sq = false;
                size_t t = open + 1;
                for (; t < s.size(); ++t) {
                    const char ct = s[t];

                    if (dq) {
                        if (ct == '\\' && t + 1 < s.size()) { ++t; continue; }
                        if (ct == '"') dq = false;
                        continue;
                    }
                    if (sq) {
                        if (ct == '\\' && t + 1 < s.size()) { ++t; continue; }
                        if (ct == '\'') sq = false;
                        continue;
                    }

                    if (ct == '"') { dq = true; continue; }
                    if (ct == '\'') { sq = true; continue; }

                    if (ct == '(') ++p;
                    else if (ct == ')') {
                        --p;
                        if (p == 0) break;
                    }
                }

                if (p == 0) {
                    calls.push_back(FnCallSpan{ start, t, depth, up(ident) });
                    i = t + 1;
                    continue;
                }
            }

            i = j;
            continue;
        }

        ++i;
    }

    return calls;
}

static bool call_date_builtin_upper(const std::string& nameUpper,
                                   const std::vector<std::string>& argv,
                                   std::string& out) {
    const auto* specs = dottalk::expr::date_fn_specs();
    const std::size_t n = dottalk::expr::date_fn_specs_count();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& s = specs[i];
        if (nameUpper == s.name) {
            const int argc = static_cast<int>(argv.size());
            if (argc < s.minArgs || argc > s.maxArgs) return false;
            try {
                out = s.fn(argv);
                return true;
            } catch (...) {
                return false;
            }
        }
    }
    return false;
}

static std::string expand_value_builtins_in_text(xbase::DbArea& A, const std::string& exprText) {
    std::string s = exprText;

    // Iteratively expand deepest calls first (handles nesting).
    for (int iter = 0; iter < 16; ++iter) {
        const auto calls = find_value_fn_calls(s);

        std::vector<FnCallSpan> known;
        known.reserve(calls.size());
        int maxDepth = -1;

        for (const auto& c : calls) {
            if (!is_known_value_fn_upper(c.nameUpper)) continue;
            known.push_back(c);
            if (c.depth > maxDepth) maxDepth = c.depth;
        }

        if (known.empty()) break;

        std::vector<FnCallSpan> deepest;
        deepest.reserve(known.size());
        for (const auto& c : known) {
            if (c.depth == maxDepth) deepest.push_back(c);
        }
        if (deepest.empty()) break;

        // Replace from end so indices stay valid for disjoint spans.
        std::sort(deepest.begin(), deepest.end(),
                  [](const FnCallSpan& a, const FnCallSpan& b) { return a.start > b.start; });

        bool changed = false;

        for (const auto& c : deepest) {
            if (c.start >= s.size() || c.end >= s.size() || c.end < c.start) continue;

            const size_t len = c.end - c.start + 1;
            const std::string callText = s.substr(c.start, len);

            std::string out;
            // A MOD(x, 0) or a NULL stays a call: only the compiled expression
            // knows whether this row reaches it (B <> 0 AND MOD(A, B) = 0).
            try {
                if (!dottalk::expr::eval_string_value_expr(A, callText, out)) continue;
            } catch (const dottalk::expr::ArithmeticRefusal&) {
                continue;
            } catch (const dottalk::expr::SqlNull&) {
                continue;
            }

            const std::string out_upper = up(trim(out));
            const bool logical_literal = out_upper == ".T." || out_upper == ".F." ||
                                         out_upper == "TRUE" || out_upper == "FALSE";
            const std::string literal = (is_numeric_literal(out) || logical_literal)
                                      ? out : quote_for_expr(out);
            s.replace(c.start, len, literal);
            changed = true;
        }

        if (!changed) break;
    }

    return s;
}

// Fold constant date algebra like:
//   20000101 + 30
//   20000101 - 1
// into DATEADD results so comparisons behave as date arithmetic, not numeric arithmetic.
static std::string fold_constant_date_algebra_in_text(xbase::DbArea& A, const std::string& exprText) {
    std::string s = exprText;

    auto is_digit = [](unsigned char ch) { return std::isdigit(ch) != 0; };
    auto is_space = [](unsigned char ch) { return std::isspace(ch) != 0; };

    auto skip_ws = [&](size_t pos) {
        while (pos < s.size() && is_space(static_cast<unsigned char>(s[pos]))) ++pos;
        return pos;
    };

    for (int iter = 0; iter < 32; ++iter) {
        bool changed = false;
        bool in_sq = false;
        bool in_dq = false;
        bool esc = false;

        for (size_t i = 0; i < s.size(); ++i) {
            const char c = s[i];

            // Track quotes so we don't rewrite inside string literals.
            if (esc) { esc = false; continue; }
            if (c == '\\') { esc = true; continue; }
            if (in_dq) { if (c == '"') in_dq = false; continue; }
            if (in_sq) { if (c == '\'') in_sq = false; continue; }
            if (c == '"') { in_dq = true; continue; }
            if (c == '\'') { in_sq = true; continue; }

            if (!is_digit(static_cast<unsigned char>(c))) continue;

            // LHS: exactly 8 digits (date8)
            size_t j = i;
            while (j < s.size() && is_digit(static_cast<unsigned char>(s[j]))) ++j;
            const size_t lhs_len = j - i;
            if (lhs_len != 8) { i = j; continue; }

            // boundary check
            if (i > 0 && is_digit(static_cast<unsigned char>(s[i - 1]))) { i = j; continue; }
            if (j < s.size() && is_digit(static_cast<unsigned char>(s[j]))) { i = j; continue; }

            size_t k = skip_ws(j);
            if (k >= s.size() || (s[k] != '+' && s[k] != '-')) { i = j; continue; }
            const char op = s[k];

            size_t r0 = skip_ws(k + 1);
            if (r0 >= s.size() || !is_digit(static_cast<unsigned char>(s[r0]))) { i = j; continue; }

            size_t r1 = r0;
            while (r1 < s.size() && is_digit(static_cast<unsigned char>(s[r1]))) ++r1;
            const size_t rhs_len = r1 - r0;

            const std::string lhs_date8 = s.substr(i, 8);
            const std::string rhs_token = s.substr(r0, rhs_len);

            // date + int  OR  date - int
            if (rhs_len >= 1 && rhs_len <= 10) {
                long long days = 0;
                try { days = std::stoll(rhs_token); }
                catch (...) { i = r1; continue; }

                if (op == '-') days = -days;

                std::string out;
                if (!call_date_builtin_upper("DATEADD", { lhs_date8, std::to_string(days) }, out)) {
                    i = r1; continue;
                }

                // Replace the whole "YYYYMMDD <op> N" span with computed date8 (numeric literal)
                s.replace(i, r1 - i, out);
                changed = true;
                break;
            }

            // date - date => datediff
            if (op == '-' && rhs_len == 8) {
                std::string out;
                if (!call_date_builtin_upper("DATEDIFF", { lhs_date8, rhs_token }, out)) {
                    i = r1; continue;
                }
                s.replace(i, r1 - i, out);
                changed = true;
                break;
            }

            i = r1;
        }

        if (!changed) break;
    }

    (void)A; // reserved: A may be used for future field-aware rewrites
    return s;
}

// --- Constant-call hoisting (columnar lane C0d, DQ-0113) ---------------------
// compile_bool_predicate compiles a FOR condition once only when the text
// preprocessing above is a no-op, because an expanded call such as UPPER(NAME)
// has a different value on every row. A call whose arguments are literals and
// whose function always gives the same answer for the same input -- such as
// CTOD("1995-01-01") -- expands to the same text on every row, so the per-row
// path rebuilds identical text each time. These helpers prove that case.
//
// The list is an ALLOW-list on purpose: random, file and user-defined
// functions are absent, and a function added later stays per row until it is
// added here. Clock functions are listed separately (C0e, once per scan). SET DATE / CENTURY / DECIMALS cannot change during one scan.
static bool clock_snapshot_disabled() {
    const char* v = std::getenv("DOTTALK_CLOCK_SNAPSHOT");
    return v && std::string(v) == "0";
}

static bool is_constant_foldable_fn_upper(const std::string& nameUpper) {
    static const char* const kFoldable[] = {
        // date (fn_date.cpp); the clock functions are kClock below
        "CTOD", "DTOC", "DTOS", "DAY", "DOW", "MONTH", "YEAR", "CDOW", "CMONTH",
        "GOMONTH", "DATEADD", "DATEDIFF",
        // string (fn_string.cpp): not FILE/FILETOBLOB/BLOBTOFILE
        "UPPER", "LOWER", "ALLTRIM", "LTRIM", "RTRIM", "TRIM", "LEFT", "RIGHT",
        "SUBSTR", "LEN", "LENGTH", "OCTET_LENGTH", "CONCAT", "STRCAT", "EMPTY",
        "SHA256", "SOUNDEX", "AT", "RAT", "STRTRAN", "CHRTRAN", "STUFF", "PADL",
        "PADR", "PADC", "PROPER", "CHR", "ASC", "SPACE", "REPLICATE", "VAL", "STR",
        "TRANSFORM",
        // numeric (fn_numeric.cpp): not RAND
        "ABS", "INT", "ROUND", "MIN", "MAX", "BETWEEN", "MOD", "SQRT", "CEILING",
        "FLOOR", "EXP", "LOG", "LOG10", "SIN", "COS", "TAN", "ASIN", "ACOS", "ATAN",
    };
    // C0e (owner ruling 2026-12-18 PT, "fix the date read"): the clock is read
    // ONCE per scan, as SQL reads CURRENT_DATE once per statement, so every row
    // of one scan sees the same DATE()/TIME()/NOW(). compile_bool_predicate runs
    // once per scan, so expanding here IS the per-scan snapshot. RAND() is not
    // a clock and stays per row. DOTTALK_CLOCK_SNAPSHOT=0 restores the per-row
    // clock read.
    static const char* const kClock[] = {
        "DATE", "TODAY", "TIME", "SECONDS", "NOW", "DATETIME",
        "UDATE", "UTIME", "UNOW", "UDATETIME",
    };
    // A user-defined function of the same name could shadow the built-in.
    if (dottalk::expr::find_custom_fn(nameUpper)) return false;
    for (const char* f : kFoldable) {
        if (nameUpper == f) return true;
    }
    if (!clock_snapshot_disabled()) {
        for (const char* f : kClock) {
            if (nameUpper == f) return true;
        }
    }
    return false;
}

// True when the argument text s[b, e) holds only literals, operators and
// nested allow-listed calls: no field, variable, macro or block can reach it.
static bool call_args_are_constant(const std::string& s, size_t b, size_t e) {
    bool in_dq = false, in_sq = false;
    for (size_t i = b; i < e; ++i) {
        const char c = s[i];
        if (in_dq) {
            if (c == '\\' && i + 1 < e) { ++i; continue; }
            if (c == '"') in_dq = false;
            continue;
        }
        if (in_sq) {
            if (c == '\\' && i + 1 < e) { ++i; continue; }
            if (c == '\'') in_sq = false;
            continue;
        }
        if (c == '"') { in_dq = true; continue; }
        if (c == '\'') { in_sq = true; continue; }
        if (c == '$' || c == '{' || c == '}' || c == '&' || c == '@' || c == '[') return false;
        if (is_ident_start(c)) {
            size_t j = i + 1;
            while (j < e && is_ident_char(s[j])) ++j;
            const std::string word = up(s.substr(i, j - i));
            // 1e5 and similar: a name glued to a number is not proven constant.
            if (i > b && std::isdigit(static_cast<unsigned char>(s[i - 1]))) return false;
            // .T. / .F. logical literals.
            if (i > b && s[i - 1] == '.' && j < e && s[j] == '.' &&
                (word == "T" || word == "F")) { i = j; continue; }
            size_t k = j;
            while (k < e && std::isspace(static_cast<unsigned char>(s[k]))) ++k;
            if (k < e && s[k] == '(' && is_constant_foldable_fn_upper(word)) {
                i = k;  // the argument text is scanned by this same loop
                continue;
            }
            return false;
        }
    }
    return !in_dq && !in_sq;
}

// True when every call that expand_value_builtins_in_text would expand in
// `text` is a constant call, so the expanded text cannot depend on the record.
static bool expanded_calls_are_constant(const std::string& text) {
    const auto calls = find_value_fn_calls(text);
    for (const auto& c : calls) {
        if (!is_known_value_fn_upper(c.nameUpper)) continue;  // never expanded
        if (!is_constant_foldable_fn_upper(c.nameUpper)) return false;
        const size_t open = text.find('(', c.start);
        if (open == std::string::npos || open > c.end) return false;
        if (!call_args_are_constant(text, open + 1, c.end)) return false;
    }
    return true;
}

// Every word of `src` that names a field of the area names an N, F or D field.
static bool chain_fields_are_numeric_or_date(const xbase::DbArea& A, const std::string& src) {
    const auto F = A.fields();
    for (size_t i = 0; i < src.size();) {
        if (!is_ident_start(src[i])) { ++i; continue; }
        size_t j = i + 1;
        while (j < src.size() && is_ident_char(src[j])) ++j;
        const int idx = resolve_field_index_by_name_ci(A, src.substr(i, j - i));
        if (idx > 0) {
            const char t = static_cast<char>(std::toupper(
                static_cast<unsigned char>(F[static_cast<size_t>(idx - 1)].type)));
            if (t != 'N' && t != 'F' && t != 'D') return false;
        }
        i = j;
    }
    return true;
}

// --- Field calls compiled once (DQ-0211 item 1, owner card 2026-12-21) ------
// A FOR condition that calls a function on a FIELD, such as YEAR(ODATE) = 2020
// or LEFT(CUST, 2) = 'C7', used to stay on the per-row path: the text
// preprocessing above evaluated each call with the row's values, wrote the
// answer back into the text, and parsed the new text again, for every row
// (2.4 to 3.9 s for COUNT FOR on 1M rows, against 0.1 s for a plain compare).
// The compiled tree evaluates the same built-in (FunctionCall -> find_builtin,
// the same spec tables the text path calls), so such a condition is compiled
// ONCE from the text as written. Only the pure built-ins of the constant list
// qualify (no clock, RAND, file or user-defined function, no RECNO/DELETED and
// the like), every call in the text must be one of them, and the text must hold
// no variable, macro, block or array. The generated differential that proved
// each function equal on both paths is spec FOR_FIELD_CALL.
// DOTTALK_FIELD_CALL_COMPILE=0 keeps the per-row path.
static bool field_call_compile_disabled() {
    const char* v = std::getenv("DOTTALK_FIELD_CALL_COMPILE");
    return v && std::string(v) == "0";
}

static bool is_pure_field_call_fn_upper(const std::string& nameUpper) {
    static const char* const kPure[] = {
        "CTOD", "DTOC", "DTOS", "DAY", "DOW", "MONTH", "YEAR", "CDOW", "CMONTH",
        "GOMONTH", "DATEADD", "DATEDIFF",
        "UPPER", "LOWER", "ALLTRIM", "LTRIM", "RTRIM", "TRIM", "LEFT", "RIGHT",
        "SUBSTR", "LEN", "LENGTH", "OCTET_LENGTH", "CONCAT", "STRCAT", "EMPTY",
        "SHA256", "SOUNDEX", "AT", "RAT", "STRTRAN", "CHRTRAN", "STUFF", "PADL",
        "PADR", "PADC", "PROPER", "CHR", "ASC", "SPACE", "REPLICATE", "VAL", "STR",
        "TRANSFORM",
        "ABS", "INT", "ROUND", "MIN", "MAX", "BETWEEN", "MOD", "SQRT", "CEILING",
        "FLOOR", "EXP", "LOG", "LOG10", "SIN", "COS", "TAN", "ASIN", "ACOS", "ATAN",
    };
    if (dottalk::expr::find_custom_fn(nameUpper)) return false;
    for (const char* f : kPure) {
        if (nameUpper == f) return true;
    }
    return false;
}

// True when `text` holds at least one call, every call (nested ones too) is a
// pure built-in, and nothing outside the quotes is a variable, macro, block or
// array reference.
static bool field_calls_are_pure(const std::string& s) {
    bool in_dq = false, in_sq = false, any = false;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (in_dq) {
            if (c == '\\' && i + 1 < s.size()) { ++i; continue; }
            if (c == '"') in_dq = false;
            continue;
        }
        if (in_sq) {
            if (c == '\\' && i + 1 < s.size()) { ++i; continue; }
            if (c == '\'') in_sq = false;
            continue;
        }
        if (c == '"') { in_dq = true; continue; }
        if (c == '\'') { in_sq = true; continue; }
        if (c == '$' || c == '{' || c == '}' || c == '&' || c == '@' || c == '[') return false;
        if (!is_ident_start(c)) continue;
        size_t j = i + 1;
        while (j < s.size() && is_ident_char(s[j])) ++j;
        size_t k = j;
        while (k < s.size() && std::isspace(static_cast<unsigned char>(s[k]))) ++k;
        if (k < s.size() && s[k] == '(') {
            if (!is_pure_field_call_fn_upper(up(s.substr(i, j - i)))) return false;
            any = true;
        }
        i = j - 1;
    }
    return any && !in_dq && !in_sq;
}

// The truth places of a condition: the root, and each side of AND / OR / NOT.
// A function call there must be EMPTY or BETWEEN (they answer .T. / .F.).
static bool calls_in_truth_places_are_logical(const dottalk::expr::Expr* e) {
    using namespace dottalk::expr;
    if (!e) return true;
    if (const auto* b = dynamic_cast<const BoolBin*>(e))
        return calls_in_truth_places_are_logical(b->lhs.get()) &&
               calls_in_truth_places_are_logical(b->rhs.get());
    if (const auto* n = dynamic_cast<const Not*>(e))
        return calls_in_truth_places_are_logical(n->inner.get());
    if (const auto* f = dynamic_cast<const FunctionCall*>(e)) {
        const std::string n = up(f->name);
        return n == "EMPTY" || n == "BETWEEN";
    }
    return true;
}

static bool constant_fold_disabled() {
    const char* v = std::getenv("DOTTALK_CONST_FOLD");
    return v && std::string(v) == "0";
}

// The text a compile-once predicate may use, or nullopt to keep the per-row
// eval_bool path. Same rule as before C0d, plus: preprocessing that changed
// the text is accepted when it only expanded constant calls (above).
// The first call in `s` (outside quotes) that is not a pure built-in, for the
// plan report; empty when there is none.
static std::string first_impure_call(const std::string& s) {
    bool in_dq = false, in_sq = false;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (in_dq) { if (c == '"') in_dq = false; continue; }
        if (in_sq) { if (c == '\'') in_sq = false; continue; }
        if (c == '"') { in_dq = true; continue; }
        if (c == '\'') { in_sq = true; continue; }
        if (!is_ident_start(c)) continue;
        size_t j = i + 1;
        while (j < s.size() && is_ident_char(s[j])) ++j;
        size_t k = j;
        while (k < s.size() && std::isspace(static_cast<unsigned char>(s[k]))) ++k;
        if (k < s.size() && s[k] == '(') {
            const std::string name = up(s.substr(i, j - i));
            if (!is_pure_field_call_fn_upper(name)) return name;
        }
        i = j - 1;
    }
    return {};
}

// The text a compile-once predicate may use, or nullopt to keep the per-row
// eval_bool path. Same rule as before C0d, plus: preprocessing that changed
// the text is accepted when it only expanded constant calls (above), and
// (DQ-0211 item 1) a call on a field when every call is a pure built-in.
// `why` (DQ-0212 plan report) gets the reason when nullopt is returned.
static std::optional<std::string> hoistable_predicate_source(xbase::DbArea& A,
                                                             const std::string& exprText,
                                                             std::string* why = nullptr) {
    const auto no = [&](const std::string& reason) -> std::optional<std::string> {
        if (why) *why = reason;
        return std::nullopt;
    };
    const std::string expandedCalls = expand_value_builtins_in_text(A, exprText);
    const std::string foldedDates   = fold_constant_date_algebra_in_text(A, expandedCalls);
    const std::string src           = trim(foldedDates);
    if (src.empty()) return no("the condition is empty");
    if (src.find('$') != std::string::npos || src.find('{') != std::string::npos)
        return no("it holds $ (a variable or the substring operator) or a {block}");
    if (src == trim(exprText)) return src;
    if (constant_fold_disabled()) return no("DOTTALK_CONST_FOLD=0");
    if (exprText.find('$') != std::string::npos || exprText.find('{') != std::string::npos ||
        exprText.find('&') != std::string::npos)
        return no("it holds $ (a variable or the substring operator), a & macro or a {block}");
    if (!expanded_calls_are_constant(exprText)) {
        // DQ-0211 item 1: a call on a field compiles once from the text as
        // written, when every call is a pure built-in and the date folding has
        // nothing to fold in the original text.
        if (field_call_compile_disabled()) return no("DOTTALK_FIELD_CALL_COMPILE=0");
        if (!field_calls_are_pure(exprText)) {
            const std::string f = first_impure_call(exprText);
            return no(f.empty() ? std::string("it holds a macro, block or array reference")
                                : "it calls " + f + "(), which is not on the compile-once list");
        }
        const std::string as_written = trim(exprText);
        if (trim(fold_constant_date_algebra_in_text(A, as_written)) != as_written)
            return no("it holds date arithmetic on a literal date number");
        // A call standing where a truth value is wanted (the whole FOR, or
        // one side of AND / OR / NOT) must be one that answers .T. or .F.:
        // the text path turned a character answer there into a quoted
        // literal and refused it ("got a character value"), where the
        // compiled call would read any non-blank text as true. Anything
        // else in that place stays per row (COUNT_EVAL_REFUSE CER-E3).
        std::unique_ptr<dottalk::expr::Expr> probe;
        std::string perr;
        if (!dottalk::expr::compile_where_program(as_written, probe, &perr))
            return no("the compiler refused it (" + perr + ")");
        if (!calls_in_truth_places_are_logical(probe.get()))
            return no("a call other than EMPTY() or BETWEEN() stands where a truth value is wanted");
        return as_written;
    }
    // Per row, eval_bool tries the legacy predicate chain (FIELD OP VALUE,
    // no quotes or parens) before compile_where, and the two disagree for C
    // fields: an expanded STR(50, 5, 2) lands as the bare number 50.00, which
    // the chain compares as text and compile_where as a number. Only N, F and
    // D fields -- where the generated differential test found the two equal --
    // may be hoisted out of chain-shaped text; anything else stays per row.
    if (predicate_chain_fast_allowed(src) && !chain_fields_are_numeric_or_date(A, src))
        return no("a constant call next to a character field in the short FIELD op VALUE form");
    return src;
}

} // namespace

namespace dottalk::expr {

// NOTE: these two must have external linkage (NOT static, NOT in anonymous ns)
// because other translation units link against them.

bool compile_where_program(const std::string& exprText,
                           std::unique_ptr<Expr>& programOut,
                           std::string* errOut) {
    programOut.reset();

    auto cr = dottalk::expr::compile_where(exprText);
    if (!cr) {
        if (errOut) *errOut = cr.error.empty() ? "compile_where failed" : cr.error;
        return false;
    }

    programOut = std::move(cr.program);
    if (!programOut) {
        if (errOut) *errOut = "compile_where returned no program";
        return false;
    }
    return true;
}

bool eval_string_value_expr(xbase::DbArea& A, const std::string& exprText, std::string& out) {
    // A partially-lexed input is not an expression this subset can evaluate.
    // Refusing here is what makes the at_end() check below mean "the whole
    // input was consumed" rather than "the token stream ran out" (R115).
    bool stopped_early = false;
    const auto toks = lex_value_expr(exprText, &stopped_early);
    if (stopped_early) return false;
    ValueParser p(A, toks);
    std::string v;
    if (!p.parse_expr(v)) return false;
    if (!p.at_end()) return false;
    out = v;
    return true;
}

EvalValue eval_compiled_program(const Expr* prog, const RecordView& rv) {
    EvalValue ev{};
    if (!prog) return ev;

    // DQ-0235 step 4: an exact result carries its digits to ?, CALC, REPLACE.
    const auto exact_result = [&](const ExactDecimal& d) {
        ev.kind = EvalValue::K_Number;
        ev.number = exact_to_double(d);
        ev.digits = exact_to_text(d);
    };

    if (auto ln = dynamic_cast<const LitNumber*>(prog)) {
        ev.kind = EvalValue::K_Number;
        ev.number = ln->v;
        ExactDecimal d;
        if (is_plain_number_text(ln->text) && parse_exact_decimal(ln->text, d)) exact_result(d);
        return ev;
    }
    if (auto ls = dynamic_cast<const LitString*>(prog)) {
        ev.kind = EvalValue::K_String;
        ev.text = ls->v;
        return ev;
    }
    if (auto ar = dynamic_cast<const Arith*>(prog)) {
        // Character `+`/`-` is a string result, not a number (AIF-169 F1).
        try {
            if (ar->is_character(rv)) {
                ev.kind = EvalValue::K_String;
                ev.text = ar->evalString(rv);
                return ev;
            }
        } catch (...) {
            // fall through to the numeric/bool paths, as before
        }
        try {
            ExactDecimal exact;
            const bool is_exact = exact_number(rv, ar, exact);
            const double n = is_exact ? exact_to_double(exact) : ar->evalNumber(rv);

            // Bridge rule for folded date arithmetic:
            // expressions like CTOD("2000-01-01") - 1 are folded into
            // numeric date8 literals before AST compilation. Preserve them
            // as date values instead of flattening them to plain numbers.
            // A number with a fraction is no date (12345678.5 lost its .5).
            if (n >= 10000101.0 && n <= 99991231.0 && n == std::floor(n)) {
                const long long iv = static_cast<long long>(n);
                ev.kind = EvalValue::K_Date;
                ev.date8 = static_cast<std::int32_t>(iv);
                return ev;
            }

            ev.kind = EvalValue::K_Number;
            ev.number = n;
            if (is_exact) exact_result(exact);
            return ev;
        } catch (const ArithmeticRefusal& ex) {   // DQ-0235: say why, as below
            ev.kind = EvalValue::K_None;
            ev.refused = true;
            ev.text = ex.what();
            return ev;
        } catch (...) {
            // fall through
        }
    }

    try {
        // DQ-0235 step 4: ROUND, CAST AS DECIMAL and a CASE over exact numbers
        // are numbers; read as a condition they printed .T.
        if (dynamic_cast<const FunctionCall*>(prog) || dynamic_cast<const CaseExpr*>(prog)) {
            ExactDecimal exact;
            if (exact_number_type(rv, prog) && exact_number(rv, prog, exact)) {
                exact_result(exact);
                return ev;
            }
        }
        ev.kind = EvalValue::K_Bool;
        ev.tf = prog->eval(rv);
        return ev;
    } catch (const SqlNull& ex) {
        ev.kind = EvalValue::K_None;
        ev.is_null = true;
        ev.text = ex.what();
        return ev;
    } catch (const ArithmeticRefusal& ex) {
        ev.kind = EvalValue::K_None;
        ev.refused = true;
        ev.text = ex.what();
        return ev;
    } catch (const std::exception& ex) {
        ev.kind = EvalValue::K_None;
        ev.text = ex.what();
        return ev;
    } catch (...) {
        ev.kind = EvalValue::K_None;
        ev.text = "unknown evaluation exception";
        return ev;
    }

    return EvalValue{};
}

EvalValue eval_any(xbase::DbArea& A, const std::string& exprText, std::string* errOut) {
    const std::string expandedCalls = expand_value_builtins_in_text(A, exprText);
    const std::string foldedDates   = fold_constant_date_algebra_in_text(A, expandedCalls);
    const std::string src = trim(foldedDates);
    if (src.empty()) return EvalValue{};

    // 1) boolean chain fast path (simple predicates only)
    if (predicate_chain_fast_allowed(src)) {
        if (auto b = try_eval_predicate_chain_fast(A, src); b.has_value()) {
            EvalValue ev{};
            ev.kind = EvalValue::K_Bool;
            ev.tf = b.value();
            return ev;
        }
    }

    // 2) compile_where -> program eval
    {
        std::unique_ptr<Expr> prog;
        std::string err;
        if (compile_where_program(src, prog, &err)) {
            auto rv = dottalk::expr::glue::make_record_view(A);
            return eval_compiled_program(prog.get(), rv);
        }
    }

    // 3) fallback: string value-expr subset
    {
        std::string s;
        if (eval_string_value_expr(A, src, s)) {
            EvalValue ev{};
            ev.kind = EvalValue::K_String;
            ev.text = s;
            return ev;
        }
    }

    if (errOut) *errOut = "unable to evaluate expression";
    return EvalValue{};
}

// Why a FOR/WHILE value is not a usable verdict. A K_None value carries an
// evaluation error in `text`; a string or date value carries its own VALUE
// there, which is not a message (2026-12-15 PT: COUNT FOR UPPER(TEXT) reported
// the row's text as its error).
static std::string predicate_kind_error(const EvalValue& ev) {
    if (ev.kind == EvalValue::K_String)
        return "FOR/WHILE must evaluate to logical/boolean (or numeric truthy); got a character value";
    if (ev.kind == EvalValue::K_Date)
        return "FOR/WHILE must evaluate to logical/boolean (or numeric truthy); got a date value";
    return ev.text.empty()
        ? "FOR/WHILE must evaluate to logical/boolean (or numeric truthy)" : ev.text;
}

// R5 (2026-12-19 PT): does the current row hold a stored NULL in any field?
// The text expansion and the legacy predicate chain in eval_bool read a NULL
// as its blank, so such a row is first tried on the compiled path.
static bool row_has_stored_null(const xbase::DbArea& A) {
    if (!dottalk::expr::glue::conditions_carry_null()) return false;
    const int n = static_cast<int>(A.fields().size());
    for (int i = 1; i <= n; ++i)
        if (A.fieldIsNullable(i) && A.fieldIsNullFromBuffer(i)) return true;
    return false;
}

// One FOR / WHILE verdict from a compiled program, VFP-style for NULL (R5):
// AND / OR / NOT go through eval_condition's three-valued tables; anything
// else keeps eval_compiled_program's typing (bool, or a number as truthy) and
// a NULL result is "not taken". Errors are reported as before.
static bool condition_verdict(const Expr* prog, const RecordView& rv, bool& out, std::string* errOut,
                              bool* refused = nullptr) {
    if (dynamic_cast<const BoolBin*>(prog) || dynamic_cast<const Not*>(prog)) {
        try {
            out = eval_condition(prog, rv);
            return true;
        } catch (const ArithmeticRefusal& ex) {
            if (refused) *refused = true;
            if (errOut) *errOut = ex.what();
            return false;
        } catch (const std::exception& ex) {
            if (errOut) *errOut = ex.what();
            return false;
        } catch (...) {
            if (errOut) *errOut = "unknown evaluation exception";
            return false;
        }
    }
    const EvalValue ev = eval_compiled_program(prog, rv);
    if (ev.kind == EvalValue::K_Bool)   { out = ev.tf; return true; }
    if (ev.kind == EvalValue::K_Number) { out = (ev.number != 0.0); return true; }
    if (ev.is_null) { out = false; return true; }
    if (refused) *refused = ev.refused;
    if (errOut) *errOut = predicate_kind_error(ev);
    return false;
}

bool eval_bool(xbase::DbArea& A, const std::string& exprText, bool& out, std::string* errOut, bool* refused) {
    if (const std::string call = user_call_in(exprText); !call.empty()) {   // AIF-218 FQ3
        const std::string why = refuse_user_call(call, "a condition here");
        out = false;
        if (errOut) *errOut = why;
        if (refused) *refused = true;
        return false;
    }
    // R5 (2026-12-19 PT): the text preprocessing below expands calls such as
    // EMPTY(S) with the row's values, where a stored NULL reads as its blank.
    // A row that holds a NULL is decided from the text as written when the
    // compiler takes it, so the NULL is carried; anything it does not take
    // (a $memvar, a {block}, a & macro, syntax only the expansion knows) keeps
    // the path below.
    if (row_has_stored_null(A) && exprText.find_first_of("${&") == std::string::npos) {
        std::unique_ptr<Expr> p0;
        std::string e0;
        if (compile_where_program(trim(exprText), p0, &e0)) {
            auto rv0 = dottalk::expr::glue::make_record_view(A, /*sql_null=*/true);
            // Only when the condition READ a NULL: a row whose NULL sits in a
            // field the condition does not name keeps the path below exactly.
            auto touched = std::make_shared<bool>(false);
            auto str = rv0.get_field_str;
            auto num = rv0.get_field_num;
            rv0.get_field_str = [str, touched](std::string_view n) -> std::string {
                try { return str(n); } catch (const SqlNull&) { *touched = true; throw; }
            };
            rv0.get_field_num = [num, touched](std::string_view n) -> std::optional<double> {
                try { return num(n); } catch (const SqlNull&) { *touched = true; throw; }
            };
            bool v = false;
            std::string e1;
            const bool ok = condition_verdict(p0.get(), rv0, v, &e1, refused);
            if (*touched) {
                if (!ok && errOut) *errOut = e1;
                out = v;
                return ok;
            }
        }
    }

    const std::string expandedCalls = expand_value_builtins_in_text(A, exprText);
    const std::string foldedDates   = fold_constant_date_algebra_in_text(A, expandedCalls);
    const std::string src = trim(foldedDates);
    if (src.empty()) { out = true; return true; }

    // DotScript memvar / array predicate ($name / $a[n] / {...}): resolve via the one
    // shared house evaluator (the same bridge IF/WHILE and predx use), against the current
    // record. eval_bool is the MAIN scan/filter path (SCAN, scan_selector -> COUNT/LIST FOR,
    // SORT); its compile_where -> make_record_view route strips `$` and never consults
    // session_vars(), so DotScript predicates are routed here. Field-only and `$`-containment
    // predicates never match the bridge, so their behavior is unchanged. (AIF-041.)
    if (dottalk::dotscript::try_eval_dotscript_predicate(A, src, out)) return true;

    // 1) boolean chain fast path (simple predicates only)
    if (predicate_chain_fast_allowed(src)) {
        if (auto b = try_eval_predicate_chain_fast(A, src); b.has_value()) {
            out = b.value();
            return true;
        }
    }

    // 2) compile_where -> program eval
    std::unique_ptr<Expr> prog;
    std::string err;
    if (!compile_where_program(src, prog, &err)) {
        if (errOut) *errOut = err;
        return false;
    }

    auto rv = dottalk::expr::glue::make_record_view(A, /*sql_null=*/true);
    return condition_verdict(prog.get(), rv, out, errOut, refused);
}

// --- Compile-once predicate (scan-evaluator optimization lane, M1) -----------
// See value_eval.hpp for the contract. The eval-time semantics mirror the
// non-fallback tail of eval_bool exactly: compile_where_program -> a reusable
// live RecordView -> eval_compiled_program -> bool/numeric-truthy. The only
// difference is WHEN the compile happens (once, not per row).
struct CompiledPredicate {
    std::optional<std::string> unknown_name;   // part C: set when compiled and a name is unknown
    bool fallback = true;              // true => defer to per-row eval_bool(original)
    bool raw = false;                  // true => rv is the selective-decode view
    std::string original;              // predicate text as handed in (fallback path)
    std::unique_ptr<Expr> prog;        // compiled program (when !fallback)
    std::optional<RecordView> rv;      // cached live view over the bound area
    std::string why_per_row;           // DQ-0212: why fallback (empty when compiled)
};

bool compiled_predicate_uses_raw(const CompiledPredicate& cp) {
    return cp.raw && !cp.fallback;
}

std::shared_ptr<CompiledPredicate>
compile_bool_predicate(xbase::DbArea& A, const std::string& exprText, bool allow_raw) {
    auto cp = std::make_shared<CompiledPredicate>();
    cp->original = exprText;

    // Reproduce eval_bool's text preprocessing ONCE. Only hoist when it is a
    // no-op (which guarantees record-independence -- nothing was expanded or
    // folded away that could depend on the current record) and the predicate is
    // not a DotScript/bridge predicate ($name / {..}). Anything else keeps the
    // per-row eval_bool path so behavior is byte-for-byte identical.
    // C0d: also hoist when preprocessing only expanded constant calls such as
    // CTOD("1995-01-01") (hoistable_predicate_source; DOTTALK_CONST_FOLD=0 off).
    const auto hoisted = hoistable_predicate_source(A, exprText, &cp->why_per_row);
    if (!hoisted) {
        return cp;  // fallback = true
    }
    const std::string& src = *hoisted;

    std::unique_ptr<Expr> prog;
    std::string err;
    if (compile_where_program(src, prog, &err)) {
        cp->prog     = std::move(prog);
        cp->fallback = false;
        // Selective-decode view when permitted (no active filter, etc.); it
        // requires the caller to advance rows with readCurrentRaw(). Otherwise
        // the normal full-decode view (readCurrent()) is used.
        if (allow_raw) {
            cp->rv  = dottalk::expr::glue::make_record_view_raw(A, /*sql_null=*/true);
            cp->raw = true;
        } else {
            cp->rv  = dottalk::expr::glue::make_record_view(A, /*sql_null=*/true);
            cp->raw = false;
        }
        cp->unknown_name = first_unknown_name(cp->prog.get(), *cp->rv);
    } else {
        cp->why_per_row = "the compiler refused it (" + err + ")";
    }
    return cp;  // if compile failed, fallback stays true
}

std::string compiled_predicate_per_row_reason(const CompiledPredicate& cp) {
    return cp.fallback ? (cp.why_per_row.empty() ? std::string("it cannot be compiled once")
                                                 : cp.why_per_row)
                       : std::string();
}

const Expr* compiled_predicate_raw_program(const CompiledPredicate& cp) {
    return (cp.raw && !cp.fallback) ? cp.prog.get() : nullptr;
}

std::optional<std::string> compiled_predicate_unknown_name(const CompiledPredicate& cp) {
    return cp.unknown_name;
}

std::optional<std::string> unknown_name_for_area(xbase::DbArea& A, const Expr* program) {
    if (!program) return std::nullopt;
    const RecordView rv = dottalk::expr::glue::make_record_view(A);
    return first_unknown_name(program, rv);
}

std::optional<std::string> unknown_name_in_predicate(xbase::DbArea& A, const std::string& exprText) {
    // The same hoisting rule compile_bool_predicate uses: only a predicate
    // whose text preprocessing is a no-op and that is not a bridge predicate
    // is checked; anything else keeps its per-row path unchanged.
    const auto src = hoistable_predicate_source(A, exprText);
    if (!src) return std::nullopt;
    std::unique_ptr<Expr> prog;
    std::string err;
    if (!compile_where_program(*src, prog, &err)) return std::nullopt;
    return unknown_name_for_area(A, prog.get());
}

bool eval_bool_compiled(CompiledPredicate& cp, xbase::DbArea& A, bool& out, std::string* errOut) {
    if (cp.fallback || !cp.prog || !cp.rv) {
        return eval_bool(A, cp.original, out, errOut);
    }

    return condition_verdict(cp.prog.get(), *cp.rv, out, errOut);
}

} // namespace dottalk::expr
