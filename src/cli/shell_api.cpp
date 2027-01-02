// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// File: src/cli/shell_api.cpp
// Purpose: Shell-facing adapters that bridge command dispatch, expression
//          evaluation, script resolution, and console I/O helpers.
// Boundary: Keep engine ownership in xbase/workareas and command-specific help
//           text in command units; this layer is shared shell glue.

#include "shell_api.hpp"
#include "common/disk_case.hpp"
#include "cli/dotscript_lexing.hpp"

#include <sstream>
#include <string>
#include <cctype>
#include <iostream>
#include <vector>
#include <memory>
#include <algorithm>
#include <iomanip>
#include <locale>
#include <cmath>
#include <chrono>

#include "xbase.hpp"
#include "cli/command_registry.hpp"
#include "textio.hpp"
#include "shell_shortcuts.hpp"
#include "shell_var_utils.hpp"
#include "shell_control_utils.hpp"
#include "shell_eval_utils.hpp"
#include "shell.hpp"
#include "shell_api_extras.hpp"
#include "cli/command_output.hpp"
#include "cli/expr/value_eval.hpp"
#include "xexpr/array_value.hpp"   // AIF-038: bare indexed assignment
#include "cli/rel_refresh_suppress.hpp"
#include "set_relations.hpp"          // relations_api::refresh_if_enabled()
#include "cli/settings.hpp"
#include "sqlsel/mode.hpp"
#include "sqlsel_statement.hpp"
#include "xbase_error_context.hpp"
#include "cli/dotscript_functions.hpp"   // AIF-218

#include "common/path_resolver.hpp"
#include "common/path_state.hpp"

using dli::registry;

namespace {
    static inline bool is_space(unsigned char c) {
        return (c==' '||c=='\t'||c=='\r'||c=='\n');
    }

    static inline std::string trim(std::string s) {
        while (!s.empty() && is_space((unsigned char)s.front())) s.erase(s.begin());
        while (!s.empty() && is_space((unsigned char)s.back()))  s.pop_back();
        return s;
    }

    static bool begins_with_comment(const std::string& raw) {
        return dottalk::lexing::is_comment_line(raw);
    }

    static std::string expand_shortcut_lead(const std::string& s) {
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

    static bool is_ident_like_expr(const std::string& s) {
        if (s.empty()) return false;
        const unsigned char c0 = static_cast<unsigned char>(s[0]);
        if (!(std::isalpha(c0) || s[0] == '_' || s[0] == '$')) return false;
        for (char c : s) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (!(std::isalnum(uc) || c == '_' || c == '$')) return false;
        }
        return true;
    }

    static int field_index_ci_expr(const xbase::DbArea& area, std::string_view name) {
        const auto& Fs = area.fields();
        std::string want(name);
        want = textio::up(textio::trim(want));
        for (int i = 0; i < static_cast<int>(Fs.size()); ++i) {
            std::string got = textio::up(textio::trim(Fs[static_cast<size_t>(i)].name));
            if (got == want) return i + 1;
        }
        return 0;
    }

