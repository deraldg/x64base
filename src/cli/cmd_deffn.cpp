// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: runtime-def-family
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|DEFFN
// command: DEFFN
// category: diagnostics
// status: experimental
// noargs: usage
// effect: mutates-function-registry
// mutates: session-function-registry
// usage-access: DEFFN USAGE
// summary:
//   Define an ephemeral, session-only expression function at runtime, without a rebuild
//   or source edit. Supports an opt-in expression form with parameters and the legacy
//   text-macro form. Part of the RUNTIME_DEF_FAMILY / AIF-218 M6 lane (sibling to DEFCMD).
//
// usage:
//   DEFFN USAGE
//   DEFFN LIST
//   DEFFN <NAME>([$p1[, ...]]) = <expression>
//   DEFFN <NAME> = <body-text>
//   DEFFN <NAME> <body-text>
//
// examples:
//   DEFFN DOUBLE($N) = $N * 2
//   ? DOUBLE(21)         && -> 42
//   DEFFN GREET = hello
//   ? GREET()            && -> hello
//
// notes:
//   Session-only; custom functions vanish on EXIT and are never written to disk.
//   When '(' follows <NAME> directly, DEFFN defines a one-expression function whose
//   body runs as RETURN <expression> with the same frames, parameter binding (arrays
//   by reference), arity and depth rules as FUNCTION.
//   Legacy <NAME> = <body-text> and <NAME> <body-text> keep returning stored text.
//   DEFFN refuses to shadow a compiled-in builtin or a FUNCTION name; redefining
//   your own DEFFN is OK. Remove with UNDEFFN (UNDEFFN never removes FUNCTION).
//   The DEFFN and UNDEFFN refusals are message ids DEFFN_BUILTIN_FUNCTION,
//   DEFFN_DEFINE_FAILED, UNDEFFN_BUILTIN_FUNCTION, UNDEFFN_OTHER_ORIGIN and
//   UNDEFFN_NO_CUSTOM (AIF-222).
//
// risk:
//   mutates_table_data: no
//   mutates_function_registry: session-only, non-builtin names
//
// related:
//   UNDEFFN
//   DEFCMD
//

#include "xbase.hpp"
#include "textio.hpp"
#include "cli/dotscript_functions.hpp"
#include "cli/expr/fn_custom.hpp"
#include "cli/command_output.hpp"
#include "cli/ai_devtools_policy.hpp"   // dormant AI dev-tools permission gate

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

// MVP: a custom function accepts up to this many args (all ignored by the text body).
constexpr int kCustomFnMaxArgs = 16;

void print_deffn_usage()
{
    std::cout
        << "Usage:\n"
        << "  DEFFN USAGE\n"
        << "  DEFFN LIST\n"
        << "  DEFFN <NAME>([$p1[, ...]]) = <expression>\n"
        << "  DEFFN <NAME> = <body-text>\n"
        << "  DEFFN <NAME> <body-text>\n"
        << "Notes:\n"
        << "  - Session-only; custom functions vanish on EXIT.\n"
        << "  - Opt-in <NAME>(...) = <expression> evaluates in a frame like FUNCTION.\n"
        << "  - Legacy <NAME> [=] <body-text> returns stored text.\n"
        << "  - Cannot shadow builtins or FUNCTION names; remove with UNDEFFN.\n";
}

void print_deffn_list()
{
    const std::vector<std::string> names = dottalk::expr::custom_fn_names();
    if (names.empty()) {
        std::cout << "DEFFN: no custom functions defined.\n";
        return;
    }
    std::cout << "Custom functions (" << names.size() << "):\n";
    for (const std::string& n : names) {
        std::cout << "  " << n << "\n";
    }
}

} // namespace

