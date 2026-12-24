// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include <functional>
#include <string>

namespace sqlnorm {

// Convert a simple SQL-style boolean expression (case-insensitive) into a
// DotTalk-compatible WHERE string.
//
// Rules implemented:
// - Keywords AND/OR/NOT are always reserved (never identifiers)
// - AND  -> .AND.
// - OR   -> .OR.
// - NOT (value)           -> handled via boolean NOT or <> rewrites (see below)
// - IDENT NOT <value>     -> IDENT <> <value>
// - <> and != both become <>
// - Identifiers uppercased (field names)
// - Bare values (ident-like) auto-quoted; numbers are preserved; quoted strings kept
// - Parentheses preserved
//
// Examples:
//   lname = grimwood and fname not derald
//     -> LNAME = "GRIMWOOD" .AND. FNAME <> "DERALD"
//
//   not (gpa > 1)
//     -> .NOT. (GPA > 1)
//
//   lname <> grimwood
//     -> LNAME <> "GRIMWOOD"
//
//   lname = (grimwood and fname = derald) or (lname = grimwood and gpa > 1)
//     -> LNAME = ("GRIMWOOD" .AND. FNAME = "DERALD") .OR.
//        (LNAME = "GRIMWOOD" .AND. GPA > 1)
//
// keep_logicals: .T., .F., TRUE and FALSE stay unquoted, so a condition can read
// them as logicals (AIF-117). Off, they become the text "F" and "FALSE" as any
// other bare word does.
//
// is_field: a bare word it accepts stays unquoted too, so A = B compares two
// fields (AIF-117). Without it, B becomes the text "B".
//
// Overloads, not default arguments: this header has two copies (include/cli/expr
// and src/cli/expr), and a file that includes both may state a default only once.
std::string sql_to_dottalk_where(const std::string& input);
std::string sql_to_dottalk_where(const std::string& input, bool keep_logicals,
                                 const std::function<bool(const std::string&)>& is_field);

} // namespace sqlnorm