    static std::string format_eval_number(double v)
    {
        const double iv = std::floor(v);
        if (std::fabs(v - iv) < 1e-9) {
            std::ostringstream o;
            o.imbue(std::locale::classic());   // AIF-031: no thousands grouping
            o << static_cast<long long>(iv);
            return o.str();
        }
        std::ostringstream o;
        o.imbue(std::locale::classic());       // AIF-031: no thousands grouping
        o << std::fixed << std::setprecision(10) << v;
        std::string s = o.str();
        while (!s.empty() && s.find('.') != std::string::npos && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
        return s.empty() ? "0" : s;
    }

    static bool looks_like_expression_candidate(xbase::DbArea& area, const std::string& raw) {
        const std::string s = trim(raw);
        if (s.empty()) return false;

        if (s == ".T." || s == ".F.") return true;

        const char c0 = s.front();
        if (c0 == '"' || c0 == '\'') return true;
        if (std::isdigit(static_cast<unsigned char>(c0))) return true;
        if ((c0 == '+' || c0 == '-' || c0 == '.') &&
            s.size() > 1 &&
            std::isdigit(static_cast<unsigned char>(s[1]))) return true;

        for (char c : s) {
            switch (c) {
                case '(':
                case ')':
                case ',':
                case '+':
                case '-':
                case '*':
                case '/':
                case '=':
                case '<':
                case '>':
                case '"':
                case '\'':
                    return true;
                default:
                    break;
            }
        }

        if (area.isOpen() && is_ident_like_expr(s) && field_index_ci_expr(area, s) > 0)
            return true;

        return false;
    }

    static bool try_shell_expression_fallback(xbase::DbArea& area,
                                              const std::string& expr,
                                              bool print_result)
    {
        const std::string s = trim(expr);
        if (!looks_like_expression_candidate(area, s)) return false;

        std::string err;
        const auto ev = dottalk::expr::eval_any(area, s, &err);

        using EV = dottalk::expr::EvalValue;
        switch (ev.kind) {
            case EV::K_String:
                if (print_result) cli::cmdout::print_line(ev.text);
                return true;
            case EV::K_Number:
                if (print_result) cli::cmdout::print_line(ev.digits.empty() ? format_eval_number(ev.number) : ev.digits);
                return true;
            case EV::K_Bool:
                if (print_result) cli::cmdout::print_line(ev.tf ? ".T." : ".F.");
                return true;
            default:
                return false;
        }
    }
}

namespace {
    struct ScriptFrame {
        std::filesystem::path file;
        std::filesystem::path dir;
        bool subscript = false;
    };

    static std::vector<ScriptFrame>& script_stack() {
        static std::vector<ScriptFrame> st;
        return st;
    }

