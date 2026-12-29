// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|VAR
// command: VAR
// category: scripting
// status: supported
// noargs: usage
// effect: evaluate-and-store
// mutates: session-variables
// usage-access: VAR USAGE
// summary:
//   Evaluate an expression and store it as a scoped DotScript memory variable,
//   referenced later as $name.
//
// usage:
//   VAR USAGE
//   VAR <name> = <expression>
//   VAR <name>[<index>[, <index> ...]] = <expression>
//
// examples:
//   VAR threshold = 3.0
//   VAR label = UPPER(LNAME)
//   VAR today = DATE()
//   VAR nums = {10, 20, 30}
//   VAR nums[2] = 25
//   ? $threshold * 2          && reference a stored variable as $name
//
// notes:
//   VAR with no arguments prints usage.
//   VAR USAGE prints usage and does not evaluate or store.
//   VAR evaluates the right-hand side through the array-preserving expression
//   path and stores the result in the scoped session memory-variable store,
//   keyed by the sigil-stripped, case-insensitive name; the value may be a
//   scalar or an array. The stored variable is read back in later expressions
//   as $name. Distinct from SET VAR (&macro) variables, which do textual
//   substitution rather than value storage.
//   VAR <name>[<index>] = <expression> replaces one element of an existing
//   array. Indexes start at 1 and must be exact integers; the array never
//   grows. <name>[2,3] is <name>[2][3]. Every variable sharing the array sees
//   the change. An assignment that would put an array inside itself is refused.
//
// risk:
//   mutates_table_data: no
//
// related:
//   DOTSCRIPT
//   CALC
//   SET VAR
//

#include <iostream>
#include <sstream>
#include <string>

#include "xbase.hpp"
#include "dotscript_var_name.hpp"
#include "cli/expr/rhs_eval.hpp"     // eval_rhs -> dottalk::expr::EvalValue
#include "cli/expr/value_eval.hpp"   // EvalValue definition
#include "xexpr/var_store.hpp"       // dottalk::dotscript::session_vars() (AIF-038)
#include "cli/expr/function_signature.hpp"
#include "command_output.hpp"
#include <cmath>
#include <iomanip>
#include <locale>
#include <unordered_map>
#include <variant>
#include <vector>
#include <algorithm>
#include <cctype>
#include <utility>

using dottalk::dotscript::VarNameCheck;
using dottalk::dotscript::validate_var_name;


static std::string upper_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

static void print_var_usage() {
    std::cout
        << "Usage:\n"
        << "  VAR USAGE\n"
        << "  VAR <name> = <expression>\n"
        << "  VAR <name>[<index>[, <index> ...]] = <expression>\n"
        << "Examples:\n"
        << "  VAR threshold = 3.0\n"
        << "  VAR label = UPPER(LNAME)\n"
        << "  VAR today = DATE()\n";
}

static std::string ltrim_copy(std::string s) {
    std::size_t i = 0;
    while (i < s.size() && static_cast<unsigned char>(s[i]) <= ' ') {
        ++i;
    }
    return s.substr(i);
}

// ---- Indexed assignment (AIF-038, arrays spec sec. 8, 9, 11, 13) -------------
// The spec writes $A[1] = value. The engine spells the spec's $A = {...} as
// VAR a = {...}, so the element form is VAR a[1] = value.

namespace arr = dottalk::array;
using dottalk::helpdata::MessageId;

static std::string trim_copy(const std::string& s) {
    std::size_t b = 0, e = s.size();
    while (b < e && static_cast<unsigned char>(s[b]) <= ' ') ++b;
    while (e > b && static_cast<unsigned char>(s[e - 1]) <= ' ') --e;
    return s.substr(b, e - b);
}

// Splits "name[i][j,k] = expr". False when the line has another shape.
static bool split_indexed(const std::string& text, std::string& name,
                          std::vector<std::string>& indexes, std::string& expr) {
    std::size_t i = text.find('[');
    if (i == std::string::npos) return false;
    name = trim_copy(text.substr(0, i));
    const auto skip = [&]() { while (i < text.size() && static_cast<unsigned char>(text[i]) <= ' ') ++i; };
    while (i < text.size() && text[i] == '[') {
        std::size_t start = ++i;
        int depth = 0;
        char quote = 0;
        bool closed = false;
        for (; i < text.size(); ++i) {
            const char c = text[i];
            if (quote) { if (c == quote) quote = 0; continue; }   // a doubled quote reopens
            if (c == '"' || c == '\'') { quote = c; continue; }
            if (c == '(' || c == '[' || c == '{') { ++depth; continue; }
            if (depth > 0) { if (c == ')' || c == ']' || c == '}') --depth; continue; }
            if (c == ',' || c == ']') {
                indexes.push_back(trim_copy(text.substr(start, i - start)));
                if (indexes.back().empty()) return false;
                start = i + 1;
                if (c == ']') { closed = true; ++i; break; }
                continue;
            }
            if (c == ')' || c == '}') return false;
        }
        if (!closed) return false;
        skip();
    }
    if (i >= text.size() || text[i] != '=' || (i + 1 < text.size() && text[i + 1] == '=')) return false;
    expr = trim_copy(text.substr(i + 1));
    return !expr.empty();
}

static bool declared_numeric(const std::string& fn) {
    const auto* sig = dottalk::expr::find_function_signature(fn);
    return sig && sig->result == 'N';
}

