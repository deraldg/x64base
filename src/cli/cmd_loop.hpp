// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ============================================================================
// path: src/cli/cmd_loop.hpp
// purpose: LOOP command declarations + executor hook
// ============================================================================
#pragma once
#include <sstream>
#include <string>

namespace xbase { class DbArea; }

// pluggable executor for replaying buffered lines
using LoopExecFn = void(*)(xbase::DbArea&, const std::string&);

// call once from shell to provide a dispatcher
void loop_set_executor(LoopExecFn fn);

// optional: read back the executor for WHILE/UNTIL reuse
LoopExecFn loop_get_executor();

// core LOOP commands
void cmd_LOOP        (xbase::DbArea& A, std::istringstream& S);
void cmd_LOOP_BUFFER (xbase::DbArea& A, std::istringstream& S);
void cmd_ENDLOOP     (xbase::DbArea& A, std::istringstream& S);

// WHILE/UNTIL hooks (shell wires these to its boolean evaluator)
extern "C" void while_set_condition_eval(bool(*)(xbase::DbArea&, const std::string&));
extern "C" void until_set_condition_eval(bool(*)(xbase::DbArea&, const std::string&));

extern "C" bool while_is_active();
void cmd_WHILE_BUFFER(xbase::DbArea& A, std::istringstream& S);
void while_drop_capture();   // AIF-218 M4
void until_drop_capture();

// WHILE/UNTIL commands
void cmd_WHILE    (xbase::DbArea& A, std::istringstream& S);

// @dottalk.usage v1
// owner: DOT|ENDWHILE
// command: ENDWHILE
// category: syntax-command
// status: active
// noargs: closes-control-block
// effect: control-flow
// mutates: none
// usage-access: ENDWHILE USAGE
// summary:
//   Close a WHILE loop block.
//
// usage:
//   ENDWHILE
//
// notes:
//   Syntax command paired with WHILE. It does not mutate table data by itself.
//
// related:
//   WHILE
//
void cmd_ENDWHILE (xbase::DbArea& A, std::istringstream& S);
void cmd_UNTIL    (xbase::DbArea& A, std::istringstream& S);

// @dottalk.usage v1
// owner: DOT|ENDUNTIL
// command: ENDUNTIL
// category: syntax-command
// status: active
// noargs: closes-control-block
// effect: control-flow
// mutates: none
// usage-access: ENDUNTIL USAGE
// summary:
//   Close an UNTIL loop/control block.
//
// usage:
//   ENDUNTIL
//
// notes:
//   Syntax command paired with UNTIL where supported. It does not mutate table data by itself.
//
// related:
//   UNTIL, LOOP
//
void cmd_ENDUNTIL (xbase::DbArea& A, std::istringstream& S);



