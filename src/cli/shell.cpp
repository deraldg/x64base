// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ==============================
// File: src/cli/shell.cpp
// Auto-refresh tuned for record cursor cohesion:
// - Rely on engine cursor hook for *cursor moves* (avoid double refresh).
// - Keep manual refresh only where cursor hook may not fire (SELECT/USE/CLOSE,
// relation definition changes, and data mutations that may affect join keys).
// - Do NOT auto-refresh after COUNT/LIST/DISPLAY (they should be non-positioning).
// ==============================
#include <iostream>
#include <fstream>
#include "cli/dotscript_lexing.hpp"  // canonical comment/line lexing (AIF-037)
#include <sstream>
#include <string>
#include <string_view>
#include <cstdlib>
#include <array>
#include <cctype>
#include <istream>
#include <algorithm>
#include <vector>
#include <unordered_map>
#include <locale>
#include <iomanip>
#include <ctime>
#include <cmath>
#include <charconv>
#include <chrono>

#include "cli/expr/api.hpp"
#include "cli/expr/ast.hpp"
#include "cli/expr/glue_xbase.hpp"
#include "cli/expr/value_eval.hpp"  // for EvalValue and eval_any
#include "cli/command_output.hpp"
#include "cli/shell_lexicon.hpp"
#include "cli/output_router.hpp"
#include "cli/fn_autoreg.hpp"

// top include
#include "xbase.hpp"
#include "xbase_vfp.hpp"
#include "xbase_64.hpp"
#include "textio.hpp"

// misc
#include "colors.hpp"
#include "scan_state.hpp"
#include "scan_capture_hook.hpp"
#include "cli/command_registry.hpp"
#include "loop_state.hpp"
#include "reserved_words.hpp"

#include "cmd_version.hpp"
#include "cmd_dbarea.hpp"
#include "cmd_scan.hpp"
#include "cmd_loop.hpp"

// tvision
#include "cmd_fox_palette_command.h"

// relationships
#include "set_relations.hpp"
#include "relations_boot.hpp"

#include "dli/set_view.hpp"

// commands
#include "cli/cmd_dbarea.hpp"
#include "cli/cmd_aggs.hpp"
#include "cli/cmd_replace_multi.hpp"
#include "cli/order_state.hpp"
#include "cli/table_buffer.hpp"
#include "cli/dirty_prompt.hpp"
#include "cli/rel_refresh_suppress.hpp"
#include "cli/settings.hpp"
#include "sqlsel/mode.hpp"
#include "sqlsel_statement.hpp"
#include "xbase_error_context.hpp"
#include "cmd_polling.hpp"
#include "shell_commands.hpp"
#include "shell_shortcuts.hpp"
#include "shell_bool_eval_adapter.hpp"
#include "shell_control_utils.hpp"
#include "shell_buffer_utils.hpp"
#include "unclosed_blocks.hpp"   // AIF-219 E15
#include "shell_var_utils.hpp"
#include "shell_eval_utils.hpp"
#include "shell_api_extras.hpp"
#include "shell_api.hpp"
#include "cli/dotscript_functions.hpp"   // AIF-218
#include "script_reader.hpp"

// NEW: date utilities
#include "expr/date/date_utils.hpp"
#include "expr/date/date_arith.hpp"

// engine-level cursor hook
#include "../xbase/cursor_hook.hpp"

extern "C" void while_set_condition_eval(bool(*)(xbase::DbArea&, const std::string&));
extern "C" void until_set_condition_eval(bool(*)(xbase::DbArea&, const std::string&));

// Private buffer helpers/state probes for buffered control-family replay
void cmd_WHILE_BUFFER(xbase::DbArea& A, std::istringstream& S);
void cmd_UNTIL_BUFFER(xbase::DbArea& A, std::istringstream& S);
extern "C" bool while_is_active();
extern "C" bool until_is_active();

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

char prompt_char = dottalk::build::ui::prompt_char_default;  // AIF-044 default; runtime-mutable

