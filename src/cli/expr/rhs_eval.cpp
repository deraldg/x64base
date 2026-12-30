// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: right-hand-side value evaluation; TRANSFORM pictures through cli::picture
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ============================================================
// DotTalk++ / xexpr RHS evaluation
// File: src/cli/expr/rhs_eval.cpp
//
// Maintenance note, 2026-05-01:
//   Keep internal numeric serialization locale-free. Presentation
//   formatting such as thousands separators must not cross into
//   function-call argument transfer or expression engine internals.
// ============================================================

#include "cli/expr/rhs_eval.hpp"

#include "xbase_field_getters.hpp"   // xfg::resolve_field_index_std (R116)

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "cli/expr/evaluate.hpp"
#include "cli/expr/exact_decimal.hpp"   // DQ-0235 step 4
#include "cli/expr/fn_date.hpp"
#include "cli/expr/fn_string.hpp"
#include "cli/expr/fn_numeric.hpp"
#include "cli/expr/fn_error.hpp"
#include "cli/expr/fn_custom.hpp"                     // RUNTIME_DEF_FAMILY runtime custom fns
#include "cli/expr/value_eval.hpp"
#include "xexpr/var_store.hpp"   // DotScript $name memory variables (AIF-038)
#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"
#include "xbase.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "cli/memo_display.hpp"
#include "xbase_vfp.hpp"
#include "xbase_64.hpp"

