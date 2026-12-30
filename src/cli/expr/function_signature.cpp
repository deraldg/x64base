// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: declared argument and result types of the expression functions
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// src/cli/expr/function_signature.cpp
#include "cli/expr/function_signature.hpp"

#include "cli/expr/fn_date.hpp"
#include "cli/expr/fn_numeric.hpp"
#include "cli/expr/fn_error.hpp"
#include "cli/expr/fn_string.hpp"
#include "cli/expr/function_catalog.hpp"

#include <algorithm>
#include <cctype>

namespace dottalk::expr {
namespace {

std::string upcopy(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

constexpr bool kOptional = false;

const std::vector<FunctionSignature>& table()
{
    using R = WidthRule;
    // name, arguments, result type, width rule, width, arg, arg2, deterministic
    static const std::vector<FunctionSignature> t = {
        // ---- text ----
        {"UPPER",     {{"text", 'X'}}, 'C', R::Arg, 0, 1},
        {"LOWER",     {{"text", 'X'}}, 'C', R::Arg, 0, 1},
        {"PROPER",    {{"text", 'X'}}, 'C', R::Arg, 0, 1},
        {"ALLTRIM",   {{"text", 'X'}}, 'C', R::Arg, 0, 1},
        {"LTRIM",     {{"text", 'X'}}, 'C', R::Arg, 0, 1},
        {"RTRIM",     {{"text", 'X'}}, 'C', R::Arg, 0, 1},
        {"TRIM",      {{"text", 'X'}}, 'C', R::Arg, 0, 1},
        {"LEFT",      {{"text", 'X'}, {"count", 'N'}}, 'C', R::ArgCapped, 0, 1, 2},
        {"RIGHT",     {{"text", 'X'}, {"count", 'N'}}, 'C', R::ArgCapped, 0, 1, 2},
        {"SUBSTR",    {{"text", 'X'}, {"start", 'N'}, {"count", 'N', kOptional}}, 'C', R::ArgCapped, 0, 1, 3},
        {"PADL",      {{"text", 'X'}, {"length", 'N'}, {"fill", 'C', kOptional}}, 'C', R::Value, 0, 2},
        {"PADR",      {{"text", 'X'}, {"length", 'N'}, {"fill", 'C', kOptional}}, 'C', R::Value, 0, 2},
        {"PADC",      {{"text", 'X'}, {"length", 'N'}, {"fill", 'C', kOptional}}, 'C', R::Value, 0, 2},
        {"STUFF",     {{"text", 'X'}, {"start", 'N'}, {"count", 'N'}, {"replacement", 'X'}}, 'C', R::SumOf, 0, 1, 4},
        {"STRTRAN",   {{"text", 'X'}, {"find", 'C'}, {"replacement", 'C'}}, 'C', R::Unknown},
        {"CHRTRAN",   {{"text", 'X'}, {"from", 'C'}, {"to", 'C'}}, 'C', R::Arg, 0, 1},
        {"CONCAT",    {{"text", 'X', true, true}}, 'C', R::Sum},
        {"STRCAT",    {{"text", 'X', true, true}}, 'C', R::Sum},
        {"REPLICATE", {{"text", 'X'}, {"count", 'N'}}, 'C', R::ArgTimes, 0, 1, 2},
        {"SPACE",     {{"count", 'N'}}, 'C', R::Value, 0, 1},
        {"CHR",       {{"code", 'N'}}, 'C', R::Fixed, 1},
        {"SOUNDEX",   {{"text", 'X'}}, 'C', R::Fixed, 4},
        {"SHA256",    {{"value", 'X'}}, 'C', R::Fixed, 64},
        {"STR",       {{"number", 'N'}, {"width", 'N', kOptional}, {"decimals", 'N', kOptional}}, 'C', R::Value, 10, 2},
        {"TRANSFORM", {{"value", 'X'}, {"picture", 'C', kOptional}}, 'C', R::Unknown},
        // ---- numbers read from text ----
        {"LEN",          {{"text", 'X'}}, 'N', R::Fixed, 10},
        {"LENGTH",       {{"value", 'X'}}, 'N', R::Fixed, 10},
        {"OCTET_LENGTH", {{"value", 'X'}}, 'N', R::Fixed, 10},
        {"ASC",          {{"text", 'X'}}, 'N', R::Fixed, 3},
        {"AT",           {{"find", 'X'}, {"text", 'X'}}, 'N', R::Fixed, 10},
        {"ATC",          {{"find", 'X'}, {"text", 'X'}, {"occurrence", 'N', kOptional}}, 'N', R::Fixed, 10},
        {"RAT",          {{"find", 'X'}, {"text", 'X'}}, 'N', R::Fixed, 10},
        {"VAL",          {{"text", 'X'}}, 'N', R::Unknown},
        // ---- true or false ----
        {"EMPTY",   {{"value", 'X'}}, 'L', R::Fixed, 3},
        {"LIKE",    {{"value", 'X'}, {"pattern", 'C'}}, 'L', R::Fixed, 3},
        {"BETWEEN", {{"value", 'N'}, {"low", 'N'}, {"high", 'N'}}, 'L', R::Fixed, 3},
        // ---- files and bytes ----
        {"FILE",       {{"path", 'C'}}, 'L', R::Fixed, 3, 0, 0, false},
        {"FILETOBLOB", {{"path", 'C'}}, 'W', R::Unknown, 0, 0, 0, false},
        // ---- agent objects (AIF-204 A4; host functions, cli/agents.cpp) ----
        {"AGENT",      {{"agent", 'C'}, {"arguments", 'C', kOptional}}, 'C', R::Unknown, 0, 0, 0, false},
        {"AGENTMSG",   {}, 'C', R::Unknown, 0, 0, 0, false},
        // ---- error probe (AIF-219 M5, E4a; fn_error.cpp) ----
        {"ERROR_STATE", {{"part", 'C', kOptional}}, 'C', R::Unknown, 0, 0, 0, false},
        {"ERROR_GEN",   {}, 'N', R::Fixed, 20, 0, 0, false},
        {"BLOBTOFILE", {{"value", 'X'}, {"path", 'C'}, {"overwrite", 'L', kOptional}}, 'N', R::Fixed, 20, 0, 0, false},
        // ---- the clock ----
        {"DATE",      {{"zone", 'C', kOptional}}, 'D', R::Fixed, 8, 0, 0, false},
        {"TODAY",     {{"zone", 'C', kOptional}}, 'D', R::Fixed, 8, 0, 0, false},
        {"UDATE",     {}, 'D', R::Fixed, 8, 0, 0, false},
        {"TIME",      {{"zone", 'C', kOptional}}, 'C', R::Fixed, 6, 0, 0, false},
        {"UTIME",     {}, 'C', R::Fixed, 6, 0, 0, false},
        {"NOW",       {{"zone", 'C', kOptional}}, 'T', R::Fixed, 14, 0, 0, false},
        {"DATETIME",  {{"zone", 'C', kOptional}}, 'T', R::Fixed, 14, 0, 0, false},
        {"UNOW",      {{"digits", 'N', kOptional}}, 'T', R::Fixed, 18, 0, 0, false},
        {"UDATETIME", {{"digits", 'N', kOptional}}, 'T', R::Fixed, 18, 0, 0, false},
        {"SECONDS",   {}, 'N', R::Fixed, 9, 0, 0, false},
        // ---- dates ----
        {"CTOD",     {{"text", 'C'}}, 'D', R::Fixed, 8},
        {"DTOC",     {{"date", 'D'}, {"style", 'N', kOptional}}, 'C', R::Fixed, 10},
        {"DTOS",     {{"date", 'D'}}, 'C', R::Fixed, 8},
        {"DAY",      {{"date", 'D'}}, 'N', R::Fixed, 2},
        {"MONTH",    {{"date", 'D'}}, 'N', R::Fixed, 2},
        {"YEAR",     {{"date", 'D'}}, 'N', R::Fixed, 4},
        {"DOW",      {{"date", 'D'}}, 'N', R::Fixed, 1},
        {"CDOW",     {{"date", 'D'}}, 'C', R::Fixed, 9},
        {"CMONTH",   {{"date", 'D'}}, 'C', R::Fixed, 9},
        {"DATEADD",  {{"date", 'D'}, {"days", 'N'}}, 'D', R::Fixed, 8},
        {"DATEDIFF", {{"date", 'D'}, {"other_date", 'D'}}, 'N', R::Fixed, 8},
        {"GOMONTH",  {{"date", 'D'}, {"months", 'N'}}, 'D', R::Fixed, 8},
        // ---- arithmetic ----
        {"ABS",     {{"number", 'N'}}, 'N', R::NumberLike},
        {"INT",     {{"number", 'N'}}, 'N', R::NumberLike},
        {"CEILING", {{"number", 'N'}}, 'N', R::NumberLike},
        {"FLOOR",   {{"number", 'N'}}, 'N', R::NumberLike},
        {"ROUND",   {{"number", 'N'}, {"decimals", 'N', kOptional}}, 'N', R::Number},
        {"MIN",     {{"number", 'N'}, {"other", 'N', true, true}}, 'N', R::NumberLike},
        {"MAX",     {{"number", 'N'}, {"other", 'N', true, true}}, 'N', R::NumberLike},
        {"MOD",     {{"dividend", 'N'}, {"divisor", 'N'}}, 'N', R::Number},
        {"SQRT",    {{"number", 'N'}}, 'N', R::Number},
        {"LOG",     {{"number", 'N'}}, 'N', R::Number},
        {"LOG10",   {{"number", 'N'}}, 'N', R::Number},
        {"EXP",     {{"number", 'N'}}, 'N', R::Number},
        {"SIN",     {{"radians", 'N'}}, 'N', R::Number},
        {"COS",     {{"radians", 'N'}}, 'N', R::Number},
        {"TAN",     {{"radians", 'N'}}, 'N', R::Number},
        {"ASIN",    {{"number", 'N'}}, 'N', R::Number},
        {"ACOS",    {{"number", 'N'}}, 'N', R::Number},
        {"ATAN",    {{"number", 'N'}}, 'N', R::Number},
        {"RAND",    {}, 'N', R::Number, 0, 0, 0, false},
        // ---- the record under the cursor ----
        {"DELETED",  {}, 'L', R::Fixed, 3, 0, 0, false},
        {"EOF",      {}, 'L', R::Fixed, 3, 0, 0, false},
        {"BOF",      {}, 'L', R::Fixed, 3, 0, 0, false},
        {"FOUND",    {}, 'L', R::Fixed, 3, 0, 0, false},
        {"RECNO",    {}, 'N', R::Fixed, 20, 0, 0, false},
        {"RECCOUNT", {}, 'N', R::Fixed, 20, 0, 0, false},
        {"ISNULL",   {{"field", 'X', true, false, true}}, 'L', R::Fixed, 3, 0, 0, false},
        // ---- NULL handling: the expression parser runs these; no catalog entry yet ----
        {"COALESCE", {{"value", 'X', true, true}}, 'A', R::Widest},
        {"NVL",      {{"value", 'X'}, {"if_null", 'X'}}, 'A', R::Widest},
        {"IFNULL",   {{"value", 'X'}, {"if_null", 'X'}}, 'A', R::Widest},
        {"NULLIF",   {{"value", 'X'}, {"equal_to", 'X'}}, 'A', R::Widest},
    };
    return t;
}

const BuiltinFnSpec* find_spec(const std::string& up)
{
    const auto scan = [&](const BuiltinFnSpec* s, std::size_t n) -> const BuiltinFnSpec* {
        for (std::size_t i = 0; i < n; ++i) if (up == s[i].name) return &s[i];
        return nullptr;
    };
    if (const auto* s = scan(string_fn_specs(), string_fn_specs_count())) return s;
    if (const auto* s = scan(date_fn_specs(), date_fn_specs_count())) return s;
    if (const auto* s = scan(numeric_fn_specs(), numeric_fn_specs_count())) return s;
    return scan(error_fn_specs(), error_fn_specs_count());
}

const char* arg_name(const FunctionSignature& s, int n)
{
    return n >= 1 && n <= static_cast<int>(s.args.size()) ? s.args[static_cast<std::size_t>(n - 1)].name : "?";
}

} // namespace

const std::vector<FunctionSignature>& all_function_signatures() { return table(); }

const FunctionSignature* find_function_signature(const std::string& name)
{
    const std::string want = upcopy(name);
    for (const auto& s : table()) if (want == s.name) return &s;
    return nullptr;
}

std::optional<int> result_width(const FunctionSignature& s, const std::vector<ArgFacts>& args)
{
    const auto width = [&](int n) -> std::optional<int> {
        return n >= 1 && n <= static_cast<int>(args.size()) ? args[static_cast<std::size_t>(n - 1)].width : std::nullopt;
    };
    const auto value = [&](int n) -> std::optional<int> {
        return n >= 1 && n <= static_cast<int>(args.size()) ? args[static_cast<std::size_t>(n - 1)].value : std::nullopt;
    };
    const auto widest = [&]() -> std::optional<int> {
        int w = 0;
        for (const auto& a : args) { if (!a.width) return std::nullopt; w = std::max(w, *a.width); }
        return args.empty() ? std::nullopt : std::optional<int>(w);
    };
    // A product or sum past this is not a column width; say it is not known.
    const auto bounded = [](long long w) -> std::optional<int> {
        return w < 0 ? std::optional<int>(0) : w > 1000000 ? std::nullopt : std::optional<int>(static_cast<int>(w));
    };
    switch (s.rule) {
        case WidthRule::Fixed:   return s.width;
        case WidthRule::Arg:     return width(s.arg);
        case WidthRule::Value:
            if (static_cast<int>(args.size()) < s.arg) return s.width > 0 ? std::optional<int>(s.width) : std::nullopt;
            return value(s.arg) ? bounded(*value(s.arg)) : std::nullopt;
        case WidthRule::ArgCapped: {
            const auto w = width(s.arg), cap = value(s.arg2);
            if (!cap || *cap < 0) return w;   // a negative count never widens the text
            return w ? std::min(*w, *cap) : *cap;
        }
        case WidthRule::ArgTimes: {
            const auto w = width(s.arg), n = value(s.arg2);
            return w && n ? bounded(static_cast<long long>(*w) * std::max(0, *n)) : std::nullopt;
        }
        case WidthRule::SumOf: {
            const auto a = width(s.arg), b = width(s.arg2);
            return a && b ? bounded(static_cast<long long>(*a) + *b) : std::nullopt;
        }
        case WidthRule::Sum: {
            long long total = 0;
            for (const auto& a : args) { if (!a.width) return std::nullopt; total += *a.width; }
            return bounded(total);
        }
        case WidthRule::Widest: return widest();
        case WidthRule::Number: return kNumberWidth;
        case WidthRule::NumberLike: {
            const auto w = widest();
            return w && *w <= 15 ? *w : kNumberWidth;
        }
        case WidthRule::Unknown: break;
    }
    return std::nullopt;
}

std::string width_rule_text(const FunctionSignature& s)
{
    const std::string a = arg_name(s, s.arg), b = arg_name(s, s.arg2);
    switch (s.rule) {
        case WidthRule::Fixed:     return "at most " + std::to_string(s.width);
        case WidthRule::Arg:       return "the width of " + a;
        case WidthRule::Value:     return "the value of " + a + (s.width > 0 ? ", or " + std::to_string(s.width) + " when it is left out" : "");
        case WidthRule::ArgCapped: return "the width of " + a + ", no more than the value of " + b;
        case WidthRule::ArgTimes:  return "the width of " + a + " times the value of " + b;
        case WidthRule::Sum:       return "the widths of all the arguments added up";
        case WidthRule::SumOf:     return "the widths of " + a + " and " + b + " added up";
        case WidthRule::Widest:    return "the widest argument";
        case WidthRule::Number:    return "a computed number, at most " + std::to_string(kNumberWidth);
        case WidthRule::NumberLike:
            return "the widest argument, or " + std::to_string(kNumberWidth) + " when that is over 15 or not known";
        case WidthRule::Unknown:   break;
    }
    return "depends on the data";
}

std::string arg_types_text(const FunctionSignature& s)
{
    std::string out;
    for (const auto& a : s.args) {
        if (!out.empty()) out += ", ";
        out += std::string(a.name) + ' ' + a.type;
        if (!a.required) out += " optional";
        if (a.repeats) out += " repeats";
        if (a.field_only) out += " field";
    }
    return out;
}

const char* width_rule_provenance(const FunctionSignature& s)
{
    switch (s.rule) {
        case WidthRule::Fixed:      return "derived:fixed";
        case WidthRule::Arg:        return "derived:arg_width";
        case WidthRule::Value:      return "derived:arg_value";
        case WidthRule::ArgCapped:  return "derived:arg_width_capped";
        case WidthRule::ArgTimes:   return "derived:arg_width_times_value";
        case WidthRule::Sum:
        case WidthRule::SumOf:      return "derived:sum_of_widths";
        case WidthRule::Widest:     return "derived:widest_arg";
        case WidthRule::Number:
        case WidthRule::NumberLike: return "derived:computed_number";
        case WidthRule::Unknown:    break;
    }
    return "none";
}

bool function_arg_counts(const std::string& name, int& min_args, int& max_args)
{
    const std::string up = upcopy(name);
    if (const auto* spec = find_spec(up)) {
        min_args = spec->minArgs;
        max_args = spec->maxArgs;
        return true;
    }
    if (const auto* doc = get_function_doc(up)) {
        min_args = static_cast<int>(doc->min_args);
        max_args = static_cast<int>(doc->max_args);
        return true;
    }
    if (up == "COALESCE") { min_args = 1; max_args = -1; return true; }   // -1: no limit
    if (up == "NVL" || up == "IFNULL" || up == "NULLIF") { min_args = max_args = 2; return true; }
    return false;
}

bool function_is_callable(const std::string& name)
{
    const std::string up = upcopy(name);
    if (find_spec(up)) return true;
    // The names FunctionCall::evalString (eval.cpp) answers itself, and NULLIF,
    // which the parser turns into a CASE.
    for (const char* n : {"DELETED", "RECNO", "RECCOUNT", "EOF", "BOF", "FOUND", "ISNULL", "COALESCE", "NVL", "IFNULL", "NULLIF"})
        if (up == n) return true;
    return false;
}

std::vector<std::string> signature_problems()
{
    std::vector<std::string> names, out;
    const auto add = [&](const std::string& n) {
        if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
    };
    const auto add_specs = [&](const BuiltinFnSpec* s, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) add(s[i].name);
    };
    add_specs(string_fn_specs(), string_fn_specs_count());
    add_specs(date_fn_specs(), date_fn_specs_count());
    add_specs(numeric_fn_specs(), numeric_fn_specs_count());
    add_specs(error_fn_specs(), error_fn_specs_count());
    for (const auto* doc : all_function_docs()) {
        add(doc->name);
        for (const auto& a : doc->aliases) add(a);
    }
    for (const auto& s : table()) add(s.name);

    for (const auto& n : names) {
        const auto* sig = find_function_signature(n);
        if (!sig) { out.push_back(n + ": no declared argument and result types"); continue; }
        int lo = 0, hi = 0;
        if (!function_arg_counts(n, lo, hi)) { out.push_back(n + ": declared here, but the engine has no such function"); continue; }
        int required = 0;
        bool repeats = false;
        for (const auto& a : sig->args) { if (a.required) ++required; repeats = repeats || a.repeats; }
        const int most = static_cast<int>(sig->args.size());
        if (required != lo || (repeats ? (hi >= 0 && hi < most) : hi != most))
            out.push_back(n + ": declares " + std::to_string(required) + " to " + (repeats ? "many" : std::to_string(most)) +
                          " arguments, the engine takes " + std::to_string(lo) + " to " + std::to_string(hi));
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace dottalk::expr