// -----------------------------------------------------------------------------
// Shell block-capture state
// NOTE:
//   After shell_execute_line unification, structured control blocks like
//   IF/LOOP/SCAN/WHILE/UNTIL must be handled by their own command/state logic.
//   The shell-level block capture remains only for DO/ENDDO shell-only grouping.
// -----------------------------------------------------------------------------
struct BlockCaptureState
{
    bool active = false;
    std::string begin_token;
    bool shell_only = false;              // DO/ENDDO are handled in the shell
    std::vector<std::string> lines;       // captured physical/logical command lines
    std::vector<std::string> end_stack;   // nesting stack of expected end tokens
};

static BlockCaptureState& block_state()
{
    static BlockCaptureState state;
    return state;
}

struct LoopCaptureState
{
    bool active = false;
    std::string end_token;
    std::vector<std::string> lines;
    dottalk::blocks::NestCounter nest;   // AIF-218 M4
};

static LoopCaptureState& loop_capture_state()
{
    static LoopCaptureState state;
    return state;
}

// ------------------------------------------------------------
// Simple std::cout buffering (CLI performance).
// ------------------------------------------------------------
namespace dt_cli_outbuf {
    static bool g_enabled = false;
    static std::vector<char>& out_buffer() {
        static std::vector<char> buf;
        return buf;
    }

    static void enable(std::size_t bytes = 256 * 1024) {
        if (g_enabled) return;
        auto& buf = out_buffer();
        buf.assign(bytes, '\0');
        std::cout.rdbuf()->pubsetbuf(buf.data(),
                                     static_cast<std::streamsize>(buf.size()));
        g_enabled = true;
    }

    static inline void flush_prompt() {
        std::cout.flush();
    }
}

namespace {

static void emit_exit_trace(const char* label)
{
#if DOTTALK_EXTRA_DIAGNOSTICS
    if (!cli::Settings::passiveDevDiagnosticsEnabled()) {
        return;
    }

    std::cerr << "[EXIT TRACE] " << label << "\n";
    std::cerr.flush();

    try {
        std::ofstream log("dottalk_exit_trace.log", std::ios::app);
        if (log.is_open()) {
            log << label << "\n";
            log.flush();
        }
    } catch (...) {
    }
#else
    (void)label;
#endif
}

// -----------------------------------------------------------------------------
// Existing helpers
// -----------------------------------------------------------------------------
static bool leading_command_is_sqlite(const std::string& s)
{
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    if (i >= s.size()) return false;
    if (s[i] == prompt_char) {
        size_t j = i + 1;
        if (j < s.size() && std::isspace(static_cast<unsigned char>(s[j]))) {
            i = j;
            while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
            if (i >= s.size()) return false;
        }
    }
    size_t j = i;
    while (j < s.size() && !std::isspace(static_cast<unsigned char>(s[j]))) ++j;
    if (j <= i) return false;
    const std::string first = s.substr(i, j - i);
    // ODBC QUERY carries SQL whose trailing ";" ends the statement, as SQLITE.
    // DUCKDB carries SQL too.
    const std::string verb = textio::up(first);
    return verb == "SQLITE" || verb == "ODBC" || verb == "DUCKDB";
}

bool last_semicolon_is_outside_quotes(const std::string& s)
{
    if (leading_command_is_sqlite(s)) return false;
    bool in_single = false, in_double = false, esc = false;
    for (char c : s) {
        if (esc) { esc = false; continue; }
        if (c == '\\') { esc = true; continue; }
        if (!in_double && c == '\'') { in_single = !in_single; continue; }
        if (!in_single && c == '\"') { in_double = !in_double; continue; }
    }
    if (in_single || in_double) return false;
    size_t i = s.find_last_not_of(" \t\r");
    return i != std::string::npos && s[i] == ';';
}

std::string strip_hash_comment(const std::string& s) {
    return dottalk::lexing::strip_inline_comment(s);
}

bool read_command_multiline(std::istream& in, std::string& out) {
    out.clear();
    std::string line;
    if (!std::getline(in, line)) return false;
    line = strip_hash_comment(line);
    std::string accum = line;
    while (last_semicolon_is_outside_quotes(accum)) {
        while (!accum.empty() &&
               (accum.back()==' ' || accum.back()=='\t' || accum.back()=='\r' || accum.back()==';')) {
            char c = accum.back();
            accum.pop_back();
            if (c == ';') break;
        }
        std::string more;
        if (!std::getline(in, more)) break;
        more = strip_hash_comment(more);
        if (!accum.empty() && !more.empty()) accum.push_back(' ');
        accum += more;
    }
    out = accum;
    return true;
}

bool begins_with_comment(const std::string& s) {
    return dottalk::lexing::is_comment_line(s);
}

std::string expand_shortcut_lead(const std::string& s) {
    std::istringstream iss(s);
    std::string first; iss >> first;
    if (first.empty()) return s;
    const std::string fullCmd = shell_shortcuts::resolve(first);
    if (fullCmd == first) return s;
    size_t argStart = s.find_first_not_of(" \t", first.size());
    if (argStart == std::string::npos) return fullCmd;
    std::string args = s.substr(argStart);
    size_t j = 0;
    while (j < args.size() && std::isspace(static_cast<unsigned char>(args[j]))) ++j;
    if (j) args.erase(0, j);
    return fullCmd + (args.empty() ? "" : (" " + args));
}

inline bool is_match(const std::string& u, const char* a, const char* b) {
    return u == a || u == b;
}

static std::string first_token(const std::string& line)
{
    std::istringstream iss(line);
    std::string tok;
    iss >> tok;
    return textio::up(tok);
}

static bool is_cancel_token(const std::string& U)
{
    return (U == "CANCEL" || U == "ABORT");
}

// -----------------------------------------------------------------------------
// IMPORTANT:
// shell-level block capture is now ONLY for DO/ENDDO.
// Structured control commands are handled by their own command/state logic.
// -----------------------------------------------------------------------------
static bool block_begin_token(const std::string& U, std::string& endtok, bool& shell_only)
{
    shell_only = false;

    if (U == "DO") {
        endtok = "ENDDO";
        shell_only = true;
        return true;
    }

    return false;
}

} // namespace