namespace {

template <typename T>
static int spec_min_args(const T& s) {
    if constexpr (requires { s.minArgs; }) return s.minArgs;
    else return s.min_args;
}

template <typename T>
static int spec_max_args(const T& s) {
    if constexpr (requires { s.maxArgs; }) return s.maxArgs;
    else return s.max_args;
}

static constexpr char kSingleQuote = 0x27;

static inline std::string trim(std::string s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

static inline std::string up(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

static std::string strip_outer_quotes(std::string s) {
    s = trim(std::move(s));
    if (s.size() >= 2) {
        const char q = s.front();
        const char z = s.back();
        if ((q == '"' && z == '"') || (q == kSingleQuote && z == kSingleQuote)) {
            std::string body = s.substr(1, s.size() - 2);

            // Preserve FoxPro-style doubled quote escaping inside a quoted
            // literal: "A""B" -> A"B and 'A''B' -> A'B.
            std::string out;
            out.reserve(body.size());
            for (std::size_t i = 0; i < body.size(); ++i) {
                if (body[i] == q && i + 1 < body.size() && body[i + 1] == q) {
                    out.push_back(q);
                    ++i;
                } else {
                    out.push_back(body[i]);
                }
            }
            return out;
        }
    }
    return trim(std::move(s));
}

static std::string digits_only(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (char c : sv) {
        if (std::isdigit(static_cast<unsigned char>(c))) out.push_back(c);
    }
    return out;
}

static bool contains_quote(const std::string& src) {
    for (char c : src) {
        if (c == '"' || c == kSingleQuote) return true;
    }
    return false;
}

static bool is_ident_like(const std::string& s) {
    if (s.empty()) return false;
    if (!(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
    for (char c : s) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (!(std::isalnum(uc) || c == '_')) return false;
    }
    return true;
}

static bool looks_like_function_call(const std::string& src) {
    const std::string t = trim(src);
    if (t.empty()) return false;
    size_t i = 0;
    if (!(std::isalpha(static_cast<unsigned char>(t[i])) || t[i] == '_')) return false;
    size_t j = i + 1;
    while (j < t.size()) {
        const unsigned char c = static_cast<unsigned char>(t[j]);
        if (std::isalnum(c) || t[j] == '_') ++j;
        else break;
    }
    const std::string name = trim(t.substr(0, j));
    if (!is_ident_like(name)) return false;
    size_t k = j;
    while (k < t.size() && std::isspace(static_cast<unsigned char>(t[k]))) ++k;
    if (k >= t.size() || t[k] != '(') return false;

    const bool may_have_quotes = contains_quote(t);
    bool in_s = false, in_d = false;
    int depth = 0;
    for (size_t p = k; p < t.size(); ++p) {
        const char c = t[p];
        if (may_have_quotes) {
            if (c == '"' && !in_s) { in_d = !in_d; continue; }
            if (c == kSingleQuote && !in_d) { in_s = !in_s; continue; }
            if (in_s || in_d) continue;
        }
        if (c == '(') ++depth;
        else if (c == ')') {
            --depth;
            if (depth == 0) {
                for (size_t q = p + 1; q < t.size(); ++q) {
                    if (!std::isspace(static_cast<unsigned char>(t[q]))) return false;
                }
                return true;
            }
        }
        if (depth < 0) return false;
    }
    return false;
}

static bool is_single_quoted_literal(const std::string& src) {
    const std::string t = trim(src);
    if (t.size() < 2) return false;

    const char q = t.front();
    if (!((q == '"' && t.back() == '"') ||
          (q == kSingleQuote && t.back() == kSingleQuote))) {
        return false;
    }

    // Confirm that the final character is the real closing delimiter for the
    // whole RHS, not merely the last quote in a larger expression such as
    // "A" + "B". Doubled quotes inside the literal are skipped.
    for (std::size_t i = 1; i < t.size(); ++i) {
        if (t[i] != q) continue;

        if (i + 1 < t.size() && t[i + 1] == q) {
            ++i;
            continue;
        }

        return i + 1 == t.size();
    }

    return false;
}

// AIF-120 R116: ONE field-name authority.
//
// This compared the name against fields()[i].name and nothing else. On an
// x64 table that is only half the question: a LONG field name is written to
// disk under a 10-byte DESCRIPTOR token (plus ~n and ~hash collision
// aliases, field_name_policy.hpp), and a caller naming that token missed
// here -- silently, because the miss returns "not a field" and every path
// downstream reads that as an empty value or a string literal.
//
// xfg::resolve_field_index_std (xbase_field_getters.hpp) already answers the
// whole question: logical names win, x64 descriptor tokens are accepted as
// aliases ONLY where they map uniquely, ambiguity is refused, and -1 means
// genuinely not a field. Four resolvers in this engine disagreed about what
// a field name is; they now all ask the same one.
//
// CONVENTION: 0-based/-1 in, 1-based/-1 out (callers here test > 0).
static int field_index_ci(xbase::DbArea& area, const std::string& name) {
    const int idx0 = xfg::resolve_field_index_std(area, name);
    return idx0 < 0 ? -1 : idx0 + 1;
}

// THE PREDICATE AND THE PARSER HAVE ONE OWNER -- xbase/x64_memo_slot.hpp (R149).
// What stood here were two of ten identical private bodies. Deleting them is
// the point: this predicate decides what a field READ returns, whether a value
// may be treated as an object id, and whether a WRITE lays down raw bytes --
// three layers that must not be able to disagree.
using xbase::is_x64_memo_field;
using xbase::parse_u64_or_zero;

static dottalk::memo::MemoStore* memo_store_for_area(xbase::DbArea& A) noexcept {
    auto* backend = cli_memo::memo_backend_for(A);
    if (!backend) return nullptr;
    return dynamic_cast<dottalk::memo::MemoStore*>(backend);
}

static std::string get_logical_field_text(xbase::DbArea& area, int field1) {
    if (field1 <= 0) return {};
    try {
        // DQ-0084 B2b: a BLOB field's value is its bytes (display marks it).
        if (xbase::is_blob_field(area, field1)) {
            std::string bytes;
            cli_memo::x64_blob_bytes(area, field1, area.get(field1), bytes);
            return bytes;
        }
        if (!is_x64_memo_field(area, field1)) {
            std::string raw = area.get(field1);
            std::string legacy;
            if (cli_memo::resolve_legacy_memo(area, field1, raw, legacy))
                return legacy;
            return raw;
        }
        const std::uint64_t oid = parse_u64_or_zero(area.get(field1));
        if (!oid) return {};
        auto* store = memo_store_for_area(area);
        if (!store) return {};
        std::string txt;
        if (!store->get_text_id(oid, txt, nullptr)) return {};
        return txt;
    } catch (...) {
        return {};
    }
}

struct Tok {
    enum Kind {
        Ident, Number, String, LParen, RParen, Comma,
        LBrace, RBrace, LBrack, RBrack,   // { } [ ]  (arrays, AIF-038)
        Plus, Minus, Star, Slash,
        Eq, Ne, Lt, Le, Gt, Ge,
        And, Or, Not,
        End
    } kind{};
    std::string text;
};

static bool is_ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_' || c == '$';
}
static bool is_ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '$';
}

// AIF-120 R115: the same defect, one file over. See value_eval.cpp's copy of
// this lexer -- an unrecognized character ended the lex, End was appended, and
// at_end() then reported true on a PREFIX. The AIF-074 P1.6 note further down
// records this class biting here once already (a dot not followed by a digit
// "ended the lex and the whole expression silently failed"); that repair taught
// the lexer one more token rather than teaching it to say when it stopped.
// This does the latter, so the next unlexable character reports instead of
// truncating.
static std::vector<Tok> lex_value_expr(const std::string& src,
                                       bool* stopped_early = nullptr) {
    if (stopped_early) *stopped_early = false;
    std::vector<Tok> out;
    std::size_t i = 0;
    auto skip_ws = [&]() {
        while (i < src.size() && std::isspace(static_cast<unsigned char>(src[i]))) ++i;
    };
    skip_ws();
    while (i < src.size()) {
        char c = src[i];
        if (std::isspace(static_cast<unsigned char>(c))) { skip_ws(); continue; }
        if (c == '(') { out.push_back({Tok::LParen, "("}); ++i; continue; }
        if (c == ')') { out.push_back({Tok::RParen, ")"}); ++i; continue; }
        if (c == '{') { out.push_back({Tok::LBrace, "{"}); ++i; continue; }
        if (c == '}') { out.push_back({Tok::RBrace, "}"}); ++i; continue; }
        if (c == '[') { out.push_back({Tok::LBrack, "["}); ++i; continue; }
        if (c == ']') { out.push_back({Tok::RBrack, "]"}); ++i; continue; }
        if (c == ',') { out.push_back({Tok::Comma, ","}); ++i; continue; }
        if (c == '+') { out.push_back({Tok::Plus, "+"}); ++i; continue; }
        if (c == '-') { out.push_back({Tok::Minus, "-"}); ++i; continue; }
        if (c == '*') { out.push_back({Tok::Star, "*"}); ++i; continue; }
        if (c == '/') { out.push_back({Tok::Slash, "/"}); ++i; continue; }
        if (c == '<' && i + 1 < src.size() && src[i + 1] == '=') { out.push_back({Tok::Le, "<="}); i += 2; continue; }
        if (c == '>' && i + 1 < src.size() && src[i + 1] == '=') { out.push_back({Tok::Ge, ">="}); i += 2; continue; }
        if (c == '<' && i + 1 < src.size() && src[i + 1] == '>') { out.push_back({Tok::Ne, "<>"}); i += 2; continue; }
        if (c == '!' && i + 1 < src.size() && src[i + 1] == '=') { out.push_back({Tok::Ne, "!="}); i += 2; continue; }
        if (c == '=') { out.push_back({Tok::Eq, "="}); ++i; continue; }
        if (c == '<') { out.push_back({Tok::Lt, "<"}); ++i; continue; }
        if (c == '>') { out.push_back({Tok::Gt, ">"}); ++i; continue; }
        if (c == kSingleQuote || c == '"') {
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
            out.push_back({Tok::String, s});
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(c)) ||
            (c == '.' && i + 1 < src.size() && std::isdigit(static_cast<unsigned char>(src[i + 1])))) {
            std::size_t j = i;
            bool dot = false;
            while (j < src.size()) {
                char d = src[j];
                if (std::isdigit(static_cast<unsigned char>(d))) { ++j; continue; }
                if (d == '.' && !dot) { dot = true; ++j; continue; }
                break;
            }
            out.push_back({Tok::Number, src.substr(i, j - i)});
            i = j;
            continue;
        }
        if (is_ident_start(c)) {
            std::size_t j = i + 1;
            while (j < src.size() && is_ident_char(src[j])) ++j;
            std::string word = src.substr(i, j - i);
            const std::string U = up(word);
            if (U == "AND") out.push_back({Tok::And, word});
            else if (U == "OR") out.push_back({Tok::Or, word});
            else if (U == "NOT") out.push_back({Tok::Not, word});
            else out.push_back({Tok::Ident, word});
            i = j;
            continue;
        }

        // AIF-074 P1.6 (RT-02): xBase boolean literals .T. / .F. were
        // unlexable -- a dot not followed by a digit ended the lex and the
        // whole expression silently failed. Map them onto the T/F idents the
        // evaluator already understands.
        // AIF-169 marker line (owner card 2026-11-29): the dotted xBase
        // operators .AND. / .OR. / .NOT. were unlexable here for the same
        // reason .T./.F. were, so every marker spelled with them fell to the
        // predicate evaluator and printed a bare 0. They mean exactly the bare
        // AND / OR / NOT this parser already has.
        if (c == '.') {
            auto dotted = [&](const char* word) {
                const std::size_t n = std::char_traits<char>::length(word);
                if (i + 1 + n >= src.size() || src[i + 1 + n] != '.') return false;
                for (std::size_t k = 0; k < n; ++k) {
                    if (std::toupper(static_cast<unsigned char>(src[i + 1 + k])) != word[k]) return false;
                }
                return true;
            };
            if (dotted("AND")) { out.push_back({Tok::And, ".AND."}); i += 5; continue; }
            if (dotted("OR"))  { out.push_back({Tok::Or,  ".OR."});  i += 4; continue; }
            if (dotted("NOT")) { out.push_back({Tok::Not, ".NOT."}); i += 5; continue; }
        }

        if (c == '.' && i + 2 < src.size() && src[i + 2] == '.') {
            const char m = src[i + 1];
            if (m == 'T' || m == 't') { out.push_back({Tok::Ident, "T"}); i += 3; continue; }
            if (m == 'F' || m == 'f') { out.push_back({Tok::Ident, "F"}); i += 3; continue; }
        }

        // Unknown character: the rest of the input is being dropped. Say so.
        if (stopped_early) *stopped_early = true;
        break;
    }
    out.push_back({Tok::End, ""});
    return out;
}

struct ScalarValue {
    enum Kind { K_Null, K_Number, K_String, K_Bool, K_Array } kind = K_Null;
    double number = 0.0;
    std::string text;
    bool tf = false;
    dottalk::array::ArrayRef arr;   // valid when kind == K_Array (AIF-038)
    // DQ-0235 step 4 (rule 1): set for a written number, an N, Y or I field, and
    // the results of + - * and ROUND over them. `dec` is then the value itself.
    // Anything else (F, B and C fields, memory variables, other functions, a
    // quotient) is a double.
    bool exact = false;
    dottalk::expr::ExactDecimal dec;
    // AIF-038: set only while eval_rhs_index runs, on a K_String that carries a
    // number. It changes nothing else about the value.
    bool numeric_text = false;
};

// AIF-038: the state of one eval_rhs_index call.
struct IndexEval {
    bool (*numeric_fn)(const std::string&);
    bool seen = false;
    dottalk::array::Value view;   // the latest converted value, typed as an index
};
static thread_local IndexEval* g_index_eval = nullptr;

static ScalarValue make_number(double v) { ScalarValue r; r.kind = ScalarValue::K_Number; r.number = v; return r; }
static ScalarValue make_exact(const dottalk::expr::ExactDecimal& d) {
    ScalarValue r = make_number(dottalk::expr::exact_to_double(d));
    r.exact = true;
    r.dec = d;
    return r;
}
static ScalarValue make_string(std::string s) { ScalarValue r; r.kind = ScalarValue::K_String; r.text = std::move(s); return r; }
static ScalarValue make_bool(bool v) { ScalarValue r; r.kind = ScalarValue::K_Bool; r.tf = v; return r; }
static ScalarValue make_array(dottalk::array::ArrayRef a) { ScalarValue r; r.kind = ScalarValue::K_Array; r.arr = std::move(a); return r; }

// Bridge the scalar-eval value and the array-lane leaf value. Scalars round-trip
// through chars/double per the family's char-compat contract; an ArrayRef is carried
// by shared reference (identity preserved), never serialized to a private binary form.
static dottalk::array::Value sv_to_avalue_plain(const ScalarValue& v) {
    switch (v.kind) {
        case ScalarValue::K_Bool:   return dottalk::array::Value{v.tf};
        case ScalarValue::K_Number: return dottalk::array::Value{v.number};
        case ScalarValue::K_String: return dottalk::array::Value{v.text};
        case ScalarValue::K_Array:  return dottalk::array::Value{v.arr};
        default:                    return dottalk::array::Value{dottalk::array::NilValue{}};
    }
}
static bool parse_double_strict(const std::string& s, double& out);

static dottalk::array::Value sv_to_index(const ScalarValue& v) {
    if (v.exact && (v.kind == ScalarValue::K_Number || v.kind == ScalarValue::K_String)) {
        const std::string text = dottalk::expr::exact_to_text(v.dec);
        const double d = dottalk::expr::exact_to_double(v.dec);
        if (text.find('.') != std::string::npos && std::floor(d) == d) return dottalk::array::Value{text};
        return dottalk::array::Value{d};
    }
    double d = 0.0;
    if (v.numeric_text && v.kind == ScalarValue::K_String && parse_double_strict(v.text, d))
        return dottalk::array::Value{d};
    return sv_to_avalue_plain(v);
}

// Every result of eval_rhs_avalue is the last value converted here, so keeping
// the latest view covers each of its return paths.
static dottalk::array::Value sv_to_avalue(const ScalarValue& v) {
    if (g_index_eval) {
        g_index_eval->view = sv_to_index(v);
        g_index_eval->seen = true;
    }
    return sv_to_avalue_plain(v);
}
static ScalarValue avalue_to_sv(const dottalk::array::Value& a) {
    if (std::holds_alternative<bool>(a))                     return make_bool(std::get<bool>(a));
    if (std::holds_alternative<double>(a))                   return make_number(std::get<double>(a));
    if (std::holds_alternative<std::string>(a))              return make_string(std::get<std::string>(a));
    if (std::holds_alternative<dottalk::array::ArrayRef>(a)) return make_array(std::get<dottalk::array::ArrayRef>(a));
    return ScalarValue{};   // NilValue -> K_Null
}

static bool looks_like_date8(const std::string& s) {
    return s.size() == 8 && digits_only(s) == s;
}

static bool parse_double_strict(const std::string& s, double& out) {
    const std::string t = trim(s);
    if (t.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str()) return false;
    if (*end != '\0') return false;
    if (!std::isfinite(v)) return false;
    out = v;
    return true;
}

static bool as_number(const ScalarValue& v, double& out) {
    if (v.kind == ScalarValue::K_Number) { out = v.number; return true; }
    if (v.kind == ScalarValue::K_Bool) { out = v.tf ? 1.0 : 0.0; return true; }
    if (v.kind == ScalarValue::K_String) return parse_double_strict(v.text, out);
    return false;
}

static bool as_bool(const ScalarValue& v, bool& out) {
    if (v.kind == ScalarValue::K_Bool) { out = v.tf; return true; }
    if (v.kind == ScalarValue::K_Number) { out = v.exact ? !v.dec.is_zero() : std::fabs(v.number) > 1e-12; return true; }
    if (v.kind == ScalarValue::K_String) {
        const std::string U = up(trim(v.text));
        if (U == ".T." || U == "T" || U == "TRUE" || U == "1") { out = true; return true; }
        if (U == ".F." || U == "F" || U == "FALSE" || U == "0" || U.empty()) { out = false; return true; }
    }
    return false;
}

// Internal scalar serialization for expression/function transfer.
//
// IMPORTANT:
//   This is not a display formatter. Function-call arguments are evaluated as
//   ScalarValue objects, then serialized through this helper before being passed
//   into the registered built-in function tables. Therefore numeric output here
//   must stay in canonical engine form, e.g. "1000", not presentation form such
//   as "1,000". Use the classic C locale explicitly so process/user locale
//   settings cannot inject thousands separators into internal argument strings.
static std::string scalar_to_string(const ScalarValue& v) {
    switch (v.kind) {
        case ScalarValue::K_String: return v.text;
        case ScalarValue::K_Number: {
            if (v.exact) return dottalk::expr::exact_to_text(v.dec);
            const double iv = std::floor(v.number);
            if (std::fabs(v.number - iv) < 1e-9) {
                std::ostringstream o;
                o.imbue(std::locale::classic());
                o << static_cast<long long>(iv);
                return o.str();
            }
            std::ostringstream o;
            o.imbue(std::locale::classic());
            o << std::fixed << std::setprecision(10) << v.number;
            std::string s = o.str();
            while (!s.empty() && s.find('.') != std::string::npos && s.back() == '0') s.pop_back();
            if (!s.empty() && s.back() == '.') s.pop_back();
            return s.empty() ? "0" : s;
        }
        case ScalarValue::K_Bool: return v.tf ? ".T." : ".F.";
        case ScalarValue::K_Array:
            // Compact identity form; ARRAY LIST (M3) renders full contents. Arrays are
            // not a scalar function-argument type -- this is display/placeholder only.
            return "{array:" + std::to_string(dottalk::array::length(v.arr)) + "}";
        default: return {};
    }
}

// AIF-201 U2 (2026-12-14). A builtin that REFUSES (TRANSFORM with an
// unsupported picture, a date function given a blank date) throws one sentence
// saying why. Before this the catches below dropped it and FORMULA said only
// "function evaluation failed". The sentence is kept here and appended by
// eval_rhs; a failure that throws nothing keeps the old wording exactly.
static thread_local std::string g_fn_refusal;
static void note_fn_error(const std::exception& e) {
    if (g_fn_refusal.empty() && e.what() && *e.what()) g_fn_refusal = e.what();
}

static bool call_date_builtin(const std::string& name_upper, const std::vector<std::string>& argv, std::string& out) {
    const auto* specs = dottalk::expr::date_fn_specs();
    const std::size_t n = dottalk::expr::date_fn_specs_count();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& s = specs[i];
        if (name_upper == s.name) {
            const int argc = static_cast<int>(argv.size());
            if (argc < spec_min_args(s) || argc > spec_max_args(s)) return false;
            try { out = s.fn(argv); return true; } catch (const std::exception& e) { note_fn_error(e); return false; } catch (...) { return false; }
        }
    }
    return false;
}