void cmd_DEFFN(xbase::DbArea&, std::istringstream& iss)
{
    {
        std::string why;
        if (!dottalk::devtools::devtools_permitted(&why)) {
            std::cout << "DEFFN: " << why << "\n";
            return;
        }
    }

    std::string rest;
    std::getline(iss, rest);
    rest = textio::trim(rest);

    if (rest.empty()) {
        print_deffn_usage();
        return;
    }

    {
        const std::string u = textio::upper(rest);
        if (u == "USAGE" || u == "HELP" || u == "?") {
            print_deffn_usage();
            return;
        }
        if (u == "LIST") {
            print_deffn_list();
            return;
        }
    }

    // M6 (F45-F46): opt-in expression form when '(' follows <NAME> directly.
    if (dottalk::dotscript::is_optin_def_syntax(rest)) {
        dottalk::dotscript::define_optin_deffn(rest);
        return;
    }

    // Legacy form (F44): parse "<NAME> [=] <body>".
    std::istringstream ps(rest);
    std::string rawName;
    ps >> rawName;

    std::string body;
    std::getline(ps, body);
    body = textio::trim(body);
    if (!body.empty() && body.front() == '=') {
        body.erase(body.begin());
        body = textio::trim(body);
    }

    const std::string key = textio::upper(textio::trim(rawName));
    if (key.empty()) {
        print_deffn_usage();
        return;
    }

    // Guard: never shadow a compiled-in builtin function.
    if (dottalk::expr::is_builtin_fn(key)) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::DeffnBuiltinFunction, {{"name", key}});
        return;
    }

    // AIF-218 F50: a name held by a FUNCTION cannot be taken by DEFFN.
    if (const auto held = dottalk::expr::find_user_fn(key); held && held->origin != "DEFFN") {
        cli::cmdout::emit_error(dottalk::helpdata::MessageId::FuncNameConflict,
                                xbase::error::e_invalid_argument(),
                                {{"name", key}, {"origin", held->origin}});
        return;
    }

    // Register (or redefine) a session custom function. MVP body returns the stored text
    // and ignores its arguments. Captured by value so the entry is self-contained.
    const bool ok = dottalk::expr::register_custom_fn(
        key, 0, kCustomFnMaxArgs,
        [body](const std::vector<std::string>&) -> std::string {
            return body;
        });

    if (!ok) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::DeffnDefineFailed, {{"name", key}});
        return;
    }

    std::cout << "DEFFN: defined " << key;
    if (body.empty()) {
        std::cout << " (empty body)";
    }
    std::cout << "\n";
}

// @dottalk.usage v1
// owner: DOT|UNDEFFN
// command: UNDEFFN
// category: diagnostics
// status: experimental
// noargs: usage
// effect: mutates-function-registry
// mutates: session-function-registry
// usage-access: UNDEFFN USAGE
// summary:
//   Remove a session custom function previously defined with DEFFN.
//
// usage:
//   UNDEFFN USAGE
//   UNDEFFN <NAME>
//
// notes:
//   Only removes session custom functions created by DEFFN.
//   Never removes compiled-in builtins.
//
// risk:
//   mutates_table_data: no
//   mutates_function_registry: session-only, DEFFN-created names
//
// related:
//   DEFFN
//

void cmd_UNDEFFN(xbase::DbArea&, std::istringstream& iss)
{
    std::string rawName;
    iss >> rawName;
    const std::string key = textio::upper(textio::trim(rawName));

    if (key.empty() || key == "USAGE" || key == "HELP" || key == "?") {
        std::cout << "Usage:\n  UNDEFFN <NAME>\n";
        return;
    }

    if (dottalk::expr::is_builtin_fn(key)) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::UndeffnBuiltinFunction, {{"name", key}});
        return;
    }
    if (const auto user = dottalk::expr::find_user_fn(key)) {
        if (user->origin == "DEFFN") {
            dottalk::expr::unregister_user_fn(key, "DEFFN");
            std::cout << "UNDEFFN: removed " << key << "\n";
            return;
        }
        cli::cmdout::print_message(dottalk::helpdata::MessageId::UndeffnOtherOrigin,
                                  {{"name", key}, {"origin", user->origin}});
        return;
    }
    if (!dottalk::expr::find_custom_fn(key)) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::UndeffnNoCustom, {{"name", key}});
        return;
    }

    dottalk::expr::unregister_custom_fn(key);
    std::cout << "UNDEFFN: removed " << key << "\n";
}