// -----------------------------------------------------------------------------
// Shell engine pointer API
// -----------------------------------------------------------------------------
// The non-owning binding is shared with embedded command hosts.

// -----------------------------------------------------------------------------
// Relations auto-refresh suppression
// -----------------------------------------------------------------------------
static thread_local int g_rel_refresh_suppress = 0;

// -----------------------------------------------------------------------------
// Cursor-change hook
// -----------------------------------------------------------------------------
static void on_cursor_changed(xbase::DbArea& moved, const char* /*reason*/, void* user) noexcept {
    if (shell_rel_refresh_is_suspended()) return;
    auto* eng = static_cast<xbase::XBaseEngine*>(user);
    if (!eng) return;
    try {
        xbase::DbArea* cur = eng->areaPtr(eng->currentArea());
        if (!cur || cur != &moved) return;
    } catch (...) { return; }
    relations_api::refresh_if_enabled();
}

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
static inline std::string basename_upper(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    auto slash = path.find_last_of('/');
    if (slash != std::string::npos) path.erase(0, slash + 1);
    auto dot = path.find_last_of('.');
    if (dot != std::string::npos) path.erase(dot);
    std::transform(path.begin(), path.end(), path.begin(),
                   [](unsigned char c){ return char(std::toupper(c)); });
    return path;
}

static inline bool is_digits(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s) if (!std::isdigit(c)) return false;
    return true;
}

/*
static int resolve_area_index_by_name(xbase::XBaseEngine& eng, const std::string& tokRaw) {
    std::string tok = textio::trim(tokRaw);
    if (tok.empty()) return -1;
    if (is_digits(tok)) {
        int n = 0; try { n = std::stoi(tok); } catch (...) { return -1; }
        if (n >= 0 && n < xbase::MAX_AREA) return n;
        return -1;
    }
    const std::string want = textio::up(tok);
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        xbase::DbArea& A = eng.area(i);
        if (!A.isOpen()) continue;
        const std::string base = basename_upper(A.name());
        if (base == want) return i;
    }
    return -1;
}
*/