static bool call_string_builtin(const std::string& name_upper, const std::vector<std::string>& argv, std::string& out) {
    const auto* specs = dottalk::expr::string_fn_specs();
    const std::size_t n = dottalk::expr::string_fn_specs_count();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& s = specs[i];
        if (name_upper == s.name) {
            const int argc = static_cast<int>(argv.size());
            if (argc < spec_min_args(s) || argc > spec_max_args(s)) return false;
            try { out = s.fn(argv); return true; } catch (const std::exception& e) { note_fn_error(e); return false; } catch (...) { return false; }
        }
    }
    return false;
}

static bool call_custom_builtin(const std::string& name_upper, const std::vector<std::string>& argv, std::string& out) {
    if (const auto* c = dottalk::expr::find_custom_fn(name_upper)) {
        const int argc = static_cast<int>(argv.size());
        if (argc < c->minArgs || argc > c->maxArgs) return false;
        try { out = c->eval(argv); return true; } catch (const std::exception& e) { note_fn_error(e); return false; } catch (...) { return false; }
    }
    return false;
}

static bool call_error_builtin(const std::string& name_upper, const std::vector<std::string>& argv, std::string& out) {
    const auto* specs = dottalk::expr::error_fn_specs();
    const std::size_t n = dottalk::expr::error_fn_specs_count();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& s = specs[i];
        if (name_upper == s.name) {
            const int argc = static_cast<int>(argv.size());
            if (argc < spec_min_args(s) || argc > spec_max_args(s)) return false;
            try { out = s.fn(argv); return true; } catch (const std::exception& e) { note_fn_error(e); return false; } catch (...) { return false; }
        }
    }
    return false;
}

