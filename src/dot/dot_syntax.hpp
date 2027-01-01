// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: the syntax tree of a Dot program, and the check before it runs
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Grammar: section 3 of docs/maintenance/lanes/dot_language/DOT_LANGUAGE_REFERENCE_V1.md
#pragma once

#include "dot/dot_value.hpp"

#include <memory>
#include <string>
#include <vector>

namespace dottalk::dot {

enum class K {
    // the file
    Program, Function, Class, Method, Data, Property, Parameters, Require, Block,
    // statements
    Local, Public, Item, Print, If, ForEach, For, While, Walk, Using, Open, Try, Transaction,
    Return, Exit, Continue, Throw, Do, Sql, Assign, CallLine,
    // expressions
    Query, Or, And, Not, IsNull, IsNotNull, Compare, Sum, Product, Minus, Plus,
    Number, Text, Date, True, False, Null, This, Super, ArrayOf, Group, Name,
    Call,         // name(args)
    Member,       // kid.name
    MethodCall,   // kid.name(args)
    Index,        // kid[args]
    CallValue     // kid(args), which is always an error
};

enum class Space { None, Local, File, Global };

struct Node {
    K kind = K::Null;
    int line = 0;
    std::string name;                  // upper case
    std::string text;                  // a literal, SQL, or one sign for each kid after the first
    std::vector<std::string> names;    // parameters, the parent of a class, tables, and SQL cut at each :name
    std::vector<std::unique_ptr<Node>> kids;
    Space space = Space::None;         // where a variable lives; set by the check
    int slot = -1;
    int slots = 0;                     // Program, Function: how many locals
};
using NodeRef = std::unique_ptr<Node>;

// Statements and expressions inside each other, and links of one a.b[c] chain.
inline constexpr int kMaxNesting = 64;

// Reads the whole file. Throws the first syntax error.
NodeRef parse(const std::string& source);

struct Checked {
    std::vector<Error> errors;         // in line order
    int file_slots = 0;
    int global_slots = 0;
};
Checked check(Node& program);

bool is_builtin_name(const std::string& name);       // may not be defined again (DL42)
bool is_callable_builtin(const std::string& name);

} // namespace dottalk::dot
