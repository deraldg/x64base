// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: calling DotScript's built-in functions from Dot, with typed values
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_builtin.hpp"

#include "dot/dot_agent.hpp"
#include "dot/dot_minidb.hpp"

#include "cli/expr/fn_date.hpp"
#include "cli/expr/fn_error.hpp"
#include "cli/expr/fn_numeric.hpp"
#include "cli/expr/fn_string.hpp"
#include "cli/expr/function_signature.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dottalk::dot {

namespace {

using namespace dottalk::expr;

const BuiltinFnSpec* find_spec(const std::string& name)
{
    const std::pair<const BuiltinFnSpec*, std::size_t> tables[] = {{string_fn_specs(), string_fn_specs_count()},
                                                                   {date_fn_specs(), date_fn_specs_count()},
                                                                   {numeric_fn_specs(), numeric_fn_specs_count()},
                                                                   {error_fn_specs(), error_fn_specs_count()}};
    for (const auto& [specs, count] : tables)
        for (std::size_t i = 0; i < count; ++i) if (name == specs[i].name) return &specs[i];
    return nullptr;
}

// The built-ins take and give text. A double keeps all its digits.
std::string as_text(const Value& v)
{
    if (auto* d = std::get_if<double>(&v)) {
        char text[40];
        std::snprintf(text, sizeof text, "%.15g", *d);
        if (std::strtod(text, nullptr) != *d) std::snprintf(text, sizeof text, "%.17g", *d);
        return text;
    }
    if (auto* d = std::get_if<Date>(&v)) return date8(*d);
    if (std::holds_alternative<DateTime>(v)) {
        std::string digits;
        for (char c : show(v)) if (c >= '0' && c <= '9') digits += c;
        return digits;
    }
    return show(v);
}

// A declared argument of any type, or one that only says it is text.
bool takes(const FunctionArg& arg, const Value& v)
{
    const bool text = std::holds_alternative<std::string>(v);
    const bool plain = v.index() < 7;   // not an array or an object
    switch (arg.type) {
    case 'N': return is_number(v);
    case 'D': return std::holds_alternative<Date>(v) || std::holds_alternative<DateTime>(v);
    case 'L': return std::holds_alternative<bool>(v);
    case 'X': return text || (plain && std::strcmp(arg.name, "value") == 0);
    default: return text;
    }
}

Exact whole(const Exact& v)   // without its decimals
{
    const Exact r = exact_round(v, 0);
    const Exact over = exact_sub(r, v);
    if (over.is_zero() || over.negative != v.negative) return r;
    return exact_sub(r, Exact{0, 1, 0, v.negative});
}

// The numeric functions that an exact number leaves exact.
bool exactly(const std::string& name, const std::vector<Value>& args, Value& out)
{
    std::vector<Exact> n;
    for (const Value& v : args) {
        Exact d;
        if (auto* e = std::get_if<Exact>(&v)) d = *e;
        else if (name != "ROUND" || !exact_from_double(std::get<double>(v), d)) return false;
        n.push_back(d);
    }
    if (name == "ABS") { out = n[0].negative ? exact_negate(n[0]) : n[0]; return true; }
    if (name == "INT") { out = whole(n[0]); return true; }
    if (name == "CEILING" || name == "FLOOR") {
        Exact w = whole(n[0]);
        const bool up = name == "CEILING";
        if (!exact_sub(n[0], w).is_zero() && n[0].negative != up) w = exact_add(w, Exact{0, 1, 0, !up});
        out = w;
        return true;
    }
    if (name == "MIN" || name == "MAX") {
        Value best = n[0];
        for (const Exact& d : n) if (compare_numbers(d, best) * (name == "MIN" ? 1 : -1) < 0) best = d;
        out = best;
        return true;
    }
    if (name == "ROUND") {
        const double places = n.size() > 1 ? exact_to_double(n[1]) : 0;
        if (n.size() > 1 && compare_numbers(whole(n[1]), n[1]) != 0) return false;   // the built-in refuses it
        out = exact_round(n[0], static_cast<int>(std::max(-100.0, std::min(100.0, places))));
        return true;
    }
    return false;
}

Value read_result(const std::string& name, const FunctionSignature& sig, const std::string& text)
{
    if (sig.result == 'L') {
        return text == ".T." || text == "T" || text == "TRUE" || text == "1";
    }
    if (sig.result == 'D' || sig.result == 'T') {
        Value v;
        if (from_date8(text, v)) return v;
        return {};   // the blank date of a text that is no date
    }
    if (sig.result != 'N') return text;
    Exact exact;
    const bool floating = sig.rule == WidthRule::Number && name != "MOD" && name != "ROUND";
    if (!floating && parse_exact_decimal(text, exact)) return exact;
    char* end = nullptr;
    const double d = std::strtod(text.c_str(), &end);
    if (end == text.c_str()) return {};
    return d;
}

} // namespace

Value call_builtin(const std::string& name, const std::vector<Value>& args)
{
    if (name == "AGENT") return agent_object(args[0]);
    if (name == "MINIDB") return stored_minidb(args[0]);
    if (name == "COALESCE" || name == "NVL" || name == "IFNULL") {
        for (const Value& v : args) if (!is_null(v)) return v;
        return {};
    }
    if (name == "NULLIF") return is_true(compare("=", args[0], args[1])) ? Value{} : args[0];

    const FunctionSignature& sig = *find_function_signature(name);
    for (std::size_t i = 0; i < args.size(); ++i) {
        const FunctionArg& arg = sig.args[std::min(i, sig.args.size() - 1)];
        if (!is_null(args[i]) && !takes(arg, args[i])) wrong_kind(name, args[i]);
    }
    if (std::any_of(args.begin(), args.end(), is_null)) return {};
    try {
        Value out;
        if (!args.empty() && std::all_of(args.begin(), args.end(), is_number) && exactly(name, args, out)) return out;
        std::vector<std::string> texts;
        for (const Value& v : args) texts.push_back(as_text(v));
        return read_result(name, sig, find_spec(name)->fn(texts));
    } catch (const DivideByZero&) {
        raise(Message::DotDivideZero);
    } catch (const ExactOverflow&) {
        raise(Message::DotNumberRange);
    } catch (const std::exception& e) {
        raise(Message::DotFunction, {{"name", name}, {"reason", e.what()}});
    }
}

} // namespace dottalk::dot