static bool call_numeric_builtin(const std::string& name_upper, const std::vector<std::string>& argv, std::string& out) {
    const auto* specs = dottalk::expr::numeric_fn_specs();
    const std::size_t n = dottalk::expr::numeric_fn_specs_count();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& s = specs[i];
        if (name_upper == s.name) {
            const int argc = static_cast<int>(argv.size());
            if (argc < spec_min_args(s) || argc > spec_max_args(s)) return false;
            try { out = s.fn(argv); return true; } catch (const std::exception& e) { note_fn_error(e); return false; } catch (...) { return false; }
        }
    }
    return false;
}

// ROUND on the digits, as SQLSEL and FOR do it: an exact value, or a double
// read at 15 digits (rule 4), half away from zero. False leaves the call to the
// built-in, which owns the refusals (text that is no number, a fraction of
// places).
static bool round_exactly(const std::vector<ScalarValue>& args, ScalarValue& out) {
    using namespace dottalk::expr;
    if (args.empty() || args.size() > 2) return false;
    ExactDecimal value;
    double v = 0.0, places = 0.0;
    if (args[0].exact) value = args[0].dec;
    else if (args[0].kind != ScalarValue::K_String || !parse_exact_decimal(args[0].text, value)) {
        if (args[0].kind == ScalarValue::K_Bool || !as_number(args[0], v) || !exact_from_double(v, value)) return false;
    }
    if (args.size() == 2 && (!as_number(args[1], places) || places != std::floor(places))) return false;
    if (places < 100.0) value = exact_round(value, places > -100.0 ? static_cast<int>(places) : -100);
    out = make_exact(value);
    return true;
}

// AIF-218 F35, F40: finished operands of one statement, by token position.
struct JournalOperands {
    std::string expr;
    std::map<std::size_t, std::pair<std::size_t, ScalarValue>> done;
};

class ValueParser {
public:
    ValueParser(xbase::DbArea* A, const std::vector<Tok>& t) : area_(A), toks_(t) {}
    std::string user_error;      // AIF-218: why a user call gave no value
    void use_journal(dottalk::expr::UserCallJournal* j, JournalOperands* o) { journal_ = j; operands_ = o; }
    bool parse_expr(ScalarValue& out) { return parse_or(out); }
    bool at_end() const { return peek().kind == Tok::End; }
    bool zero_divisor = false;   // stopped at x / 0 (AIF-117)
private:
    xbase::DbArea* area_;
    const std::vector<Tok>& toks_;
    std::size_t pos_ = 0;
    dottalk::expr::UserCallJournal* journal_ = nullptr;
    JournalOperands* operands_ = nullptr;

