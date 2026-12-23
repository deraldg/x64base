// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: what an expression returns, worked out without reading a row
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// include/cli/expr/expression_type.hpp
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "cli/expr/ast.hpp"

namespace dottalk::expr {

// The result of a compiled expression (AIF-201 phase D4, DQ-0012), for a
// screen that must size a calculated column before any row is read.
//
// The rules that decide character, date and date-time results are the
// evaluator's own (Arith::is_character, Arith::date_kind,
// interval_yields_datetime); function results come from the declared
// signatures (function_signature.hpp). Nothing here changes an answer.

// One field as the caller's table has it. Types are the house field types.
struct ExprField {
    char type = 'C';
    int  width = 0;       // cells its value needs
    int  decimals = 0;
    bool nullable = false;
};
using ExprFieldLookup = std::function<std::optional<ExprField>(const std::string& name)>;

struct ExprType {
    char               type = 0;       // C N D T L W M ..., 0 = not known
    // Cells the widest value needs, when that is knowable. With `decimals` set
    // it is the width of the value SHOWN with that many decimals: arithmetic
    // runs on doubles, so 9999.99 - 9999 is 0.98999999999978 underneath.
    std::optional<int> width;
    std::optional<int> decimals;       // a number's decimals, when they are fixed
    std::string        width_prov = "none";
    bool               nullable = false;       // the result can be SQL NULL
    bool               deterministic = true;   // same row, same answer
    std::vector<std::string> fields;           // the fields it reads, first use first
    std::vector<std::string> warnings;
};

// False with `err` set when the expression cannot run whatever the row holds:
// an unknown name, a function no expression can call, a wrong argument count,
// or operand types the evaluator refuses.
bool describe_expression(const Expr* program, const ExprFieldLookup& field, ExprType& out, std::string& err);

} // namespace dottalk::expr
