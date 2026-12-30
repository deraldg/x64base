// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: the FUNCTION, ENDFUNC, LOCAL and RETURN commands
// project: project.x64base.runtime
// lane: AIF-218
// owner: member.derald
// status: experimental

// src/cli/cmd_function.cpp -- AIF-218 M2. See docs/maintenance/DOTSCRIPT_FUNCTIONS_SPEC_V1.md.

#include <sstream>
#include <string>

#include "cli/dotscript_functions.hpp"
#include "xbase.hpp"

namespace {
std::string rest_of(std::istringstream& in) {
    std::string s;
    std::getline(in, s);
    return s;
}
} // namespace

// @dottalk.usage v1
// owner: DOT|FUNCTION
// command: FUNCTION
// category: script
// status: experimental
// noargs: usage
// effect: control-flow
// mutates: session-functions
// usage-access: FUNCTION USAGE
// summary:
//   Define a DotScript function with parameters and a body, or list the functions defined.
//
// usage:
//   FUNCTION USAGE
//   FUNCTION <name>([$p1[, $p2 ...]])
//   FUNCTION LIST
//   FUNCTION INFO <name>
//
// examples:
//   FUNCTION DOUBLE($N)
//       RETURN $N * 2
//   ENDFUNC
//   ? DOUBLE(21)
//
// notes:
//   Origin: xBase. The body ends at ENDFUNC; parameters are only on the FUNCTION line.
//   Definitions last for the session. Defining the same name again replaces it.
//   A built-in function cannot be redefined. Calls need exactly the declared arguments.
//   Calls work in ?, CALC, VAR, IF, RETURN and as a statement NAME(args).
//   Calls also work in the index and the value of VAR a[i] = expr and $a[i] = expr.
//   AND and OR evaluate both sides: guard a recursive call with an IF statement.
//   Active calls are capped by the build vector DOTTALK_DOTSCRIPT_MAX_CALL_DEPTH
//   (default 1000); BUILDVECTORS reports it as DotScript call depth.
//   SCAN, LOOP, WHILE and UNTIL may be used inside a body.
//
// risk:
//   mutates_table_data: no
//
// related:
//   ENDFUNC
//   LOCAL
//   RETURN
//   VAR
//

void cmd_FUNCTION(xbase::DbArea&, std::istringstream& in) {
    dottalk::dotscript::command_function(rest_of(in));
}

// @dottalk.usage v1
// owner: DOT|ENDFUNC
// command: ENDFUNC
// category: syntax-command
// status: experimental
// noargs: closes-control-block
// effect: control-flow
// mutates: session-functions
// usage-access: FUNCTION USAGE
// summary:
//   Close a FUNCTION definition and file its body.
//
// usage:
//   ENDFUNC
//
// examples:
//   FUNCTION DOUBLE($N)
//       RETURN $N * 2
//   ENDFUNC
//
// notes:
//   Origin: xBase. Required; reaching ENDFUNC in a call returns NIL.
//
// risk:
//   mutates_table_data: no
//
// related:
//   FUNCTION
//

void cmd_ENDFUNC(xbase::DbArea&, std::istringstream& in) {
    dottalk::dotscript::command_endfunc(rest_of(in));
}

// @dottalk.usage v1
// owner: DOT|LOCAL
// command: LOCAL
// category: script
// status: experimental
// noargs: error
// effect: control-flow
// mutates: session-variables
// usage-access: LOCAL USAGE
// summary:
//   Declare variables local to the running function.
//
// usage:
//   LOCAL $name[, $name ...]
//
// examples:
//   FUNCTION ADDTAX($PRICE)
//       LOCAL $TAX, $TOTAL
//       VAR TAX = $PRICE * 0.1
//       VAR TOTAL = $PRICE + $TAX
//       RETURN $TOTAL
//   ENDFUNC
//   ? ADDTAX(100)
//
// notes:
//   Origin: xBase. Allowed only inside a function. A new local is NIL.
//   A local is visible to the functions this one calls, and hides an outer variable of the same name.
//
// risk:
//   mutates_table_data: no
//
// related:
//   FUNCTION
//   RETURN
//   VAR
//

void cmd_LOCAL(xbase::DbArea&, std::istringstream& in) {
    dottalk::dotscript::command_local(rest_of(in));
}

// @dottalk.usage v1
// owner: DOT|RETURN
// command: RETURN
// category: script
// status: experimental
// noargs: execute
// effect: control-flow
// mutates: none
// usage-access: RETURN USAGE
// summary:
//   End the running function and give its caller a value.
//
// usage:
//   RETURN [<expression>]
//
// examples:
//   FUNCTION DOUBLE($N)
//       RETURN $N * 2
//   ENDFUNC
//   ? DOUBLE(21)
//
// notes:
//   Origin: xBase. Allowed only inside a function; it never ends the script.
//   RETURN with no expression returns NIL. An array is returned as the same array.
//
// risk:
//   mutates_table_data: no
//
// related:
//   FUNCTION
//   ENDFUNC
//   LOCAL
//

void cmd_RETURN(xbase::DbArea& area, std::istringstream& in) {
    dottalk::dotscript::command_return(area, rest_of(in));
}