    // AIF-218 F39: the typed call, beside the DEFFN seam.
    bool call_user(std::shared_ptr<const dottalk::expr::UserFnEntry> entry, std::size_t at,
                   const std::vector<ScalarValue>& values, ScalarValue& out) {
        std::vector<dottalk::array::Value> args;
        args.reserve(values.size());
        for (const auto& v : values) args.push_back(sv_to_avalue(v));
        dottalk::array::Value result;
        std::string error;
        bool ok = false;
        if (journal_) {
            if (!journal_->delivered || journal_->at != at) {
                journal_->suspended = true;
                journal_->at = at;
                journal_->pending = std::move(entry);
                journal_->args = std::move(args);
                user_error = "waiting for a call";
                return false;
            }
            journal_->delivered = false;
            ok = journal_->ok;
            result = std::move(journal_->result);
            error = std::move(journal_->error);
        } else {
            const auto& hooks = dottalk::expr::user_fn_hooks();
            if (!hooks.call) return false;
            std::string saved = std::move(g_fn_refusal);
            g_fn_refusal.clear();
            // The callee's body is not part of the index being evaluated.
            struct IndexPause {
                IndexEval* held = g_index_eval;
                IndexPause() { g_index_eval = nullptr; }
                ~IndexPause() { g_index_eval = held; }
            } pause;
            ok = hooks.call(*entry, std::move(args), area_, result, error);
            g_fn_refusal = std::move(saved);
        }
        if (!ok) { user_error = error.empty() ? std::string("function evaluation failed") : error; return false; }
        out = avalue_to_sv(result);
        return true;
    }
    const Tok& peek() const { return toks_[pos_]; }
    bool accept(Tok::Kind k) { if (peek().kind == k) { ++pos_; return true; } return false; }
    bool expect(Tok::Kind k) { return accept(k); }

    bool parse_or(ScalarValue& out) {
        if (!parse_and(out)) return false;
        while (accept(Tok::Or)) {
            ScalarValue rhs; if (!parse_and(rhs)) return false;
            bool a=false,b=false; if (!as_bool(out,a)||!as_bool(rhs,b)) return false;
            out = make_bool(a||b);
        }
        return true;
    }

    bool parse_and(ScalarValue& out) {
        if (!parse_compare(out)) return false;
        while (accept(Tok::And)) {
            ScalarValue rhs; if (!parse_compare(rhs)) return false;
            bool a=false,b=false; if (!as_bool(out,a)||!as_bool(rhs,b)) return false;
            out = make_bool(a&&b);
        }
        return true;
    }

    bool parse_compare(ScalarValue& out) {
        if (!parse_add(out)) return false;
        for (;;) {
            Tok::Kind op = peek().kind;
            if (!(op==Tok::Eq||op==Tok::Ne||op==Tok::Lt||op==Tok::Le||op==Tok::Gt||op==Tok::Ge)) return true;
            ++pos_;
            ScalarValue rhs; if (!parse_add(rhs)) return false;

            if (out.exact && rhs.exact) {
                const int c = dottalk::expr::compare_plain_numbers(
                    dottalk::expr::exact_to_text(out.dec), dottalk::expr::exact_to_text(rhs.dec));
                out = make_bool(op==Tok::Eq ? c==0 : op==Tok::Ne ? c!=0 : op==Tok::Lt ? c<0 :
                                op==Tok::Le ? c<=0 : op==Tok::Gt ? c>0 : c>=0);
                continue;
            }

            if (out.kind==ScalarValue::K_String && rhs.kind==ScalarValue::K_String &&
                looks_like_date8(out.text) && looks_like_date8(rhs.text)) {
                int cmp = out.text.compare(rhs.text);
                bool r=false;
                switch(op){
                    case Tok::Eq:r=(cmp==0);break;
                    case Tok::Ne:r=(cmp!=0);break;
                    case Tok::Lt:r=(cmp<0);break;
                    case Tok::Le:r=(cmp<=0);break;
                    case Tok::Gt:r=(cmp>0);break;
                    case Tok::Ge:r=(cmp>=0);break;
                    default:return false;
                }
                out = make_bool(r);
                continue;
            }

            double a=0,b=0;
            if (as_number(out,a) && as_number(rhs,b)) {
                bool r=false;
                switch(op){
                    case Tok::Eq:r=(std::fabs(a-b)<1e-9);break;
                    case Tok::Ne:r=!(std::fabs(a-b)<1e-9);break;
                    case Tok::Lt:r=(a<b);break;
                    case Tok::Le:r=(a<=b);break;
                    case Tok::Gt:r=(a>b);break;
                    case Tok::Ge:r=(a>=b);break;
                    default:return false;
                }
                out = make_bool(r);
                continue;
            }

            std::string sa=scalar_to_string(out), sb=scalar_to_string(rhs);
            int cmp=sa.compare(sb);
            bool r=false;
            switch(op){
                case Tok::Eq:r=(cmp==0);break;
                case Tok::Ne:r=(cmp!=0);break;
                case Tok::Lt:r=(cmp<0);break;
                case Tok::Le:r=(cmp<=0);break;
                case Tok::Gt:r=(cmp>0);break;
                case Tok::Ge:r=(cmp>=0);break;
                default:return false;
            }
            out = make_bool(r);
        }
    }

    bool parse_add(ScalarValue& out) {
        if (!parse_mul(out)) return false;
        for (;;) {
            if (accept(Tok::Plus)) {
                ScalarValue rhs; if (!parse_mul(rhs)) return false;
                // Before the date rule: an N(8) value has eight digits too, and
                // 20261231 + 1 gave 20270101.
                if (out.exact && rhs.exact) {
                    out = make_exact(dottalk::expr::exact_add(out.dec, rhs.dec));
                    continue;
                }
                if (out.kind==ScalarValue::K_String && looks_like_date8(out.text)) {
                    double days=0; if (!as_number(rhs,days)) return false;
                    std::string added;
                    if (!call_date_builtin("DATEADD", {out.text, std::to_string((int)std::llround(days))}, added)) return false;
                    out = make_string(added);
                    continue;
                }
                double a=0,b=0;
                if (as_number(out,a) && as_number(rhs,b)) out = make_number(a+b);
                else out = make_string(scalar_to_string(out)+scalar_to_string(rhs));
                continue;
            }
            if (accept(Tok::Minus)) {
                ScalarValue rhs; if (!parse_mul(rhs)) return false;
                if (out.exact && rhs.exact) {
                    out = make_exact(dottalk::expr::exact_sub(out.dec, rhs.dec));
                    continue;
                }
                if (out.kind==ScalarValue::K_String && looks_like_date8(out.text)) {
                    double days=0;
                    if (as_number(rhs,days)) {
                        std::string added;
                        if (!call_date_builtin("DATEADD", {out.text, std::to_string(-(int)std::llround(days))}, added)) return false;
                        out = make_string(added);
                        continue;
                    }
                }
                if (out.kind==ScalarValue::K_String && rhs.kind==ScalarValue::K_String &&
                    looks_like_date8(out.text) && looks_like_date8(rhs.text)) {
                    std::string diff;
                    if (!call_date_builtin("DATEDIFF", {out.text, rhs.text}, diff)) return false;
                    double dv=0; if (!parse_double_strict(diff,dv)) return false;
                    out = make_number(dv);
                    continue;
                }
                double a=0,b=0;
                if (!as_number(out,a) || !as_number(rhs,b)) return false;
                out = make_number(a-b);
                continue;
            }
            return true;
        }
    }