    static std::filesystem::path normalize_script_path(std::filesystem::path p) {
        // On-disk spelling, so DO X64 finds x64.dts on a case-sensitive file
        // system (disk_case.hpp). Identity on Windows.
        p = dottalk::diskcase::on_disk(p.lexically_normal());
        try {
            if (std::filesystem::exists(p)) return std::filesystem::weakly_canonical(p);
        } catch (...) {}
        return p;
    }
}

std::filesystem::path shell_script_current_dir()
{
    auto& st = script_stack();
    return st.empty() ? std::filesystem::path{} : st.back().dir;
}

bool shell_script_active()
{
    return !script_stack().empty();
}

bool shell_script_in_subscript()
{
    auto& st = script_stack();
    return !st.empty() && st.back().subscript;
}

// AIF-145 script side (owner rulings 2026-12-09). Until then the prompt used
// the SCRIPTS slot alone and a script used its own folder alone: a nested
// `DO x64` never reached SCRIPTS, a same-named file beside the caller ran in
// silence, and a qualified path inside a script resolved under the caller,
// against the usage text. Now one ladder serves both, and every candidate it
// considers is recorded so DOTSCRIPT WHICH can show it and DO can name what a
// bare name shadowed. Never the process working directory, never tests/.
ScriptResolution shell_resolve_script(const std::string& token)
{
    namespace fs = std::filesystem;
    ScriptResolution r;
    fs::path p(token);
    if (!p.has_extension()) p.replace_extension(".dts");

    auto exists_file = [](const fs::path& c) {
        std::error_code ec;
        return fs::is_regular_file(c, ec);
    };

    if (p.is_absolute()) {
        r.rule = "absolute";
        r.chosen = normalize_script_path(p);
        r.tried.push_back({"absolute", r.chosen});
        r.found = exists_file(r.chosen);
        return r;
    }

    // An explicit ./ or ../ written in a script is relative to that script
    // (S-1: "a script path in a script beats the temp environmental path").
    // 18 tracked scripts say `DO ..\x64`; RELJOIN went red when this was DATA.
    const std::string first = p.begin() != p.end() ? p.begin()->string() : std::string();
    if (shell_script_active() && (first == "." || first == "..")) {
        r.rule = "relative to the calling script";
        r.chosen = normalize_script_path(shell_script_current_dir() / p);
        r.tried.push_back({"caller relative", r.chosen});
        r.found = exists_file(r.chosen);
        return r;
    }

    if (p.has_parent_path()) {
        // S-2: a qualified relative path means DATA, at the prompt and nested.
        r.rule = "qualified (DATA)";
        r.chosen = normalize_script_path(dottalk::paths::state().data_root / p);
        r.tried.push_back({"DATA", r.chosen});
        r.found = exists_file(r.chosen);
        return r;
    }

    // S-1: bare name. The caller's folder first (a path written in a script
    // beats the session's SET PATH SCRIPTS), then SCRIPTS, then the default.
    r.rule = "bare name";
    std::vector<std::pair<std::string, fs::path>> rungs;
    if (shell_script_active())
        rungs.push_back({"caller folder", shell_script_current_dir() / p});
    rungs.push_back({"SCRIPTS", dottalk::paths::get_slot(dottalk::paths::Slot::SCRIPTS) / p});
    rungs.push_back({"default scripts", dottalk::paths::state().data_root / "scripts" / p});
    // S-5: per-user script folders, LAST and only when configured (the folder
    // exists). Never ahead of the project's own scripts; WHICH shows them and
    // a name that also exists above them is reported as shadowing them.
    {
        const auto& st = dottalk::paths::state();
        const std::pair<const char*, fs::path> user_rungs[] = {
            {"user scripts",    st.cur_scripts_root},
            {"public scripts",  st.pub_scripts_root},
            {"default user scripts", st.def_scripts_root},
        };
        for (const auto& [rung, dir] : user_rungs) {
            std::error_code ec;
            if (!dir.empty() && fs::is_directory(dir, ec)) rungs.push_back({rung, dir / p});
        }
    }

    auto key = [](const fs::path& q) {
        std::string s = q.lexically_normal().generic_string();
#ifdef _WIN32
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
#endif
        return s;
    };
    std::vector<std::string> seen;
    for (auto& [rung, cand] : rungs) {
        const fs::path n = normalize_script_path(cand);
        const std::string k = key(n);
        if (std::find(seen.begin(), seen.end(), k) != seen.end()) continue;   // same folder twice
        seen.push_back(k);
        r.tried.push_back({rung, n});
        if (!exists_file(n)) continue;
        if (!r.found) { r.chosen = n; r.found = true; }
        else r.shadowed.push_back(n);
    }
    if (!r.found && !r.tried.empty()) r.chosen = r.tried.front().second;
    return r;
}

std::filesystem::path shell_resolve_script_path(const std::string& token)
{
    return shell_resolve_script(token).chosen;
}

bool shell_script_push(const std::filesystem::path& scriptFile, bool as_subscript, std::string* err)
{
    auto& st = script_stack();
    const auto full = normalize_script_path(scriptFile);

    // AIF-218 M4: subscripts nest. Depth is capped by the caller
    // (kDotScriptMaxScriptDepth in cmd_dotscript.cpp). Re-entering a script
    // that is running stays refused: recursion belongs to functions.
    for (const auto& f : st) {
        if (normalize_script_path(f.file) == full) {
            if (err) *err = "self-call/recursive script call is not allowed";
            return false;
        }
    }
    st.push_back(ScriptFrame{full, full.parent_path(), as_subscript});
    return true;
}

void shell_script_pop()
{
    auto& st = script_stack();
    if (!st.empty()) st.pop_back();
}

// AIF-220: typed verb, recorded before shortcut expansion. See shell_api.hpp.
namespace {
thread_local std::string g_typed_verb;
thread_local bool g_typed_verb_provided = false;

std::string typed_first_token(const std::string& line) {
    std::istringstream iss(line);
    std::string tok;
    iss >> tok;
    return textio::up(tok);
}
} // namespace

ShellTypedVerbScope::ShellTypedVerbScope(std::string typed_verb, bool caller_expanded)
    : previous_(g_typed_verb), previous_provided_(g_typed_verb_provided) {
    g_typed_verb = textio::up(std::move(typed_verb));
    if (caller_expanded) g_typed_verb_provided = true;
}

ShellTypedVerbScope::~ShellTypedVerbScope() {
    g_typed_verb = std::move(previous_);
    g_typed_verb_provided = previous_provided_;
}

std::string shell_typed_verb() { return g_typed_verb; }

bool shell_typed_verb_take_provided() {
    const bool provided = g_typed_verb_provided;
    g_typed_verb_provided = false;
    return provided;
}

// Records the typed first token of a line this dispatcher expands itself,
// unless a caller that expanded the line already recorded it.
struct TypedVerbAdoption {
    std::unique_ptr<ShellTypedVerbScope> own;
    explicit TypedVerbAdoption(const std::string& line) {
        if (shell_typed_verb_take_provided()) return;
        own = std::make_unique<ShellTypedVerbScope>(typed_first_token(line));
    }
};

void tell_lost_audit_log();   // cmd_user.cpp

// An audit log that cannot be written stops nothing, and is not kept quiet either. Any command
// can sign in, be refused or change a right, so every one is asked when it ends.
struct TellLostAuditLog {
    ~TellLostAuditLog() { tell_lost_audit_log(); }
};

// Low-level dispatch of a single already-prepared command line through the registry.
// Kept for compatibility with existing callers and tests.
bool shell_dispatch(xbase::DbArea& area, const std::string& rawLine)
{
    // Skip blank / comment lines
    std::string line = trim(rawLine);
    TypedVerbAdoption typed_verb(line);
    const TellLostAuditLog tell;
    if (line.empty()) return true;
    if (line[0] == '#') return true;
    if (line.size() >= 2 && line[0]=='/' && line[1]=='/') return true;
    // Expand first token via shortcut resolver
    line = cli::preprocess_for_dispatch(expand_shortcut_lead(line));

    std::istringstream tok(line);
    std::string cmd;
    tok >> cmd;
    if (cmd.empty()) return true;

    const std::string U = textio::up(cmd);
    if (!registry().run(area, U, tok)) {
        if (try_shell_expression_fallback(area, line, false))
            return true;
        return false;
    }
    return true;
}

bool shell_preexpand_line(const std::string& rawLine, std::string& out)
{
    if (begins_with_comment(rawLine)) { out = rawLine; return false; }

    std::string trimmed = trim(rawLine);
    if (trimmed.empty()) { out = rawLine; return false; }

    std::string prepared = cli::preprocess_for_dispatch(expand_shortcut_lead(trimmed));
    std::istringstream tok0(prepared);
    std::string cmdToken0;
    tok0 >> cmdToken0;
    if (cmdToken0.empty()) { out = rawLine; return false; }

    const std::string U0 = textio::up(cmdToken0);
    if (dottalk::shell_if_is_suppressed() && !dottalk::is_if_control_command(U0)) {
        out = rawLine;
        return false;
    }
    if (U0 == "SET" || U0 == "SHOW" || U0 == "CLEAR") {
        std::string sub;
        tok0 >> sub;
        const std::string subU = textio::up(sub);
        if (subU == "VAR" || subU == "VAR!") {
            out = rawLine;
            return false;
        }
    }

    std::string macroLine;
    std::string errName;
    if (!dottalk::expand_macros_outside_quotes(prepared, macroLine, errName)) {
        out = rawLine;
        return false;
    }
    out = std::move(macroLine);
    return true;
}

static bool shell_execute_line_impl(xbase::DbArea& area, const std::string& rawLine, bool expandMacros)
{
    TypedVerbAdoption typed_verb(rawLine);
    if (begins_with_comment(rawLine)) return true;
    const TellLostAuditLog tell;

    std::string trimmed = trim(rawLine);
    if (trimmed.empty()) return true;
    dottalk::dotscript::DispatchScope function_scope(trimmed);
    if (function_scope.skip()) return true;

    std::string prepared = cli::preprocess_for_dispatch(expand_shortcut_lead(trimmed));

    std::istringstream tok0(prepared);
    std::string cmdToken0;
    tok0 >> cmdToken0;
    if (cmdToken0.empty()) return true;

    const std::string U0 = textio::up(cmdToken0);
    if (dottalk::shell_if_is_suppressed() && !dottalk::is_if_control_command(U0))
        return true;

    if (sqlsel::sql_mode() && registry().map().find(U0) == registry().map().end() &&
        looks_like_expression_candidate(area, prepared)) {
        std::cout << "SQL MODE: expected a SQL command; native expression fallback "
                     "is disabled. Use SQLSEL or SET MODE NATIVE.\n";
        xbase::error::set_last_error(xbase::error::e_unrecognized_command_form());
        sqlsel::note_failed_line("not a SQL command: " + prepared);
        return true;
    }

    {
        dottalk::VarCmdResult vr = dottalk::try_handle_var_command(area, prepared);
        if (vr.handled) return vr.ok;
    }

    std::string macroLine;
    if (expandMacros) {
        std::string errName;
        if (!dottalk::expand_macros_outside_quotes(prepared, macroLine, errName)) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::MacroUndefinedVariable,
                {{"name", errName}});
            return false;
        }
    } else {
        macroLine = prepared;
    }

    std::istringstream tok(macroLine);
    std::string cmdToken;
    tok >> cmdToken;
    if (cmdToken.empty()) return true;

    const std::string U = textio::up(cmdToken);
    std::string routed_command = U;

    // Modes own aliases, never canonical commands or data semantics. In SQL
    // mode SELECT is the SQLSEL alias, while SQLSEL itself remains available in
    // every mode. Native relation state is blocked so a statement cannot
    // silently inherit cursor-oriented REL behavior.
    if (sqlsel::sql_mode()) {
        bool relation_command =
            U == "REL" || U == "RELATIONS" || U == "REL_LIST" || U == "REL_REFRESH";
        if (U == "SET") {
            std::string set_sub;
            tok >> set_sub;
            set_sub = textio::up(set_sub);
            relation_command = set_sub == "RELATION" || set_sub == "RELATIONS";
            tok.clear();
            tok.seekg(static_cast<std::streamoff>(cmdToken.size()));
        }
        if (relation_command) {
            std::cout << "SQL MODE: REL and SET RELATION are unavailable; "
                         "use SQLSEL JOIN or SET MODE NATIVE.\n";
            return true;
        }
        if (U == "SELECT" || U == "INSERT" || U == "UPDATE" || U == "DELETE" ||
            U == "BEGIN" || U == "COMMIT" || U == "ROLLBACK") {
            routed_command = "SQLSEL";
            // SQLSEL normally receives the tail after its own command token.
            // SQL-mode aliases need the SQL verb as part of the statement.
            tok.clear();
            tok.str(macroLine);
        }
    }

    // AIF-038, owner ruling 2026-12-29: the bare statement $a[i] = expr runs as
    // VAR a[i] = expr, so it has one implementation and passes the same registry
    // checks. Only a well-formed indexed assignment is taken. $a = expr, every
    // other line that starts with '$', SQL mode and a command already registered
    // under that token keep their earlier behavior.
    if (!sqlsel::sql_mode() && cmdToken[0] == '$') {
        std::string rest;
        if (dottalk::array::bare_indexed_assignment(macroLine, rest) &&
            registry().map().find(U) == registry().map().end() &&
            registry().map().find("VAR") != registry().map().end()) {
            routed_command = "VAR";
            tok.clear();
            tok.str(rest);
        }
    }

    // SET TIMER instrumentation. This is the single canonical executor every
    // front-end routes through (interactive REPL, DO/DOTSCRIPT, init/shutdown
    // scripts, loop bodies), so placing the timer here -- rather than only in
    // the interactive wrapper -- makes `SET TIMER ON` report per-command
    // elapsed inside scripts too (benchmarks can self-time). Guarded by the
    // opt-in flag, so it is inert unless the user turns the timer on.
    auto& S = cli::Settings::instance();
    const bool timer_on = S.timer_on.load();
    using timer_clock = std::chrono::steady_clock;
    static const auto shell_timer_base = timer_clock::now();

    timer_clock::time_point t0{};
    if (timer_on) {
        t0 = timer_clock::now();
        const double t0_sec =
            std::chrono::duration<double>(t0 - shell_timer_base).count();
        std::cout << std::fixed << std::setprecision(9)
                  << "TIMER START: " << t0_sec << " s\n";
    }

    bool ok;
    {
        RelRefreshGuard guard(shell_is_rel_refresh_suppression_command(routed_command));
        // Any other line that records an error inside an open SQL transaction
        // marks it. SQLSEL marks its own, because a refused SELECT or COMMIT must not.
        const auto err_gen0 = xbase::error::error_generation();
        const bool ran = dottalk::dotscript::handle_routed_line(area, routed_command, macroLine) ||   // AIF-218
                         registry().run(area, routed_command, tok);
        if (routed_command != "SQLSEL" && xbase::error::error_generation() != err_gen0 &&
            xbase::error::get_last_error().get_severity() == xbase::error::severity::error)
            sqlsel::note_failed_line(macroLine);
        if (!ran) {
            if (!sqlsel::sql_mode() && try_shell_expression_fallback(area, macroLine, true)) {
                ok = true;
            } else if (sqlsel::sql_mode()) {
                std::cout << "SQL MODE: expected a SQL command; native expression fallback "
                             "is disabled. Use SQLSEL or SET MODE NATIVE.\n";
                xbase::error::set_last_error(xbase::error::e_unrecognized_command_form());
                sqlsel::note_failed_line("not a SQL command: " + macroLine);
                ok = true;
            } else {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::UnknownCommand,
                    {{"command", cmdToken}});
                xbase::error::set_last_error(xbase::error::e_unrecognized_command_form());
                sqlsel::note_failed_line("unknown command: " + cmdToken);
                ok = false;
            }
        } else {
            ok = true;
        }
    }

    // -------------------------------------------------------------------
    // Relation auto-refresh (AIF-120, 2026-08-22)
    // -------------------------------------------------------------------
    // This is the canonical executor every front-end routes through, so one
    // call here maintains SET RELATION children after ANY command that moved
    // the cursor -- GO/GOTO/SKIP/TOP/BOTTOM, SEEK/FIND, LOCATE/CONTINUE --
    // with no per-command wrapper in shell_commands.cpp and no new opinion
    // needed when a future cursor mover is added.
    //
    // WHY IT IS HERE AND NOT IN THE ENGINE HOOK. xbase::cursor_hook was built
    // for exactly this: shell.cpp installs on_cursor_changed, which does this
    // work and honours the same suppression counter. But cursor_hook::notify()
    // has NO CALL SITES anywhere in the tree, so that callback never fires.
    // shell_commands.cpp then had its manual refresh REMOVED from the cursor
    // movers on the strength of that hook ("rely on engine cursor hook"),
    // which left SET RELATION children stale after every parent movement --
    // measured as USE_AGAIN UA_T12b. The hook and its Guard sites are left in
    // place deliberately; removing them is a separate ruling.
    //
    // THE SUPPRESSION LIST IS HONOURED ON PURPOSE. refresh_from_parent_name
    // matches by SCAN, not index seek (set_relations.cpp:346), so refreshing
    // after COUNT/LIST/SUM over a large table would cost a full child scan per
    // call. This is the SAME predicate RelRefreshGuard uses above, so the
    // suppress-during and skip-after halves of the policy cannot drift apart.
    if (!shell_is_rel_refresh_suppression_command(routed_command))
        relations_api::refresh_if_enabled();

    if (timer_on) {
        const auto t1 = timer_clock::now();
        const double t1_sec =
            std::chrono::duration<double>(t1 - shell_timer_base).count();
        const double elapsed_sec =
            std::chrono::duration<double>(t1 - t0).count();
        std::cout << std::fixed << std::setprecision(9)
                  << "TIMER END  : " << t1_sec << " s\n"
                  << "ELAPSED    : " << elapsed_sec << " s\n";
    }

    return ok;
}

// Public API wrapper expected by dispatch_shim and tests.
// Canonical shell execution path. All front-ends should call this.
bool shell_execute_line(xbase::DbArea& area, const std::string& rawLine)
{
    return shell_execute_line_impl(area, rawLine, true);
}

bool shell_execute_expanded_line(xbase::DbArea& area, const std::string& expandedLine)
{
    return shell_execute_line_impl(area, expandedLine, false);
}

bool shell_dispatch_line(xbase::DbArea& area, const std::string& line)
{
    return shell_dispatch(area, line);
}