static std::string index_text(const arr::Value& v) {
    if (const auto* b = std::get_if<bool>(&v)) return *b ? ".T." : ".F.";
    if (const auto* s = std::get_if<std::string>(&v)) return "\"" + *s + "\"";
    if (const auto* a = std::get_if<arr::ArrayRef>(&v)) return "{array:" + std::to_string(arr::length(*a)) + "}";
    if (const auto* d = std::get_if<double>(&v)) {
        std::ostringstream o;
        o.imbue(std::locale::classic());
        if (std::fabs(*d) < 1e15 && std::floor(*d) == *d) o << static_cast<long long>(*d);
        else o << std::setprecision(15) << *d;
        return o.str();
    }
    return "NIL";
}

static void array_error(MessageId id, const std::unordered_map<std::string, std::string>& vars) {
    cli::cmdout::emit_error(id, xbase::error::e_invalid_argument(), vars);
}

static void var_eval_error(const std::string& err) {
    std::cout << "VAR error: " << (err.empty() ? "evaluation failed" : err) << "\n";
}

// Order of sec. 9: the target, each index once, every level, the right-hand
// side, the cycle check, then the one mutation.
static void assign_element(xbase::DbArea& current, const std::string& text) {
    std::string name, expr;
    std::vector<std::string> parts;
    if (!split_indexed(text, name, parts, expr)) { print_var_usage(); return; }
    const VarNameCheck check = validate_var_name(name);
    if (!check.ok) { std::cout << check.message << "\n"; return; }

    const std::string target = "$" + name;
    arr::Value root;
    if (!dottalk::dotscript::session_vars().get(name, root) || !arr::is_array(root)) {
        array_error(MessageId::ArrayExpected, {{"target", target}});
        return;
    }

    std::string err;
    std::vector<arr::Value> indexes(parts.size());
    for (std::size_t k = 0; k < parts.size(); ++k) {
        if (!dottalk::expr::eval_rhs_index(&current, parts[k], indexes[k], &err, declared_numeric)) {
            var_eval_error(err);
            return;
        }
    }

    arr::ElementLValue element;
    arr::ResolveFailure why;
    if (!arr::resolve_element(root, indexes, element, why)) {
        const std::string at = index_text(indexes[why.level]);
        switch (why.err) {
            case arr::ArrayError::IndexRange:
                array_error(MessageId::ArrayIndexRange, {{"index", at}, {"length", std::to_string(why.length)}});
                break;
            case arr::ArrayError::Intermediate:
                array_error(MessageId::ArrayIntermediateType, {{"index", at}, {"target", target}});
                break;
            case arr::ArrayError::NotArray:
                array_error(MessageId::ArrayExpected, {{"target", target}});
                break;
            default:
                array_error(MessageId::ArrayIndexType, {{"index", at}});
        }
        return;
    }

    arr::Value value;
    if (!dottalk::expr::eval_rhs_avalue(&current, expr, value, &err)) { var_eval_error(err); return; }

    arr::LValue& slot = element;
    arr::ArrayError e = arr::ArrayError::None;
    if (!slot.write(std::move(value), e)) {
        if (e == arr::ArrayError::Cycle) array_error(MessageId::ArrayCycle, {{"target", target}});
        else array_error(MessageId::ArrayIndexRange, {{"index", index_text(indexes.back())},
                                                      {"length", std::to_string(why.length)}});
        return;
    }
    std::cout << "VAR stored: " << name;
    for (const auto& i : indexes) std::cout << "[" << index_text(i) << "]";
    std::cout << "\n";
}

// True when a '[' follows the name, before any '='. No other line changes.
static bool looks_indexed(const std::string& text) {
    const std::size_t b = text.find('[');
    if (b == std::string::npos) return false;
    const std::string head = trim_copy(text.substr(0, b));
    return !head.empty() && std::all_of(head.begin(), head.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '$';
    });
}

void cmd_VAR(xbase::DbArea& current, std::istringstream& iss) {
    (void)current;

    if (iss.rdbuf()->in_avail() > 0) {
        const std::string rest = iss.str().substr(static_cast<std::size_t>(iss.tellg()));
        if (looks_indexed(rest)) { assign_element(current, rest); return; }
    }

    std::string var_name;
    if (!(iss >> var_name)) {
        print_var_usage();
        return;
    }

    const std::string varU = upper_copy(var_name);
    if (varU == "USAGE" || varU == "HELP" || varU == "?") {
        print_var_usage();
        return;
    }

    const VarNameCheck check = validate_var_name(var_name);
    if (!check.ok) {
        std::cout << check.message << "\n";
        return;
    }

    std::string eq;
    if (!(iss >> eq) || eq != "=") {
        print_var_usage();
        return;
    }

    std::string expr;
    std::getline(iss, expr);
    expr = ltrim_copy(expr);
    if (expr.empty()) {
        print_var_usage();
        return;
    }

    // Evaluate the right-hand side through the array-preserving expression path (so
    // field references, functions, arithmetic AND array literals/subscripts all work)
    // and store the result directly. Using eval_rhs_avalue rather than eval_rhs is
    // essential: eval_rhs returns an EvalValue, which has no array kind and would
    // flatten `{1,2,3}` to the string "{array:3}" -- the variable must keep its real
    // ArrayRef so `$x[n]` subscripting works. Names are stored under the sigil-stripped
    // bare form, so `VAR x = ...` and a later `$x` reference agree.
    std::string err;
    dottalk::array::Value value;   // defaults to NIL
    if (!dottalk::expr::eval_rhs_avalue(&current, expr, value, &err)) {
        std::cout << "VAR error: " << (err.empty() ? "evaluation failed" : err) << "\n";
        return;
    }

    std::string store_name = var_name;
    if (!store_name.empty() && store_name[0] == '$') store_name.erase(0, 1);

    dottalk::dotscript::session_vars().assign(store_name, std::move(value));
    std::cout << "VAR stored: " << store_name << "\n";
}
