// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: runtime-def-family
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|DEFCMD
// command: DEFCMD
// category: diagnostics
// status: experimental
// noargs: usage
// effect: mutates-command-registry
// mutates: session-command-registry
// usage-access: DEFCMD USAGE
// summary:
//   Define an ephemeral, session-only scratch command at runtime, without a
//   rebuild or source edit. Supports an opt-in executable command form with
//   parameters and the legacy text-echo form.
//
// usage:
//   DEFCMD USAGE
//   DEFCMD LIST
//   DEFCMD <NAME>([$p1[, ...]]) = <command line>
//   DEFCMD <NAME> = <body-text>
//   DEFCMD <NAME> <body-text>
//
// examples:
//   DEFCMD SAY($MSG) = ? $MSG
//   SAY "hello"          && -> hello
//   DEFCMD PING = pong
//   PING                 && -> pong
//
// notes:
//   Scratch commands live only for the current session and are never written
//   to disk; they vanish on EXIT.
//   When '(' follows <NAME> directly, DEFCMD runs <command line> in a frame
//   with arguments passed as comma-separated expressions: NAME expr1, expr2
//   (arrays pass by reference; arity and call-depth caps apply).
//   Legacy <NAME> = <body-text> and <NAME> <body-text> print their stored body
//   followed by any trailing arguments.
//   DEFCMD refuses to shadow a protected built-in and refuses to overwrite any
//   pre-existing non-scratch command. Redefining your own scratch command is OK.
//   Every DEFCMD form, opt-in and legacy, refuses a name that is a built-in
//   shortcut, because the dispatcher expands shortcuts before it looks up a
//   command (AIF-222).
//   The DEFCMD and UNDEFCMD refusals are message ids DEFCMD_PROTECTED_BUILTIN,
//   DEFCMD_EXISTS_NON_SCRATCH, DEFCMD_SHORTCUT_NAME and UNDEFCMD_NO_SCRATCH.
//   An opt-in body is one command line, so a body that opens SCAN, LOOP, WHILE
//   or UNTIL is refused at definition.
//   Nested opt-in DEFCMD runs stop at DOTTALK_DOTSCRIPT_MAX_DEFCMD_DEPTH
//   (default 64) with FUNC_DEPTH.
//   Registered as a non-protected Extension-origin command in the live registry.
//   Remove with UNDEFCMD.
//
// risk:
//   mutates_table_data: no
//   mutates_command_registry: session-only, non-protected names
//
// related:
//   UNDEFCMD
//   EXAMPLE
//

#include "xbase.hpp"
#include "textio.hpp"
#include "cli/command_registry.hpp"
#include "cli/dotscript_functions.hpp"
#include "cli/ai_devtools_policy.hpp"   // dormant AI dev-tools permission gate
#include "shortcut_resolver.hpp"
#include "cli/command_output.hpp"
#include "help/helpdata_messages.hpp"

#include <iostream>
#include <map>
#include <sstream>
#include <string>

namespace {

using dottalk::helpdata::MessageId;

struct ScratchEntry {
    bool opt_in = false;
    std::string display;
};

// Session-scoped registry of scratch command names -> display line.
// Doubles as the "is this one of ours?" set so UNDEFCMD/redefine only touch
// commands DEFCMD created (never built-ins or other extensions).
std::map<std::string, ScratchEntry>& scratch_store()
{
    static std::map<std::string, ScratchEntry> store;
    return store;
}

void print_defcmd_usage()
{
    std::cout
        << "Usage:\n"
        << "  DEFCMD USAGE\n"
        << "  DEFCMD LIST\n"
        << "  DEFCMD <NAME>([$p1[, ...]]) = <command line>\n"
        << "  DEFCMD <NAME> = <body-text>\n"
        << "  DEFCMD <NAME> <body-text>\n"
        << "Notes:\n"
        << "  - Session-only; scratch commands vanish on EXIT.\n"
        << "  - Opt-in <NAME>(...) = <command line> runs in a frame (call: NAME expr1, expr2).\n"
        << "  - Legacy <NAME> [=] <body-text> prints its stored body and trailing args.\n"
        << "  - Cannot shadow built-ins; remove with UNDEFCMD.\n";
}

void print_scratch_list()
{
    const auto& store = scratch_store();
    if (store.empty()) {
        std::cout << "DEFCMD: no scratch commands defined.\n";
        return;
    }
    std::cout << "Scratch commands (" << store.size() << "):\n";
    for (const auto& kv : store) {
        std::cout << "  " << kv.second.display << "\n";
    }
}

} // namespace

