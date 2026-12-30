// @dottalk.file v1
// subsystem: cli
// layer: test
// owns: the declared function types agree with the functions themselves
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// Three arms (AIF-201 phase D4, DQ-0012):
//   1. COVERAGE  every function the engine runs or the catalog documents has a
//                signature with the argument counts the engine accepts.
//   2. MEASURED  each builtin is called with sample arguments; its answer must
//                have the declared type's shape and fit the declared width.
//   3. CATALOG   SYSFUNC.dbf (its folder is the first argument) has a row for
//                every documented function, and each row's argument counts and
//                type columns are what the signatures say.
#include "cli/expr/fn_date.hpp"
#include "cli/expr/fn_numeric.hpp"
#include "cli/expr/fn_error.hpp"
#include "cli/expr/fn_string.hpp"
#include "cli/expr/function_catalog.hpp"
#include "cli/expr/function_signature.hpp"
#include "datadict/ddict_dbf_reader.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace dottalk::expr;

namespace {
int failures = 0, calls = 0;

void fail(const std::string& what) { std::printf("FAIL %s\n", what.c_str()); ++failures; }

bool all_digits(const std::string& s) { return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos; }

bool shape_ok(char type, const std::string& v)
{
    switch (type) {
        case 'L': return v == ".T." || v == ".F.";
        case 'D': return v.size() == 8 && all_digits(v);
        case 'T': return v.size() >= 14 && all_digits(v.substr(0, 14));
        case 'N': { char* end = nullptr; std::strtod(v.c_str(), &end); return !v.empty() && end && *end == '\0'; }
        default:  return true;
    }
}

void call(const BuiltinFnSpec& spec, const std::vector<std::string>& argv)
{
    const auto* sig = find_function_signature(spec.name);
    if (!sig) return;   // the coverage arm reports it
    std::vector<ArgFacts> facts;
    for (const auto& a : argv) {
        ArgFacts f;
        f.width = static_cast<int>(a.size());
        if (all_digits(a) && a.size() < 7) f.value = std::atoi(a.c_str());
        facts.push_back(f);
    }
    std::string shown = std::string(spec.name) + "(";
    for (std::size_t i = 0; i < argv.size(); ++i) shown += (i ? ", " : "") + argv[i];
    const std::string got = spec.eval(argv);
    ++calls;
    shown += ") = [" + got + "]";
    if (!shape_ok(sig->result, got)) fail(shown + " is not a " + std::string(1, sig->result));
    const auto w = result_width(*sig, facts);
    if (w && static_cast<int>(got.size()) > *w) fail(shown + " is wider than the declared " + std::to_string(*w));
}

std::string sample(const FunctionArg& a, int round)
{
    static const char* const numbers[] = {"3", "2", "12"};
    static const char* const texts[] = {"Ada Lovelace", "x", "banana split 42"};
    static const char* const dates[] = {"20261222", "19000101", "20240229"};
    const std::string n = a.name;
    if (n == "zone") return "UTC";
    if (n == "digits") return "3";
    if (n == "style") return round == 0 ? "0" : round == 1 ? "1" : "2";
    if (a.type == 'N') return numbers[round];
    if (a.type == 'D') return dates[round];
    if (n == "text" && a.type == 'C') return dates[round];   // CTOD
    return texts[round];
}

void call_all(const BuiltinFnSpec* specs, std::size_t count)
{
    for (std::size_t i = 0; i < count; ++i) {
        const auto* sig = find_function_signature(specs[i].name);
        if (!sig) continue;
        const std::string name = specs[i].name;
        if (name == "FILETOBLOB" || name == "BLOBTOFILE") continue;   // they touch files
        for (int round = 0; round < 3; ++round) {
            std::vector<std::string> argv;
            for (const auto& a : sig->args) {
                if (static_cast<int>(argv.size()) >= specs[i].minArgs) call(specs[i], argv);
                argv.push_back(sample(a, round));
            }
            call(specs[i], argv);
        }
    }
}

std::string cell(const dottalk::datadict::DDictRow& row, const char* column)
{
    const auto it = row.find(column);
    if (it == row.end()) return "(no such column)";
    const auto a = it->second.find_first_not_of(' ');
    return a == std::string::npos ? "" : it->second.substr(a, it->second.find_last_not_of(' ') - a + 1);
}

void check_catalog(const char* folder)
{
    const auto table = dottalk::datadict::read_dbf_table_checked(folder, "SYSFUNC");
    if (table.state != dottalk::datadict::TableReadState::Ready) {
        fail(std::string("SYSFUNC.dbf could not be read in ") + folder + ": " + table.error);
        return;
    }
    std::vector<std::string> named;
    for (const auto& row : table.rows) {
        const std::string name = cell(row, "CAN_NAME");
        named.push_back(name);
        const auto* sig = find_function_signature(name);
        if (!sig) { fail("SYSFUNC " + name + ": no declared types"); continue; }
        int lo = 0, hi = 0;
        (void)function_arg_counts(name, lo, hi);
        const auto same = [&](const char* column, const std::string& want) {
            const std::string got = cell(row, column);
            if (got != want) fail("SYSFUNC " + name + "." + column + " is '" + got + "', the engine says '" + want + "'");
        };
        same("MIN_ARGS", std::to_string(lo));
        same("MAX_ARGS", std::to_string(hi));
        same("ARG_TYPES", arg_types_text(*sig));
        same("RES_TYPE", std::string(1, sig->result));
        same("WIDTH_RULE", width_rule_text(*sig));
        same("DETERMIN", sig->deterministic ? "T" : "F");
    }
    for (const auto* doc : all_function_docs())
        if (std::find(named.begin(), named.end(), doc->name) == named.end())
            fail(std::string("SYSFUNC has no row for ") + doc->name);
    std::printf("SYSFUNC: %zu rows compared\n", table.rows.size());
}
} // namespace

int main(int argc, char** argv)
{
    if (argc > 1) check_catalog(argv[1]);
    else std::printf("SYSFUNC: not checked, no metadata folder given\n");
    for (const auto& p : signature_problems()) fail(p);

    call_all(string_fn_specs(), string_fn_specs_count());
    call_all(date_fn_specs(), date_fn_specs_count());
    call_all(numeric_fn_specs(), numeric_fn_specs_count());
    call_all(error_fn_specs(), error_fn_specs_count());

    // The widest numbers a computed result prints.
    for (std::size_t i = 0; i < numeric_fn_specs_count(); ++i) {
        const auto& s = numeric_fn_specs()[i];
        if (s.minArgs > 1 || s.maxArgs < 1) continue;
        for (const char* v : {"-1.23456789012345e-300", "-0.000123456789012345", "0.1", "-123456789012345678", "9.99"})
            call(s, {v});
    }
    for (const char* n : {"MIN", "MAX", "MOD"}) {
        for (std::size_t i = 0; i < numeric_fn_specs_count(); ++i) {
            const auto& s = numeric_fn_specs()[i];
            if (std::string(n) == s.name) call(s, {"-123456789012345678", "0.000123456789012345"});
        }
    }

    std::printf("function signatures: %zu declared, %d calls, %d failure(s)\n",
                all_function_signatures().size(), calls, failures);
    return failures ? 1 : 0;
}
