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
//   $<name>[<index>] = <expression> on a line of its own does the same thing.
//   That bare form needs an index; $<name> = <expression> is not an assignment.
//   A user function may be called in an index or in the value; each call runs once.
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
#include "cli/expr/fn_custom.hpp"   // AIF-218
#include "xexpr/var_store.hpp"       // dottalk::dotscript::session_vars() (AIF-038)
#include "cli/expr/function_signature.hpp"
#include "command_output.hpp"
#include <cmath>
#include <memory>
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
// VAR a = {...}, so the element form is VAR a[1] = value. The dispatcher also
// routes the bare statement $a[1] = value here as VAR a[1] = value (owner
// ruling 2026-12-29, indexed targets only; see shell_execute_line).

namespace arr = dottalk::array;
using dottalk::helpdata::MessageId;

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

// What one indexed assignment has finished. Inside a function body a user
// call suspends the statement and it is run again; this is kept in the resume
// journal so the target is read once and each index is evaluated once.
struct PendingAssign {
    arr::Value root;
    std::vector<std::string> parts;
    std::string expr;
    std::vector<arr::Value> indexes;
    std::size_t done = 0;
    bool resolved = false;
    arr::ElementLValue element;
    arr::ResolveFailure why;
};

// Order of sec. 9: the target, each index once, every level, the right-hand
// side, the cycle check, then the one mutation.
// User functions may be called in an index and in the value (owner ruling
// 2026-12-29).
static void assign_element(xbase::DbArea& current, const std::string& text) {
    std::string name, expr;
    std::vector<std::string> parts;
    if (!arr::split_indexed_assignment(text, name, parts, expr)) { print_var_usage(); return; }
    const VarNameCheck check = validate_var_name(name);
    if (!check.ok) { std::cout << check.message << "\n"; return; }

    const std::string target = "$" + name;
    dottalk::expr::UserCallJournal* journal = dottalk::expr::armed_user_call_journal();
    std::shared_ptr<PendingAssign> held;
    if (journal && journal->statement) {
        held = std::static_pointer_cast<PendingAssign>(journal->statement);
    } else {
        held = std::make_shared<PendingAssign>();
        if (!dottalk::dotscript::session_vars().get(name, held->root) || !arr::is_array(held->root)) {
            array_error(MessageId::ArrayExpected, {{"target", target}});
            return;
        }
        held->parts = std::move(parts);
        held->expr = std::move(expr);
        held->indexes.resize(held->parts.size());
        if (journal) journal->statement = held;
    }
    dottalk::expr::UserCallScope user_calls(true);

    std::string err;
    const std::vector<std::string>& held_parts = held->parts;
    std::vector<arr::Value>& indexes = held->indexes;
    for (; held->done < held_parts.size(); ++held->done) {
        const std::size_t k = held->done;
        if (k >= indexes.size()) {
            var_eval_error("indexed assignment index count mismatch");
            return;
        }
        if (!dottalk::expr::eval_rhs_index(&current, held_parts[k], indexes[k], &err, declared_numeric)) {
            if (dottalk::expr::user_call_suspended()) return;   // the executor resumes this line
            var_eval_error(err);
            return;
        }
        if (journal) journal->operands.reset();   // the next expression starts clean
    }

    arr::ElementLValue& element = held->element;
    arr::ResolveFailure& why = held->why;
    if (!held->resolved && !arr::resolve_element(held->root, indexes, element, why)) {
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

    held->resolved = true;

    arr::Value value;
    if (!dottalk::expr::eval_rhs_avalue(&current, held->expr, value, &err)) {
        if (dottalk::expr::user_call_suspended()) return;
        var_eval_error(err);
        return;
    }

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
    std::size_t from = 0, to = b;
    while (from < to && static_cast<unsigned char>(text[from]) <= ' ') ++from;
    while (to > from && static_cast<unsigned char>(text[to - 1]) <= ' ') --to;
    const std::string head = text.substr(from, to - from);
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
    dottalk::expr::UserCallScope user_calls(true);   // AIF-218 sec. 9
    if (!dottalk::expr::eval_rhs_avalue(&current, expr, value, &err)) {
        if (dottalk::expr::user_call_suspended()) return;   // the executor resumes this line
        std::cout << "VAR error: " << (err.empty() ? "evaluation failed" : err) << "\n";
        return;
    }

    std::string store_name = var_name;
    if (!store_name.empty() && store_name[0] == '$') store_name.erase(0, 1);

    dottalk::dotscript::session_vars().assign(store_name, std::move(value));
    std::cout << "VAR stored: " << store_name << "\n";
}