// -----------------------------------------------------------------------------
// Buffer handling
// -----------------------------------------------------------------------------
// NOTE:
//   This interception must happen BEFORE generic shell block capture and before
//   normal execution. Otherwise loop/scan body lines leak through and execute
//   once immediately instead of being buffered.
// -----------------------------------------------------------------------------
static bool handle_buffers_if_active(xbase::XBaseEngine& eng,
                                     const std::string& U,
                                     const std::string& line_for_scan,
                                     const std::string& line_for_loop)
{
    using namespace dli;

    if (scanblock::state().active && !is_match(U, "ENDSCAN", "END SCAN")) {
        xbase::DbArea& curCap = eng.area(eng.currentArea());
        std::istringstream cap(line_for_scan);
        registry().run(curCap, "SCAN_BUFFER", cap);
        return true;
    }

    if (loopblock::state().active &&
        !is_match(U, "ENDLOOP", "END LOOP") &&
        !is_match(U, "ENDWHILE", "END WHILE") &&
        !is_match(U, "ENDUNTIL", "END UNTIL")) {
        xbase::DbArea& curCap = eng.area(eng.currentArea());
        std::istringstream cap(line_for_loop);
        registry().run(curCap, "LOOP_BUFFER", cap);
        return true;
    }

    return false;
}

// -----------------------------------------------------------------------------
// Loop execution
// -----------------------------------------------------------------------------
static void loop_exec_line(xbase::DbArea& area, const std::string& rawLine)
{
    (void)shell_execute_line(area, rawLine);
}

// -----------------------------------------------------------------------------
// BROWSETUI dispatch
// -----------------------------------------------------------------------------
[[maybe_unused]] static void browsetui_dispatch_line(xbase::DbArea& area, const std::string& rawLine)
{
    (void)shell_execute_line(area, rawLine);
}

static void execute_shell_only_block_lines(xbase::DbArea& area,
                                           const std::vector<std::string>& lines,
                                           std::size_t start,
                                           std::size_t end_exclusive)
{
    dottalk::dotscript::FunctionReader functions(dottalk::dotscript::ReaderKind::NoCapture);
    for (std::size_t i = start; i < end_exclusive; ++i) {
        const std::string tok = first_token(lines[i]);

        std::string endtok;
        bool shell_only = false;
        if (block_begin_token(tok, endtok, shell_only) && shell_only) {
            int depth = 1;
            std::size_t j = i + 1;
            for (; j < end_exclusive; ++j) {
                const std::string innerTok = first_token(lines[j]);
                std::string innerEnd;
                bool innerShellOnly = false;
                if (block_begin_token(innerTok, innerEnd, innerShellOnly) && innerShellOnly) {
                    ++depth;
                    continue;
                }
                if (innerTok == endtok) {
                    --depth;
                    if (depth == 0) break;
                }
            }
            if (j > i + 1) {
                execute_shell_only_block_lines(area, lines, i + 1, j);
            }
            i = j;
            continue;
        }

        if (tok == "ENDDO") continue;

        browsetui_dispatch_line(area, lines[i]);
    }
}

static void shell_execute_instrumented(xbase::DbArea& cur,
                                       const std::string& expandedLine)
{
    // SET TIMER instrumentation now lives in the canonical shell_execute_line
    // (src/cli/shell_api.cpp) so it fires uniformly for interactive commands
    // AND script/DO lines. This wrapper keeps only the polling concern; timing
    // it here too would double-print for every interactive command.
    auto& S = cli::Settings::instance();
    const bool polling_on = S.polling_on.load();

    if (polling_on) {
        pre_poll();
    }

    (void)shell_execute_line(cur, expandedLine);

    if (polling_on) {
        post_poll();
    }

    std::cout.flush();
}

