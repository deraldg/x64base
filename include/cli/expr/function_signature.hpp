// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: declared argument and result types of the expression functions
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace dottalk::expr {

// What a function takes and gives back, as data (AIF-201 phase D4, DQ-0012).
//
// FunctionDoc (function_catalog.hpp) says what a function is FOR: summary,
// syntax, examples. BuiltinFnSpec says how many arguments the engine accepts.
// Neither says what TYPE an argument is or what type and width come back, so a
// screen could not size a calculated column before reading a row. This table is
// that missing half. DESCRIBE FUNCTION and DESCRIBE EXPR read it; nothing in
// the evaluator does, so an entry here can never change an answer.
//
// Type codes are the house field types: C text, N number, D date, T date-time,
// L logical, W bytes. Two more are for signatures only:
//   'X'  any type (the value is read as text)
//   'A'  (a result) the type of the first argument, as COALESCE has
// An argument marked field_only is a field NAME and is not evaluated (ISNULL).

enum class WidthRule {
    Fixed,        // always at most `width` cells
    Arg,          // the width of argument `arg`
    Value,        // the VALUE of argument `arg` (PADL's length), `width` when it is left out
    ArgCapped,    // the width of argument `arg`, but no more than the value of argument `arg2`
    ArgTimes,     // the width of argument `arg` times the value of argument `arg2`
    Sum,          // the widths of all the arguments together
    SumOf,        // the widths of arguments `arg` and `arg2` together
    Widest,       // the widest argument
    Number,       // a computed number: at most 22 cells (15 digits, sign, exponent)
    NumberLike,   // a number no wider than the widest argument; 22 past 15 cells
    Unknown       // depends on the data
};

struct FunctionArg {
    const char* name;
    char        type;
    bool        required = true;
    bool        repeats = false;      // the last argument may be given again
    bool        field_only = false;
};

struct FunctionSignature {
    const char*              name;
    std::vector<FunctionArg> args;
    char                     result;
    WidthRule                rule;
    int                      width = 0;
    int                      arg = 0;     // 1-based
    int                      arg2 = 0;    // 1-based
    bool                     deterministic = true;   // same inputs, same answer
};

// One argument as the caller knows it. Leave out what is not known.
struct ArgFacts {
    std::optional<int> width;   // cells
    std::optional<int> value;   // a whole-number constant
};

inline constexpr int kNumberWidth = 22;

const FunctionSignature* find_function_signature(const std::string& name);
const std::vector<FunctionSignature>& all_function_signatures();

// The result width for these arguments, or nothing when it depends on the data
// or on an argument the caller could not state.
std::optional<int> result_width(const FunctionSignature& sig, const std::vector<ArgFacts>& args);

// The rule in words ("the value of length") and as provenance ("derived:arg_value").
std::string width_rule_text(const FunctionSignature& sig);
const char* width_rule_provenance(const FunctionSignature& sig);

// The arguments as one line, as SYSFUNC.ARG_TYPES stores them: name and type
// code, comma separated, then "optional", "repeats" or "field" where it applies
// ("text X, length N, fill C optional").
std::string arg_types_text(const FunctionSignature& sig);

// What the engine accepts: the builtin's own argument counts where it has a
// table entry, otherwise the catalog's. Returns false for an unknown name.
bool function_arg_counts(const std::string& name, int& min_args, int& max_args);

// True when an expression can call it. A catalog entry alone does not make a
// function run (ATC and LIKE are documented and have no builtin, 2026-12-22).
bool function_is_callable(const std::string& name);

// The contract check: every function the engine runs or the catalog documents
// has a signature, and its argument list agrees with the counts the engine
// accepts. One line per problem; empty when the table is complete.
std::vector<std::string> signature_problems();

} // namespace dottalk::expr