    bool parse_mul(ScalarValue& out) {
        if (!parse_unary(out)) return false;
        for (;;) {
            if (accept(Tok::Star)) {
                ScalarValue rhs; if (!parse_unary(rhs)) return false;
                if (out.exact && rhs.exact) {
                    out = make_exact(dottalk::expr::exact_mul(out.dec, rhs.dec));
                    continue;
                }
                double a=0,b=0; if(!as_number(out,a)||!as_number(rhs,b)) return false;
                out=make_number(a*b);
                continue;
            }
            if (accept(Tok::Slash)) {
                ScalarValue rhs; if (!parse_unary(rhs)) return false;
                double a=0,b=0; if(!as_number(out,a)||!as_number(rhs,b)) return false;
                if (b==0.0) { zero_divisor=true; return false; }   // the compiled path tells a 0 from a blank
                out=make_number(a/b);
                continue;
            }
            return true;
        }
    }

    bool parse_unary(ScalarValue& out) {
        if (accept(Tok::Not)) {
            if(!parse_unary(out)) return false;
            bool b=false; if(!as_bool(out,b)) return false;
            out=make_bool(!b);
            return true;
        }
        if (accept(Tok::Plus)) {
            if(!parse_unary(out)) return false;
            if (out.exact) { out=make_exact(out.dec); return true; }
            double d=0; if(!as_number(out,d)) return false;
            out=make_number(+d);
            return true;
        }
        if (accept(Tok::Minus)) {
            if(!parse_unary(out)) return false;
            if (out.exact) { out=make_exact(dottalk::expr::exact_negate(out.dec)); return true; }
            double d=0; if(!as_number(out,d)) return false;
            out=make_number(-d);
            return true;
        }
        return parse_postfix(out);
    }

    // Postfix one-based subscripting: `<array>[ index ]`, chainable (`$m[1][2]`).
    // Applies to any primary that evaluates to an array -- most importantly `$A[n]`
    // and `{…}[n]`. Out-of-range / non-integer / non-array subscripts fail the parse
    // (surfaced as an evaluation error); AIF-036 message-catalog routing is M1b-3.
    bool parse_postfix(ScalarValue& out) {
        const std::size_t at = pos_;
        const bool started_ident = peek().kind == Tok::Ident;
        if (operands_) {
            if (auto it = operands_->done.find(at); it != operands_->done.end()) {
                pos_ = it->second.first;
                out = it->second.second;
                return true;
            }
        }
        if (!parse_primary(out)) return false;
        bool had_subscript = false;
        while (accept(Tok::LBrack)) {
            had_subscript = true;
            ScalarValue idx;
            if (!parse_expr(idx)) return false;
            if (!expect(Tok::RBrack)) return false;
            if (out.kind != ScalarValue::K_Array || !out.arr) return false;
            double d = 0.0;
            if (!as_number(idx, d)) return false;
            dottalk::array::Value elem;
            dottalk::array::ArrayError e;
            if (!dottalk::array::get(out.arr, static_cast<std::int64_t>(d), elem, e)) return false;
            out = avalue_to_sv(elem);
        }
        if (operands_ && (started_ident || had_subscript)) {
            operands_->done[at] = {pos_, out};
        }
        return true;
    }

    bool parse_primary(ScalarValue& out) {
        return parse_primary_once(out);
    }

