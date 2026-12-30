// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ============================================================================
// path: src/cli/cmd_until.cpp
// purpose: UNTIL / ENDUNTIL with private buffering (no loop_state deps)
// usage:
//   UNTIL <bool-expr> [QUIET]  -> begin buffering; shell routes lines to UNTIL_BUFFER
//   ENDUNTIL                   -> execute body until <expr> becomes true
// notes:
//   - Starts from the CURRENT record (does NOT force TOP).
//   - Advances with A.skip(1); stops hard at EOF/BOF or empty tables.
//   - Buffer persists after ENDUNTIL (mirrors ENDLOOP).
// ============================================================================

// @dottalk.usage v1
// owner: DOT|UNTIL
// command: UNTIL
// category: script
// status: supported
// noargs: block-start
// effect: loop
// mutates: until-state cursor delegates-command-effects
// usage-access: UNTIL USAGE
// summary:
//   Buffer and execute an UNTIL...ENDUNTIL loop from the current record until a
//   boolean expression becomes true.
//
// usage:
//   UNTIL USAGE
//   UNTIL <bool-expr> [QUIET]
//   ENDUNTIL
//   ENDUNTIL USAGE
//
// examples:
//   UNTIL EOF()
//       TUPLE LNAME,FNAME,GPA
//   ENDUNTIL
//
// notes:
//   UNTIL USAGE and ENDUNTIL USAGE do not start or execute a loop.
//   UNTIL starts buffering; the shell must route body lines to UNTIL_BUFFER.
//   ENDUNTIL executes buffered body lines through the canonical loop executor.
//   Execution starts at the current record and advances one record per iteration.
//   Buffered body command effects are owned by those commands.
//
// risk:
//   buffers_commands: yes
//   executes_commands: ENDUNTIL
//   mutates_cursor: yes during loop
//   mutates_table_data: depends on buffered command body
//
// related:
//   IF
//   WHILE
//   SCAN
//

#include <iostream>
#include "cli/dotscript_functions.hpp"   // AIF-218
#include <sstream>
#include <string>
#include <vector>
#include <cctype>

#include "xbase.hpp"
#include "cmd_loop.hpp"  // for loop_get_executor() signature only
#include "xbase_error_context.hpp"   // STOP_ON_ERROR: generation + trip check
#include "unclosed_blocks.hpp"   // AIF-219 E15

using bool_eval_t = bool(*)(xbase::DbArea&, const std::string&);
static bool_eval_t g_eval = nullptr;

extern "C" void until_set_condition_eval(bool_eval_t fn) { g_eval = fn; }

// ----------------------------- tiny state -----------------------------------
namespace untilstate {
struct State {
    bool active{false};
    bool quiet{false};
    std::string cond;
    std::vector<std::string> body;
};
static State& st() { static State S; return S; }
}

// Expose capture flag so shell can route lines into UNTIL_BUFFER
extern "C" bool until_is_active() { return untilstate::st().active; }

// ------------------------------ helpers -------------------------------------
static std::string slurp_rest(std::istringstream& S) {
    std::string rest;
    std::getline(S, rest);
    if (!rest.empty() && (rest[0] == ' ' || rest[0] == '\t')) rest.erase(0, 1);
    return rest;
}

static bool advance_one_record(xbase::DbArea& A) {
    try {
        if (!A.isOpen() || A.recCount() == 0) return false;
        return A.skip(1);
    } catch (...) {
        return false;
    }
}

static void trim_trailing(std::string& s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.pop_back();
    }
}

// -------------------------------- UNTIL -------------------------------------
static std::string trim_usage_copy_until(std::string s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.erase(s.begin());
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.pop_back();
    }
    return s;
}