// -----------------------------------------------------------------------------
// Main shell loop
// -----------------------------------------------------------------------------
int run_shell()
{
    using namespace xbase;
    using namespace dli;

#ifdef _WIN32
    const bool interactive_shell =
        (_isatty(_fileno(stdin)) != 0) &&
        (_isatty(_fileno(stdout)) != 0);
#else
    const bool interactive_shell =
        (isatty(STDIN_FILENO) != 0) &&
        (isatty(STDOUT_FILENO) != 0);
#endif

    if (!interactive_shell) {
        dt_cli_outbuf::enable();
    }

    colors::applyTheme(colors::Theme::Green);

    XBaseEngine eng;
    eng.selectArea(0);
    shell_bind_engine(&eng);

    xbase::cursor_hook::set_callback(&on_cursor_changed, &eng);
    relations_api::attach_engine(&eng);
    relations_api::set_autorefresh(true);

    register_shell_commands(eng, /*include_ui_cmds=*/true);
    dottalk::ensure_builtin_commands_registered();
    shell_eval_register_for_loops();
    loop_set_executor(+loop_exec_line);

    {
        DbArea& cur = eng.area(eng.currentArea());
        std::istringstream empty;
        try { cmd_INIT(cur, empty); } catch (...) { std::cerr << "INIT failed\n"; }
        std::cout.flush();
    }

    try {
        relations_boot::autoload();
    } catch (...) {
        std::cerr << "REL AUTOLOAD failed\n";
    }

    // Start app with cleared screen
    // clear();

    cli::cmdout::print_message(dottalk::helpdata::MessageId::ShellStartupBannerLine);
    cli::cmdout::print_line("");
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ShellStartupDevLine);
    cli::cmdout::print_line("");
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ShellStartupHelloLine);
    std::cout.flush();

    auto& router = cli::OutputRouter::instance();

    struct ShellCommandRouteGuard {
        cli::OutputRouter& router;
        bool active = false;

        ShellCommandRouteGuard(cli::OutputRouter& r, bool interactive)
            : router(r), active(true)
        {
            router.begin_shell_command(interactive);
            router.push_cout_redirect();
        }

        ~ShellCommandRouteGuard()
        {
            if (!active) return;
            router.pop_cout_redirect();
            router.end_shell_command();
        }

        ShellCommandRouteGuard(const ShellCommandRouteGuard&) = delete;
        ShellCommandRouteGuard& operator=(const ShellCommandRouteGuard&) = delete;
    };

