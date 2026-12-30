// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ============================================================================
// path: src/cli/cmd_while.cpp
// purpose: WHILE / ENDWHILE with private buffering (no loop_state deps)
// usage:
//   WHILE <bool-expr> [QUIET]  -> begin buffering; shell must route lines to WHILE_BUFFER
//   ENDWHILE                   -> execute buffered body while <expr> remains true
// notes:
//   - Boolean evaluator is provided by shell via while_set_condition_eval(...).
//   - Starts from the CURRENT record (does NOT force TOP).
//   - Advances with A.skip(1) and stops hard at EOF/BOF or empty tables.
//   - Buffer persists after ENDWHILE (mirrors ENDLOOP behavior).
// ============================================================================

// @dottalk.usage v1
// owner: DOT|WHILE
// command: WHILE
// category: script
// status: supported
// noargs: block-start
// effect: loop
// mutates: while-state cursor delegates-command-effects
// usage-access: WHILE USAGE
// summary:
//   Buffer and execute a WHILE...ENDWHILE loop from the current record while a
//   boolean expression remains true.
//
// usage:
//   WHILE USAGE
//   WHILE <bool-expr> [QUIET]
//   ENDWHILE
//   ENDWHILE USAGE
//
// examples:
//   WHILE GPA >= 3.0
//       TUPLE LNAME,FNAME,GPA
//   ENDWHILE
//
// notes:
//   WHILE USAGE and ENDWHILE USAGE do not start or execute a loop.
//   WHILE starts buffering; the shell must route body lines to WHILE_BUFFER.
//   ENDWHILE executes buffered body lines through the canonical loop executor.
//   Execution starts at the current record and advances one record per iteration.
//   Buffered body command effects are owned by those commands.
//   WHILE may nest inside, and may hold, other loop blocks. Each running loop keeps its own body and condition.
//
// risk:
//   buffers_commands: yes
//   executes_commands: ENDWHILE
//   mutates_cursor: yes during loop
//   mutates_table_data: depends on buffered command body
//
// related:
//   IF
//   UNTIL
//   SCAN
//

#include <iostream>
#include "cli/dotscript_functions.hpp"   // AIF-218
#include "block_run.hpp"                  // AIF-218 M4
#include <memory>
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

extern "C" void while_set_condition_eval(bool_eval_t fn) { g_eval = fn; }

// ----------------------------- tiny state -----------------------------------
namespace whilestate {
struct State {
    bool active{false};
    bool quiet{false};
    std::string cond;
    std::vector<std::string> body;
};
static State& st() { static State S; return S; }
}

// Expose capture flag so shell can route lines into WHILE_BUFFER
extern "C" bool while_is_active() { return whilestate::st().active; }
void while_drop_capture() { whilestate::st().active = false; }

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

// -------------------------------- WHILE -------------------------------------
static std::string trim_usage_copy_while(std::string s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.erase(s.begin());
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.pop_back();
    }
    return s;
}

static std::string upper_usage_copy_while(std::string s)
{
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

static bool while_usage_request(const std::string& raw)
{
    const std::string u = upper_usage_copy_while(trim_usage_copy_while(raw));
    return u == "USAGE" || u == "HELP" || u == "?";
}

static void print_while_usage()
{
    std::cout
        << "Usage:\n"
        << "  WHILE USAGE\n"
        << "  WHILE <bool-expr> [QUIET]\n"
        << "  ENDWHILE\n"
        << "  ENDWHILE USAGE\n"
        << "Examples:\n"
        << "  WHILE GPA >= 3.0\n"
        << "      TUPLE LNAME,FNAME,GPA\n"
        << "  ENDWHILE\n"
        << "Notes:\n"
        << "  - WHILE USAGE and ENDWHILE USAGE do not start or execute a loop.\n";
}
void cmd_WHILE(xbase::DbArea&, std::istringstream& S)
{
    auto& st = whilestate::st();

    std::string expr = slurp_rest(S);
    if (while_usage_request(expr)) {
        print_while_usage();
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
    dottalk::blocks::loop_opened(dottalk::blocks::Kind::While);   // AIF-219 E15
    st.quiet  = quiet;
    st.cond   = std::move(expr);

    if (!st.quiet) {
        std::cout << "WHILE: buffering body. Type ENDWHILE to execute loop.\n";
    }
}

// Lines are routed here by the shell while capture is active
// @dottalk.usage v1
// owner: INTERNAL|WHILE_BUFFER
// command: WHILE_BUFFER
// category: control-buffer-internal
// status: developer
// noargs: internal-capture
// effect: capture
// mutates: while-capture-state
// usage-access: none
// summary:
//   Internal shell target that captures one WHILE body line.
// usage:
//   WHILE_BUFFER <captured-line>
// notes:
//   The shell routes lines here while WHILE capture is active. It is not a public direct command.
// related:
//   WHILE, ENDWHILE
//
void cmd_WHILE_BUFFER(xbase::DbArea&, std::istringstream& S)
{
    auto& st = whilestate::st();
    std::string raw;
    std::getline(S, raw);
    if (!raw.empty() && (raw[0] == ' ' || raw[0] == '\t')) raw.erase(0, 1);
    if (!raw.empty()) st.body.push_back(std::move(raw));
}

// AIF-218 M4: one running WHILE, with its own copy of body and condition.
namespace {
class WhileRun final : public dottalk::blocks::Run {
public:
    explicit WhileRun(xbase::DbArea& a)
        : Run(dottalk::blocks::BlockKind::While, a, loop_get_executor() ? whilestate::st().body : std::vector<std::string>{}),
          keep_(whilestate::st()), st_(whilestate::st()) {}
protected:
    bool enter() override {
        if (done_) return false;
        if (dottalk::dotscript::refuse_condition(st_.cond, "a WHILE condition")) return false;   // AIF-218 FQ3
        if (!(g_eval(area_, st_.cond))) return false;
        ++iters_;
        return true;
    }
    void leave(bool completed) override {
        if (completed && !advance_one_record(area_)) done_ = true;   // C4
    }
    void report() override {
        if (stopped_) {
            std::cout << "ENDWHILE: STOPPED after " << iters_
                      << " iteration(s) (STOP_ON_ERROR "
                      << xbase::error::errorstop_level_name(xbase::error::get_errorstop())
                      << ").\n";
            return;
        }
        if (!st_.quiet) {
            std::cout << "ENDWHILE: executed " << iters_
                      << " iteration(s) over " << st_.body.size() << " line(s).\n";
        }
    }
private:
    dottalk::blocks::KeepSlot<whilestate::State> keep_;
    whilestate::State st_;
    std::size_t iters_ = 0;
    bool done_ = false;
};
}

// -------------------------------- ENDWHILE ----------------------------------
void cmd_ENDWHILE(xbase::DbArea& A, std::istringstream& S)
{
    if (while_usage_request(slurp_rest(S))) {
        print_while_usage();
        return;
    }
    auto& st = whilestate::st();

    // stop capturing before we run
    st.active = false;

    if (!g_eval) {
        if (!st.quiet) {
            std::cout << "ENDWHILE: no condition evaluator; nothing executed.\n";
        }
        return;
    }

    // Start from CURRENT record. Do not force TOP.
    // STOP_ON_ERROR means bail out at the line (steward ruling 2026-09-01);
    // the runner in block_run.cpp checks it.
    dottalk::blocks::start(std::make_unique<WhileRun>(A));
}