    bool parse_primary_once(ScalarValue& out) {
        const Tok& t = peek();

        if (t.kind == Tok::String) {
            out = make_string(t.text);
            ++pos_;
            return true;
        }

        if (t.kind == Tok::Number) {
            if (dottalk::expr::is_plain_number_text(t.text)) {
                dottalk::expr::ExactDecimal dec;
                if (!dottalk::expr::parse_exact_decimal(t.text, dec)) throw dottalk::expr::ExactOverflow();
                out=make_exact(dec);
            } else {
                double d=0;
                if(!parse_double_strict(t.text,d)) return false;
                out=make_number(d);
            }
            ++pos_;
            return true;
        }

        if (accept(Tok::LParen)) {
            if(!parse_expr(out)) return false;
            if(!expect(Tok::RParen)) return false;
            return true;
        }

        // Array literal: {} , {a, b, c}, nested {1, {2, 3}}. Each element is a full
        // expression; elements are added through the central array API (AIF-037), so
        // one-based indexing and shared-reference semantics come for free.
        if (accept(Tok::LBrace)) {
            auto arr = dottalk::array::create_empty();
            if (!accept(Tok::RBrace)) {
                while (true) {
                    ScalarValue el;
                    if (!parse_expr(el)) return false;
                    dottalk::array::Value appended;
                    dottalk::array::ArrayError e;
                    if (!dottalk::array::add(arr, sv_to_avalue(el), appended, e)) return false;
                    if (accept(Tok::Comma)) continue;
                    if (!expect(Tok::RBrace)) return false;
                    break;
                }
            }
            out = make_array(arr);
            return true;
        }

        if (t.kind == Tok::Ident) {
            std::string ident=t.text;
            const std::size_t call_at = pos_;
            ++pos_;

            if (accept(Tok::LParen)) {
                // AIF-169 marker line (owner card 2026-11-29): the cursor
                // functions read the AREA, not their arguments, so the string
                // builtin tables below cannot hold them. Without them a '?'
                // marker naming one fell to the predicate evaluator and printed
                // a bare 0 with its label gone. Answered here from the same
                // DbArea accessors the predicate path's record view reads.
                if (area_ && area_->isOpen()) {
                    const std::string cu = up(ident);
                    if (peek().kind == Tok::RParen &&
                        (cu == "RECNO" || cu == "RECCOUNT" || cu == "EOF" ||
                         cu == "BOF" || cu == "FOUND" || cu == "DELETED")) {
                        ++pos_;
                        if (cu == "RECNO")         out = make_number(static_cast<double>(area_->recno64()));
                        else if (cu == "RECCOUNT") out = make_number(static_cast<double>(area_->recCount64()));
                        else if (cu == "EOF")      out = make_bool(area_->eof());
                        else if (cu == "BOF")      out = make_bool(area_->bof());
                        else if (cu == "FOUND")    out = make_bool(area_->found());
                        else                       out = make_bool(area_->isDeleted());
                        return true;
                    }
                    // ISNULL(<field>): the argument is a field NAME and is not
                    // evaluated -- a NULL and a blank both read "", so an
                    // evaluated argument could not tell them apart (catalog
                    // entry ISNULL). Anything but a known field falls through,
                    // and the predicate path refuses it as before.
                    if (cu == "ISNULL" && peek().kind == Tok::Ident &&
                        toks_[pos_ + 1].kind == Tok::RParen) {
                        const int fld = field_index_ci(*area_, peek().text);
                        if (fld > 0) {
                            pos_ += 2;
                            out = make_bool(area_->fieldIsNullable(fld) && area_->fieldIsNull(fld));
                            return true;
                        }
                    }
                }

                std::vector<std::string> args;
                std::vector<ScalarValue> values;
                if (!accept(Tok::RParen)) {
                    while (true) {
                        ScalarValue av;
                        if(!parse_expr(av)) return false;
                        args.push_back(scalar_to_string(av));
                        values.push_back(av);
                        if (accept(Tok::Comma)) continue;
                        if(!expect(Tok::RParen)) return false;
                        break;
                    }
                }

                const std::string fn = up(ident);
                std::string result;

                // AIF-218: a user function's name is never a built-in's (F30).
                if (dottalk::expr::any_user_fn()) {
                    if (auto user = dottalk::expr::find_user_fn(fn)) return call_user(std::move(user), call_at, values, out);
                }

                if (fn == "ROUND" && round_exactly(values, out)) return true;

                if (call_string_builtin(fn,args,result)) {
                    const std::string U=up(result);
                    if (fn=="LIKE" || fn=="$") out=make_bool(U==".T."||U=="T"||U=="TRUE"||U=="1");
                    else {
                        out=make_string(result);
                        out.numeric_text = g_index_eval && g_index_eval->numeric_fn && g_index_eval->numeric_fn(fn);
                    }
                    return true;
                }

                if (call_date_builtin(fn,args,result)) {
                    out=make_string(result);
                    out.numeric_text = g_index_eval && g_index_eval->numeric_fn && g_index_eval->numeric_fn(fn);
                    return true;
                }

                if (call_numeric_builtin(fn,args,result)) {
                    if (fn=="BETWEEN") {
                        const std::string U = up(result);
                        out = make_bool(U==".T."||U=="T"||U=="TRUE"||U=="1");
                    } else {
                        double d = 0.0;
                        if (parse_double_strict(result, d)) out = make_number(d);
                        else out = make_string(result);
                    }
                    return true;
                }

                if (call_error_builtin(fn,args,result)) {
                    if (fn == "ERROR_GEN") {
                        double d = 0.0;
                        if (parse_double_strict(result, d)) out = make_number(d);
                        else out = make_string(result);
                    } else {
                        out = make_string(result);
                    }
                    return true;
                }

                if (call_custom_builtin(fn,args,result)) {
                    out = make_string(result);
                    return true;
                }

                return false;
            }

            if (area_ && area_->isOpen()) {
                int fld = field_index_ci(*area_, ident);
                if (fld > 0) {
                    // AIF-169 marker line (Windows run 2026-11-30, FM_11): a
                    // logical field is a logical VALUE, so "label:" + FLAG
                    // joins as .T./.F. rather than the stored byte "T". A
                    // blank logical reads .F. (VFP); a NULL cell keeps the
                    // empty text it always produced here.
                    const auto& fdef = area_->fields()[static_cast<std::size_t>(fld - 1)];
                    if ((fdef.type == 'L' || fdef.type == 'l') &&
                        !(area_->fieldIsNullable(fld) && area_->fieldIsNull(fld))) {
                        const std::string U = up(trim(area_->get(fld)));
                        out = make_bool(U == "T" || U == "Y" || U == ".T.");
                        return true;
                    }
                    out = make_string(get_logical_field_text(*area_, fld));
                    const char ft = static_cast<char>(std::toupper(static_cast<unsigned char>(fdef.type)));
                    if (ft == 'N' || ft == 'Y' || ft == 'I')   // the text stays what a bare field shows
                        out.exact = dottalk::expr::parse_exact_decimal(out.text, out.dec);
                    if (g_index_eval) out.numeric_text = (ft == 'N' || ft == 'Y' || ft == 'I' || ft == 'F' || ft == 'B');
                    return true;
                }
            }

            // DotScript memory variables ($name). The `$` sigil is unambiguous -- a
            // field name never begins with `$` -- so this resolution is additive and
            // cannot shadow a field. Variables are stored under the sigil-stripped,
            // case-insensitive name (see cmd_VAR). Scalars cross as chars/double per
            // the family's char-compat contract; an array binds by shared reference so
            // `$a[n]` subscripting (parse_postfix) works, and whole-array use renders as
            // the {array:N} identity placeholder.
            if (!ident.empty() && ident[0] == '$') {
                dottalk::dotscript::Value mv;
                if (dottalk::dotscript::session_vars().get(ident.substr(1), mv)) {
                    if (std::holds_alternative<bool>(mv)) {
                        out = make_bool(std::get<bool>(mv)); return true;
                    }
                    if (std::holds_alternative<double>(mv)) {
                        out = make_number(std::get<double>(mv)); return true;
                    }
                    if (std::holds_alternative<std::string>(mv)) {
                        out = make_string(std::get<std::string>(mv)); return true;
                    }
                    if (std::holds_alternative<dottalk::array::ArrayRef>(mv)) {
                        // Real array value: subscripting ($a[n]) and identity are
                        // preserved. Whole-array display renders as {array:N}.
                        out = make_array(std::get<dottalk::array::ArrayRef>(mv));
                        return true;
                    }
                    // NIL (or unset) -> empty scalar.
                    out = ScalarValue{};
                    return true;
                }
            }

            const std::string U = up(ident);
            if (U=="TRUE"||U=="T") { out=make_bool(true); return true; }
            if (U=="FALSE"||U=="F") { out=make_bool(false); return true; }

            out=make_string(ident);
            return true;
        }

        return false;
    }
};

static dottalk::expr::EvalValue scalar_to_eval(const ScalarValue& v) {
    dottalk::expr::EvalValue ev;
    switch (v.kind) {
        case ScalarValue::K_Bool:
            ev.kind = dottalk::expr::EvalValue::K_Bool;
            ev.tf = v.tf;
            break;
        case ScalarValue::K_Number:
            ev.kind = dottalk::expr::EvalValue::K_Number;
            ev.number = v.number;
            if (v.exact) ev.digits = dottalk::expr::exact_to_text(v.dec);
            break;
        case ScalarValue::K_String:
            if (looks_like_date8(v.text)) {
                ev.kind = dottalk::expr::EvalValue::K_Date;
                ev.date8 = static_cast<std::int32_t>(std::strtol(v.text.c_str(), nullptr, 10));
            } else {
                ev.kind = dottalk::expr::EvalValue::K_String;
                ev.text = v.text;
            }
            break;
        case ScalarValue::K_Array:
            // No array kind in EvalValue; surface the identity placeholder so `? $a`
            // displays instead of tripping the eval-failure path. Element access
            // ($a[n]) yields a scalar and never reaches this branch.
            ev.kind = dottalk::expr::EvalValue::K_String;
            ev.text = "{array:" + std::to_string(dottalk::array::length(v.arr)) + "}";
            break;
        default:
            ev.kind = dottalk::expr::EvalValue::K_None;
            break;
    }
    return ev;
}

static bool eval_scalar_expr(xbase::DbArea* A, const std::string& exprText, dottalk::expr::EvalValue& out,
                             bool* zero_divisor = nullptr) {
    bool stopped_early = false;
    auto toks = lex_value_expr(exprText, &stopped_early);
    if (stopped_early) return false;   // a prefix is not the expression (R115)
    ValueParser p(A, toks);
    ScalarValue v;
    const bool parsed = p.parse_expr(v);
    if (zero_divisor) *zero_divisor = p.zero_divisor;
    if (!parsed) return false;
    if (!p.at_end()) return false;
    out = scalar_to_eval(v);
    return true;
}