void cmd_DEFCMD(xbase::DbArea&, std::istringstream& iss)
{
    {
        std::string why;
        if (!dottalk::devtools::devtools_permitted(&why)) {
            std::cout << "DEFCMD: " << why << "\n";
            return;
        }
    }

    std::string rest;
    std::getline(iss, rest);
    rest = textio::trim(rest);

    if (rest.empty()) {
        print_defcmd_usage();
        return;
    }

    {
        const std::string u = textio::upper(rest);
        if (u == "USAGE" || u == "HELP" || u == "?") {
            print_defcmd_usage();
            return;
        }
        if (u == "LIST") {
            print_scratch_list();
            return;
        }
    }

    // M6 (F45, F47): opt-in command form when '(' follows <NAME> directly.
    if (dottalk::dotscript::is_optin_def_syntax(rest)) {
        std::string key;
        std::string display;
        auto def = dottalk::dotscript::parse_optin_defcmd(rest, key, display);
        if (!def) return;

        // Guard 1: never shadow a protected built-in.
        if (dli::registry().is_protected(key)) {
            cli::cmdout::print_message(MessageId::DefcmdProtectedBuiltin, {{"name", key}});
            return;
        }

        // Guard 2: never clobber a pre-existing command that we did not create.
        const bool ours = scratch_store().count(key) != 0;
        if (!ours && dli::registry().registration_info(key).has_value()) {
            cli::cmdout::print_message(MessageId::DefcmdExistsNonScratch, {{"name", key}});
            return;
        }

        // Guard 3: the dispatcher expands shortcuts before it looks up a
        // command, so a command named after a shortcut would never run.
        if (cli::ShortcutResolver::is_shortcut(key)) {
            cli::cmdout::print_message(MessageId::DefcmdShortcutName, {{"name", key}});
            return;
        }

        scratch_store()[key] = {true, display};
        dli::registry().add_extension(
            key,
            [def](xbase::DbArea& area, std::istringstream& in) {
                std::string tail;
                std::getline(in, tail);
                dottalk::dotscript::run_optin_defcmd(area, def, tail);
            },
            "runtime:DEFCMD");

        std::cout << "DEFCMD: defined " << key << "\n";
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
        print_defcmd_usage();
        return;
    }

    // Guard 1: never shadow a protected built-in.
    if (dli::registry().is_protected(key)) {
        cli::cmdout::print_message(MessageId::DefcmdProtectedBuiltin, {{"name", key}});
        return;
    }

    // Guard 2: never clobber a pre-existing command that we did not create.
    const bool ours = scratch_store().count(key) != 0;
    if (!ours && dli::registry().registration_info(key).has_value()) {
        cli::cmdout::print_message(MessageId::DefcmdExistsNonScratch, {{"name", key}});
        return;
    }

    // Guard 3 (AIF-222): the legacy forms make the same shortcut check as the
    // opt-in form, so no DEFCMD form can define a name a shortcut hides.
    if (cli::ShortcutResolver::is_shortcut(key)) {
        cli::cmdout::print_message(MessageId::DefcmdShortcutName, {{"name", key}});
        return;
    }

    // Register (or redefine) as a session-scoped Extension command whose body
    // is captured by value. The live dispatcher (CommandRegistry::try_run) will
    // find it on the very next command.
    scratch_store()[key] = {false, key + " = " + body};
    dli::registry().add_extension(
        key,
        [key, body](xbase::DbArea&, std::istringstream& in) {
            std::string tail;
            std::getline(in, tail);
            tail = textio::trim(tail);

            std::cout << body;
            if (!tail.empty()) {
                std::cout << " " << tail;
            }
            std::cout << "\n";
        },
        "runtime:DEFCMD");

    std::cout << "DEFCMD: defined " << key;
    if (body.empty()) {
        std::cout << " (empty body)";
    }
    std::cout << "\n";
}

// @dottalk.usage v1
// owner: DOT|UNDEFCMD
// command: UNDEFCMD
// category: diagnostics
// status: experimental
// noargs: usage
// effect: mutates-command-registry
// mutates: session-command-registry
// usage-access: UNDEFCMD USAGE
// summary:
//   Remove a scratch command previously defined with DEFCMD.
//
// usage:
//   UNDEFCMD USAGE
//   UNDEFCMD <NAME>
//
// notes:
//   Only removes session scratch commands created by DEFCMD.
//   Never removes protected built-ins or other extensions.
//
// risk:
//   mutates_table_data: no
//   mutates_command_registry: session-only, DEFCMD-created names
//
// related:
//   DEFCMD
//

void cmd_UNDEFCMD(xbase::DbArea&, std::istringstream& iss)
{
    std::string rawName;
    iss >> rawName;
    const std::string key = textio::upper(textio::trim(rawName));

    if (key.empty() || key == "USAGE" || key == "HELP" || key == "?") {
        std::cout << "Usage:\n  UNDEFCMD <NAME>\n";
        return;
    }

    auto& store = scratch_store();
    const auto it = store.find(key);
    if (it == store.end()) {
        cli::cmdout::print_message(MessageId::UndefcmdNoScratch, {{"name", key}});
        return;
    }

    dli::registry().remove(key);
    store.erase(it);
    std::cout << "UNDEFCMD: removed " << key << "\n";
}