//  using timer_clock = std::chrono::steady_clock;
//  static const auto shell_timer_base = timer_clock::now();

    // AIF-219 E15: inert unless --script feeds this loop.
    dottalk::blocks::Scope open_blocks(dottalk::blocks::shell_script());
    bool reached_end = false;

    std::string line;
    dottalk::dotscript::FunctionReader functions(dottalk::dotscript::ReaderKind::Capture, dottalk::dotscript::shell_script_file());
    std::size_t script_lines = 0;
    int consumed = 0;
    while (true) {
        if (block_state().active || loop_capture_state().active || functions.capturing()) std::cout << ".. ";
        else if (sqlsel::session_mode() == sqlsel::SessionMode::Sql) std::cout << "sql> ";
        else if (sqlsel::session_mode() == sqlsel::SessionMode::Other) std::cout << "other> ";
        else std::cout << prompt_char << " ";
        dt_cli_outbuf::flush_prompt();

        if (!read_script_command(std::cin, line, consumed)) { reached_end = true; break; }
        functions.at_line(script_lines + 1);
        open_blocks.at_line(script_lines + 1);   // AIF-219 E15: first physical line of the command
        script_lines += static_cast<std::size_t>(consumed > 0 ? consumed : 1);
        if (begins_with_comment(line)) continue;

        std::string trimmed = textio::trim(line);
        if (trimmed.empty()) continue;

        // ------------------------------------------------------------
        // BLOCK CAPTURE MODE (DO/ENDDO only)
        // ------------------------------------------------------------
        if (functions.take(trimmed)) continue;   // AIF-218: body of a FUNCTION

        if (block_state().active) {
            const std::string tok = first_token(trimmed);

            if (is_cancel_token(tok)) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::ShellBlockCancelled);
                block_state() = BlockCaptureState{};
                continue;
            }

            block_state().lines.push_back(trimmed);

            std::string nestedEnd;
            bool nestedShellOnly = false;
            if (block_begin_token(tok, nestedEnd, nestedShellOnly)) {
                block_state().end_stack.push_back(nestedEnd);
                continue;
            }

            if (!block_state().end_stack.empty() && tok == block_state().end_stack.back()) {
                block_state().end_stack.pop_back();

                if (block_state().end_stack.empty()) {
                    DbArea& cur = eng.area(eng.currentArea());
                    if (block_state().shell_only) {
                        if (block_state().lines.size() >= 2) {
                            execute_shell_only_block_lines(cur, block_state().lines, 1, block_state().lines.size() - 1);
                        }
                    } else {
                        for (const auto& L : block_state().lines)
                            browsetui_dispatch_line(cur, L);
                    }
                    block_state() = BlockCaptureState{};
                }
                continue;
            }

            continue;
        }

        if (loop_capture_state().active) {
            const std::string tok = first_token(trimmed);

            if (is_cancel_token(tok)) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::ShellLoopBlockCancelled);
                loop_capture_state() = LoopCaptureState{};
                continue;
            }

            const bool inner_end = loop_capture_state().nest.inner(
                dottalk::blocks::closer_of(loop_capture_state().end_token), trimmed);
            if (tok == loop_capture_state().end_token && !inner_end) {
                DbArea& cur = eng.area(eng.currentArea());

                for (const auto& L : loop_capture_state().lines) {
                    std::istringstream cap(L);

                    if (loop_capture_state().end_token == "ENDWHILE") {
                        cmd_WHILE_BUFFER(cur, cap);
                    } else if (loop_capture_state().end_token == "ENDUNTIL") {
                        cmd_UNTIL_BUFFER(cur, cap);
                    } else if (loop_capture_state().end_token == "ENDSCAN") {
                        cmd_SCAN_BUFFER(cur, cap);
                    } else {
                        // ENDLOOP
                        cmd_LOOP_BUFFER(cur, cap);
                    }
                }

                ShellCommandRouteGuard route_guard(router, interactive_shell);
                shell_execute_instrumented(cur, trimmed);

                loop_capture_state() = LoopCaptureState{};
                continue;
            }

            loop_capture_state().lines.push_back(trimmed);
            continue;
        }

        const std::string typedVerb = first_token(trimmed);
        const std::string expandedLine = expand_shortcut_lead(trimmed);
        std::istringstream tok(expandedLine);
        std::string cmdToken;
        tok >> cmdToken;
        const std::string U = dottalk::lexicon::normalize_token(cmdToken);
        const auto& tokinfo = dottalk::lexicon::classify_token(U);
        (void)tokinfo;

        // ------------------------------------------------------------
        // IMPORTANT:
        // Loop/scan/while/until body buffering must happen BEFORE any
        // shell-level block capture or normal execution.
        // ------------------------------------------------------------
        if (handle_buffers_if_active(eng, U, expandedLine, expandedLine)) {
            continue;
        }

        std::string endtok;
        bool shell_only = false;
        if (block_begin_token(U, endtok, shell_only)) {
            block_state().active = true;
            block_state().begin_token = U;
            block_state().shell_only = shell_only;
            block_state().lines.clear();
            block_state().lines.push_back(expandedLine);
            block_state().end_stack.clear();
            block_state().end_stack.push_back(endtok);
            continue;
        }

        if (U == "QUIT" || U == "EXIT") {
            if (!dottalk::dirty::maybe_prompt_all(eng, "QUIT")) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::ShellQuitCanceled);
                continue;
            }
            emit_exit_trace("loop break requested");
            break;
        }

        DbArea& cur = eng.area(eng.currentArea());

        // Shell-only paging / cout redirection for this one command.
        ShellCommandRouteGuard route_guard(router, interactive_shell);

        const auto err_gen0 = xbase::error::error_generation();
        // AIF-220: the prompt and --script loop expand shortcuts here, before
        // shell_execute_line. Record the typed word so DO stays distinguishable
        // from DOTSCRIPT. The scope restores the previous word afterwards.
        ShellTypedVerbScope typed_verb(typedVerb, true);
        shell_execute_instrumented(cur, expandedLine);

        // --script reads its lines through this loop, so STOP_ON_ERROR has to
        // be asked here too. At the prompt script_depth is 0 and nothing stops.
        if (sqlsel::script_depth > 0 && xbase::error::errorstop_tripped(err_gen0)) {
            std::cout << "SCRIPT: stopped (STOP_ON_ERROR "
                      << xbase::error::errorstop_level_name(xbase::error::get_errorstop()) << ") at: "
                      << expandedLine << "\n";
            sqlsel::abandon_script_transaction();
            break;
        }

        if (!loop_capture_state().active) {
            if (U == "WHILE" && while_is_active()) {
                loop_capture_state().active = true;
                loop_capture_state().end_token = "ENDWHILE";
                loop_capture_state().lines.clear();
                continue;
            }
            if (U == "UNTIL" && until_is_active()) {
                loop_capture_state().active = true;
                loop_capture_state().end_token = "ENDUNTIL";
                loop_capture_state().lines.clear();
                continue;
            }
            if (U == "LOOP" && loopblock::state().active) {
                loop_capture_state().active = true;
                loop_capture_state().end_token = "ENDLOOP";
                loop_capture_state().lines.clear();
                continue;
            }
            if (U == "SCAN" && scanblock::state().active) {
                loop_capture_state().active = true;
                loop_capture_state().end_token = "ENDSCAN";
                loop_capture_state().lines.clear();
                continue;
            }
        }
    }

    functions.finish();
    // AIF-219 E15. Only at the end of the file: QUIT, EXIT and an earlier
    // stop end the run on purpose. This reader captures WHILE and UNTIL only
    // through loop_capture_state(), so a CANCEL there has let them go.
    if (reached_end && sqlsel::script_depth > 0) {
        const auto& cap = loop_capture_state();
        if (open_blocks.report_open(nullptr,
                                    cap.active && cap.end_token == "ENDWHILE",
                                    cap.active && cap.end_token == "ENDUNTIL")) {
            std::cout << "SCRIPT: stopped (STOP_ON_ERROR "
                      << xbase::error::errorstop_level_name(xbase::error::get_errorstop())
                      << ") at: end of script\n";
            sqlsel::abandon_script_transaction();
        }
    }

    {
        emit_exit_trace("before cmd_SHUTDOWN");
        DbArea& cur = eng.area(eng.currentArea());
        std::istringstream empty;
        try { cmd_SHUTDOWN(cur, empty); } catch (...) { std::cerr << "SHUTDOWN failed\n"; }
        std::cout.flush();
        emit_exit_trace("after cmd_SHUTDOWN");
    }

    try {
        if (relations_boot::autosave_enabled()) {
            emit_exit_trace("before relations_boot::autosave");
            relations_boot::autosave();
            emit_exit_trace("after relations_boot::autosave");
        } else {
            emit_exit_trace("relations_boot::autosave disabled");
        }
    } catch (...) {
        std::cerr << "REL AUTOSAVE failed\n";
    }

    emit_exit_trace("before cursor_hook detach");
    xbase::cursor_hook::set_callback(nullptr, nullptr);
    emit_exit_trace("after cursor_hook detach");

    emit_exit_trace("before relations_api detach");
    relations_api::attach_engine(nullptr);
    emit_exit_trace("after relations_api detach");

    emit_exit_trace("before g_shell_engine clear");
    shell_bind_engine(nullptr);
    emit_exit_trace("before return 0");
    return 0;
}