static std::string upper_usage_copy_until(std::string s)
{
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

static bool until_usage_request(const std::string& raw)
{
    const std::string u = upper_usage_copy_until(trim_usage_copy_until(raw));
    return u == "USAGE" || u == "HELP" || u == "?";
}

static void print_until_usage()
{
    std::cout
        << "Usage:\n"
        << "  UNTIL USAGE\n"
        << "  UNTIL <bool-expr> [QUIET]\n"
        << "  ENDUNTIL\n"
        << "  ENDUNTIL USAGE\n"
        << "Examples:\n"
        << "  UNTIL EOF()\n"
        << "      TUPLE LNAME,FNAME,GPA\n"
        << "  ENDUNTIL\n"
        << "Notes:\n"
        << "  - UNTIL USAGE and ENDUNTIL USAGE do not start or execute a loop.\n";
}
void cmd_UNTIL(xbase::DbArea&, std::istringstream& S)
{
    auto& st = untilstate::st();

    std::string expr = slurp_rest(S);
    if (until_usage_request(expr)) {
        print_until_usage();
        return;
    }
    bool quiet = false;

    // optional trailing QUIET
    {
        std::string up = expr;
        for (auto& c : up) c = char(std::toupper((unsigned char)c));
        const auto pos = up.rfind(" QUIET");
        if (pos != std::string::npos && pos + 6 == up.size()) {
            quiet = true;
            expr.erase(pos);
            trim_trailing(expr);
        }
    }

    st.body.clear();
    st.active = true;
    dottalk::blocks::loop_opened(dottalk::blocks::Kind::Until);   // AIF-219 E15
    st.quiet  = quiet;
    st.cond   = std::move(expr);

    if (!st.quiet) {
        std::cout << "UNTIL: buffering body. Type ENDUNTIL to execute loop.\n";
    }
}

// Lines are routed here by the shell while capture is active
// @dottalk.usage v1
// owner: INTERNAL|UNTIL_BUFFER
// command: UNTIL_BUFFER
// category: control-buffer-internal
// status: developer
// noargs: internal-capture
// effect: capture
// mutates: until-capture-state
// usage-access: none
// summary:
//   Internal shell target that captures one UNTIL body line.
// usage:
//   UNTIL_BUFFER <captured-line>
// notes:
//   The shell routes lines here while UNTIL capture is active. It is not a public direct command.
// related:
//   UNTIL, ENDUNTIL
//
void cmd_UNTIL_BUFFER(xbase::DbArea&, std::istringstream& S)
{
    auto& st = untilstate::st();
    std::string raw;
    std::getline(S, raw);
    if (!raw.empty() && (raw[0] == ' ' || raw[0] == '\t')) raw.erase(0, 1);
    if (!raw.empty()) st.body.push_back(std::move(raw));
}

// -------------------------------- ENDUNTIL ----------------------------------
void cmd_ENDUNTIL(xbase::DbArea& A, std::istringstream& S)
{
    if (until_usage_request(slurp_rest(S))) {
        print_until_usage();
        return;
    }
    auto& st = untilstate::st();

    // stop capturing before we run
    st.active = false;

    if (!g_eval) {
        if (!st.quiet) {
            std::cout << "ENDUNTIL: no condition evaluator; nothing executed.\n";
        }
        return;
    }

    // Start from CURRENT record. Do not force TOP.

    const auto body = st.body;
    std::size_t iters = 0;

    // Captured ONCE for the whole loop; once the generation moves past it the
    // trip stays tripped, which is what is wanted -- the first failure ends the
    // run and no later check can un-see it.
    const std::uint64_t gen0 = xbase::error::error_generation();
    bool stopped_on_error = false;

    while (true) {
        if (dottalk::dotscript::refuse_condition(st.cond, "an UNTIL condition")) break;   // AIF-218 FQ3
        if (g_eval(A, st.cond)) break;  // stop when condition becomes true

        ++iters;

        if (!body.empty()) {
            auto* exec = loop_get_executor();
            if (exec) {
                dottalk::dotscript::FunctionReader functions(dottalk::dotscript::ReaderKind::Block);
                for (const auto& line : body) {
                    (*exec)(A, line);

            // STOP_ON_ERROR MEANS BAIL OUT -- steward ruling 2026-09-01, the
            // same rule SCAN and LOOP follow. At the LINE: a body that fails on
            // its first command should not run the rest of itself, and should
            // certainly not advance to the next record and do it again.
                    if (xbase::error::errorstop_tripped(gen0)) {
                        stopped_on_error = true;
                        break;
                    }
                }
            }
        }

        if (stopped_on_error) break;
        if (!advance_one_record(A)) break;
    }

    if (stopped_on_error) {
        std::cout << "ENDUNTIL: STOPPED after " << iters
                  << " iteration(s) (STOP_ON_ERROR "
                  << xbase::error::errorstop_level_name(xbase::error::get_errorstop())
                  << ").\n";
        return;
    }

    if (!st.quiet) {
        std::cout << "ENDUNTIL: executed " << iters
                  << " iteration(s) over " << body.size() << " line(s).\n";
    }
}