// AIF-218 F40: an expression that calls a user function is evaluated here,
// once, and is never retried on another evaluator.
static bool eval_user_expr(xbase::DbArea* A, const std::string& expr, const std::string& first_call,
                           ScalarValue& out, std::string& err) {
    using namespace dottalk::expr;
    if (!user_calls_allowed()) {
        err = refuse_user_call(first_call, "this expression");
        return false;
    }
    bool stopped_early = false;
    auto toks = lex_value_expr(expr, &stopped_early);
    if (stopped_early) { err = "unrecognized character in expression"; return false; }
    ValueParser p((A && A->isOpen()) ? A : nullptr, toks);
    if (UserCallJournal* j = armed_user_call_journal()) {
        if (!j->operands) {
            auto o = std::make_shared<JournalOperands>();
            o->expr = expr;
            j->operands = o;
        }
        auto* o = static_cast<JournalOperands*>(j->operands.get());
        if (o->expr == expr) p.use_journal(j, o);
    }
    try {
        if (p.parse_expr(out) && p.at_end()) return true;
    } catch (const ArithmeticRefusal& ex) {
        err = ex.what();
        return false;
    }
    if (!p.user_error.empty()) err = p.user_error;
    else if (p.zero_divisor) err = DivideByZero().what();
    else {
        err = looks_like_function_call(expr) ? "function evaluation failed" : "scalar evaluation failed";
        if (!g_fn_refusal.empty()) err += ": " + g_fn_refusal;
    }
    return false;
}

} // namespace

namespace dottalk::expr {

static EvalValue eval_rhs_or_throw(xbase::DbArea* areaOrNull,
                                   const std::string& exprText,
                                   std::string* errOut)
{
    g_fn_refusal.clear();
    const std::string expr = trim(exprText);
    if (expr.empty()) {
        if (errOut) *errOut = "empty expression";
        return {};
    }

    if (is_single_quoted_literal(expr)) {
        EvalValue ev;
        ev.kind = EvalValue::K_String;
        ev.text = strip_outer_quotes(expr);
        return ev;
    }

    if (any_user_fn()) {
        if (const std::string call = user_call_in(expr); !call.empty()) {
            ScalarValue v;
            std::string err;
            if (eval_user_expr(areaOrNull, expr, call, v, err)) return scalar_to_eval(v);
            if (errOut) *errOut = err;
            EvalValue ev;
            ev.refused = true;   // F55: no substitute value
            ev.text = err;
            return ev;
        }
    }

    const bool function_syntax = looks_like_function_call(expr);
    bool zero_divisor = false;

    if (areaOrNull && areaOrNull->isOpen()) {
        EvalValue ev;
        if (eval_scalar_expr(areaOrNull, expr, ev, &zero_divisor)) return ev;

        std::string err;
        ev = eval_any(*areaOrNull, expr, &err);
        if (ev.kind != EvalValue::K_None) return ev;
        if (ev.refused || ev.is_null) {
            if (errOut) *errOut = ev.text;
            return ev;
        }
        if (zero_divisor) throw DivideByZero();   // only this evaluator reads the expression

        if (errOut) {
            if (!err.empty()) {
                *errOut = err;
            } else if (function_syntax) {
                *errOut = "function evaluation failed";
                if (!g_fn_refusal.empty()) *errOut += ": " + g_fn_refusal;
            } else if (!ev.text.empty()) {
                // The predicate evaluator's own reason (for example an
                // operator/operand type mismatch); before 2026-11-29 it was
                // dropped and FORMULA said only "evaluation failed". A bare
                // function call keeps its established wording above.
                *errOut = ev.text;
            } else {
                *errOut = "evaluation failed";
            }
        }
        return {};
    }

    EvalValue ev;
    if (eval_scalar_expr(nullptr, expr, ev, &zero_divisor)) return ev;
    if (zero_divisor) throw DivideByZero();
    if (errOut) {
        *errOut = function_syntax ? "function evaluation failed" : "scalar evaluation failed";
        if (function_syntax && !g_fn_refusal.empty()) *errOut += ": " + g_fn_refusal;
    }
    return {};
}

EvalValue eval_rhs(xbase::DbArea* areaOrNull,
                   const std::string& exprText,
                   std::string* errOut)
{
    if (errOut) errOut->clear();
    try {
        return eval_rhs_or_throw(areaOrNull, exprText, errOut);
    } catch (const ArithmeticRefusal& ex) {   // rule 6: say why, never a double instead
        if (errOut) *errOut = ex.what();
        EvalValue ev;
        ev.refused = true;
        ev.text = ex.what();
        return ev;
    }
}

bool eval_rhs_avalue(xbase::DbArea* areaOrNull,
                     const std::string& exprText,
                     dottalk::array::Value& out,
                     std::string* errOut)
{
    if (errOut) errOut->clear();
    const std::string expr = trim(exprText);
    if (expr.empty()) {
        if (errOut) *errOut = "empty expression";
        return false;
    }
    if (is_single_quoted_literal(expr)) {
        out = dottalk::array::Value{strip_outer_quotes(expr)};
        return true;
    }
    if (any_user_fn()) {
        if (const std::string call = user_call_in(expr); !call.empty()) {
            g_fn_refusal.clear();
            ScalarValue v;
            std::string err;
            if (!eval_user_expr(areaOrNull, expr, call, v, err)) {
                if (errOut) *errOut = err;
                return false;
            }
            out = sv_to_avalue(v);
            return true;
        }
    }
    // Field-aware only when the area is actually open (mirrors eval_rhs).
    xbase::DbArea* area = (areaOrNull && areaOrNull->isOpen()) ? areaOrNull : nullptr;

    // Parse once with the array-preserving ScalarValue path so an ArrayRef survives.
    bool stopped_early = false;
    auto toks = lex_value_expr(expr, &stopped_early);
    if (stopped_early) {
        if (errOut) *errOut = "unrecognized character in expression";
        return false;
    }
    ValueParser p(area, toks);
    ScalarValue v;
    try {
        if (p.parse_expr(v) && p.at_end()) {
            out = sv_to_avalue(v);
            return true;
        }
    } catch (const ArithmeticRefusal& ex) {
        if (errOut) *errOut = ex.what();
        return false;
    }
    if (p.zero_divisor) {
        if (errOut) *errOut = DivideByZero().what();
        return false;
    }
    if (errOut) *errOut = "scalar evaluation failed";
    return false;
}

bool eval_rhs_index(xbase::DbArea* areaOrNull,
                    const std::string& exprText,
                    dottalk::array::Value& out,
                    std::string* errOut,
                    bool (*numeric_fn)(const std::string&))
{
    IndexEval state{numeric_fn, false, {}};
    struct Restore {
        IndexEval* saved;
        ~Restore() { g_index_eval = saved; }
    } restore{g_index_eval};
    g_index_eval = &state;
    if (!eval_rhs_avalue(areaOrNull, exprText, out, errOut)) return false;
    if (state.seen) out = std::move(state.view);
    return true;
}

} // namespace dottalk::expr