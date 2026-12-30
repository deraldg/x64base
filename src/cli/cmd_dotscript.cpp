// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/commands/cmd_dotscript.cpp
// DOTSCRIPT runner with TRACE banner, deterministic paths, @file and nested subscripts.

// @dottalk.usage v1
// owner: DOT|DOTSCRIPT
// command: DOTSCRIPT
// category: script
// status: supported
// noargs: usage
// effect: execute
// mutates: delegates script commands session
// usage-access: DOTSCRIPT USAGE
// summary:
//   Run a DotTalk++ script file, resolving bare names through SCRIPTS,
//   supporting @file notation, TRACE mode, and subscript nesting
//   under a named depth cap.
//
// usage:
//   DOTSCRIPT USAGE
//   DOTSCRIPT <file>
//   DOTSCRIPT @<file>
//   DOTSCRIPT TRACE
//   DOTSCRIPT TRACE ON
//   DOTSCRIPT TRACE OFF
//   DOTSCRIPT TRACE <file>
//   DOTSCRIPT TRACE @<file>
//   DOTSCRIPT TRACE ON <file>
//   DOTSCRIPT TRACE OFF <file>
//   DOTSCRIPT TRACE ON @<file>
//   DOTSCRIPT TRACE OFF @<file>
//   DOTSCRIPT WHICH <file>
//
// examples:
//   DOTSCRIPT myscript
//   DOTSCRIPT TRACE myscript
//   DOTSCRIPT myscript OUT run.txt
//   DOTSCRIPT WHICH myscript
//
// notes:
//   DOTSCRIPT with no arguments shows usage.
//   DOTSCRIPT reads an external script file and executes each nonblank,
//   noncomment line through the shell command executor.
//   Script comments/blank lines are ignored when they begin with *, //, &&, or ; after trimming.
//   ONE SEARCH ORDER AT THE PROMPT AND INSIDE A SCRIPT (AIF-145 script side,
//   owner rulings S-1..S-3, 2026-12-09). A bare name is looked for in the
//   calling script's folder (inside a script), then the SET PATH SCRIPTS slot,
//   then the default DATA/scripts; the first existing file wins. A qualified
//   relative path uses DATA, at the prompt and inside a script alike, except
//   that ./ and ../ inside a script are relative to that script. Absolute
//   paths are exact; a missing extension means .dts. Never the process working
//   directory, never tests/. Before that date a script searched only its own
//   folder (SCRIPTS never reached, a same-named sibling ran in silence) and the
//   prompt used SCRIPTS alone, so SET PATH SCRIPTS hid DATA/scripts entirely.
//   A miss lists every place looked. A bare name found in more than one place
//   runs the first and prints each shadowed file.
//   DOTSCRIPT WHICH <file> prints that search rung by rung and the file that
//   would run; it executes nothing.
//   @file notation is accepted and unquoted before path resolution.
//   TRACE without a file reports the current trace state and usage.
//   TRACE ON/OFF changes global DOTSCRIPT trace state.
//   TRACE <file> runs a single script with trace enabled without changing global trace state.
//   Scripts may nest up to kDotScriptMaxScriptDepth active DOTSCRIPT runs
//   (include/cli/dotscript_frames.hpp). Function calls use none of that depth.
//   That cap is the build vector DOTTALK_DOTSCRIPT_MAX_SCRIPT_DEPTH (default 16);
//   BUILDVECTORS reports it as DotScript script depth.
//   A script that is already running cannot be called again from inside itself.
//   AIF-219 E15: when a script ends with an IF, LOOP, SCAN, WHILE or UNTIL block
//   it opened still open, DOTSCRIPT reports each one with its line. With
//   STOP_ON_ERROR OFF (the default) this is a warning and the block stays open.
//   With STOP_ON_ERROR WARNING or ERROR it is an error, and the script stops.
//   DOTSCRIPT itself delegates side effects to the commands inside the script; it is not read-only.
//
// risk:
//   reads_files: yes
//   executes_commands: yes
//   mutates_data: depends on script contents
//   mutates_session: depends on script contents
//   writes_files: depends on script contents
//   trace_state_mutation: DOTSCRIPT TRACE ON/OFF
//   read_only: DOTSCRIPT WHICH
//   nesting_limit: kDotScriptMaxScriptDepth active scripts; function calls not counted
//   unclosed_block_report: warning; error when STOP_ON_ERROR is not OFF
//   no_transaction_or_rollback: yes
//
// related:
//   TEST
//   CMDHELP
//   WORKSPACE
//   CREATE
//   USE
//

#include <filesystem>
#include "cli/dotscript_functions.hpp"   // AIF-218
#include "cli/dotscript_frames.hpp"      // AIF-218 M4: kDotScriptMaxScriptDepth
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "shell_api.hpp"
#include "xbase.hpp"
#include "shell_transcript.hpp"
#include "script_reader.hpp"   // read_script_command: shared ';'-continuation reader
#include "sqlsel_statement.hpp"
#include "xbase_error_context.hpp"  // stop_on_error[severity] threshold + trip check
#include "cli/dotscript_lexing.hpp" // canonical comment/line lexing (AIF-037)
#include "shell_buffer_utils.hpp"   // dottalk::handle_buffers_if_active -- the body-buffer gate
#include "shell_lexicon.hpp"        // dottalk::lexicon::normalize_token
#include "unclosed_blocks.hpp"      // AIF-219 E15

using xbase::DbArea;

extern "C" xbase::XBaseEngine* shell_engine();

namespace {

static DbArea& current_shell_area_or(DbArea& fallback)
{
    if (auto* eng = shell_engine()) {
        try {
            return eng->area(eng->currentArea());
        } catch (...) {
        }
    }
    return fallback;
}


struct ScopeExit {
    void (*fn)() = nullptr;
    ~ScopeExit() { if (fn) fn(); }
};

static inline std::string ltrim_copy(std::string s) {
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
    s.erase(0, i);
    return s;
}

static inline std::string rtrim_copy(std::string s) {
    while (!s.empty()) {
        const char c = s.back();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') s.pop_back();
        else break;
    }
    return s;
}

static inline std::string trim_copy(std::string s) {
    return rtrim_copy(ltrim_copy(std::move(s)));
}

static inline std::string upper_copy(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return s;
}

static inline std::string unquote_copy(std::string s) {
    s = trim_copy(std::move(s));
    if (s.size() >= 2) {
        const char a = s.front();
        const char b = s.back();
        if ((a == '"' && b == '"') || (a == '\'' && b == '\'')) {
            s = s.substr(1, s.size() - 2);
        }
    }
    return trim_copy(std::move(s));
}

static inline std::string strip_at_prefix(std::string s) {
    s = trim_copy(std::move(s));
    if (!s.empty() && s.front() == '@') {
        s.erase(0, 1);
        s = trim_copy(std::move(s));
        s = unquote_copy(std::move(s));
    }
    return s;
}

static inline bool looks_like_comment_or_blank(const std::string& line) {
    return dottalk::lexing::is_comment_or_blank(line);
}


static std::vector<std::string> split_dotscript_words(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    bool in_single = false;
    bool in_double = false;
    char prev = '\0';

    for (char c : text) {
        if (c == '\'' && !in_double && prev != '\\') {
            in_single = !in_single;
            prev = c;
            continue;
        }
        if (c == '"' && !in_single && prev != '\\') {
            in_double = !in_double;
            prev = c;
            continue;
        }

        const bool space = (c == ' ' || c == '\t' || c == '\r' || c == '\n');
        if (space && !in_single && !in_double) {
            if (!cur.empty()) {
                out.push_back(cur);
                cur.clear();
            }
        } else {
            cur.push_back(c);
        }
        prev = c;
    }

    if (!cur.empty()) out.push_back(cur);
    return out;
}

static std::string join_dotscript_words(const std::vector<std::string>& words, size_t first, size_t last_exclusive) {
    std::string out;
    for (size_t i = first; i < last_exclusive && i < words.size(); ++i) {
        if (!out.empty()) out += " ";
        out += words[i];
    }
    return out;
}

static std::string strip_dotscript_at_prefix(std::string s) {
    if (!s.empty() && s.front() == '@') s.erase(s.begin());
    return s;
}

static std::string unquote_dotscript_token(std::string s) {
    if (s.size() >= 2) {
        const char a = s.front();
        const char b = s.back();
        if ((a == '"' && b == '"') || (a == '\'' && b == '\'')) {
            return s.substr(1, s.size() - 2);
        }
    }
    return s;
}

static bool extract_dotscript_output_clause(
    std::string& file_spec,
    std::string& transcript_spec,
    bool& transcript_append,
    std::string* error_out
) {
    transcript_spec.clear();
    transcript_append = false;

    std::vector<std::string> words = split_dotscript_words(file_spec);
    if (words.size() < 3) return true;

    auto upper_word = [](std::string s) {
        for (char& c : s) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        return s;
    };

    size_t out_pos = static_cast<size_t>(-1);
    size_t transcript_pos = static_cast<size_t>(-1);

    const std::string last = upper_word(words.back());
    if (last == "APPEND") {
        if (words.size() < 4) {
            if (error_out) *error_out = "APPEND requires OUT <file> APPEND";
            return false;
        }
        const std::string maybe_out = upper_word(words[words.size() - 3]);
        if (maybe_out == "OUT" || maybe_out == "OUTPUT") {
            out_pos = words.size() - 3;
            transcript_pos = words.size() - 2;
            transcript_append = true;
        }
    } else {
        const std::string maybe_out = upper_word(words[words.size() - 2]);
        if (maybe_out == "OUT" || maybe_out == "OUTPUT") {
            out_pos = words.size() - 2;
            transcript_pos = words.size() - 1;
            transcript_append = false;
        }
    }

    if (out_pos == static_cast<size_t>(-1)) return true;
    if (out_pos == 0) {
        if (error_out) *error_out = "missing script file before OUT";
        return false;
    }

    transcript_spec = unquote_dotscript_token(words[transcript_pos]);
    if (transcript_spec.empty()) {
        if (error_out) *error_out = "missing transcript file after OUT";
        return false;
    }

    file_spec = strip_dotscript_at_prefix(unquote_dotscript_token(join_dotscript_words(words, 0, out_pos)));
    return true;
}

// AIF-145 script side (owner rulings S-1..S-3, 2026-12-09). A miss names
// EVERY place the ladder looked, so "script not found" says why; a bare name
// that exists in more than one rung runs the first and says what it shadowed.
static std::optional<std::filesystem::path> resolve_existing_script_path(
    const std::string& spec,
    std::string* attempts_out
) {
    const ScriptResolution r = shell_resolve_script(spec);
    if (attempts_out) {
        attempts_out->clear();
        if (r.tried.size() == 1) {
            *attempts_out = "  File: " + r.tried.front().second.string() + "\n";
        } else {
            for (const auto& [rung, path] : r.tried)
                *attempts_out += "  Tried (" + rung + "): " + path.string() + "\n";
        }
    }
    if (!r.found) return std::nullopt;
    if (!r.shadowed.empty()) {
        std::cout << "DOTSCRIPT: '" << spec << "' exists in more than one place; running "
                  << r.chosen.string() << "\n";
        for (const auto& sh : r.shadowed)
            std::cout << "  shadowed: " << sh.string() << "\n";
        std::cout << "  (DOTSCRIPT WHICH " << spec
                  << " shows the search; a qualified path picks one.)\n";
    }
    return r.chosen;
}

// DOTSCRIPT WHICH <name>: the search a DO or DOTSCRIPT of <name> would make
// from here, rung by rung, and the file it would run. Runs nothing.
static void print_which(const std::string& spec)
{
    const ScriptResolution r = shell_resolve_script(spec);
    std::cout << "DOTSCRIPT WHICH " << spec << "  [" << r.rule
              << (shell_script_active() ? ", inside a script" : ", at the prompt") << "]\n";
    for (const auto& [rung, path] : r.tried) {
        std::error_code ec;
        const bool ex = std::filesystem::is_regular_file(path, ec);
        const bool win = r.found && path == r.chosen;
        std::string label = rung;
        if (label.size() < 16) label.append(16 - label.size(), ' ');
        std::cout << "  " << (win ? "-> " : "   ") << label
                  << (ex ? "exists   " : "missing  ") << path.string() << "\n";
    }
    if (r.found) {
        std::cout << "  Runs: " << r.chosen.string();
        if (!r.shadowed.empty())
            std::cout << "  (shadows " << r.shadowed.size() << " other)";
        std::cout << "\n";
    } else {
        std::cout << "  Not found: DO " << spec << " would report script not found.\n";
    }
}

static thread_local int g_dotscript_depth = 0;
static bool g_dotscript_trace = false;
static bool g_trace_banner_printed = false;

static void print_usage() {
    std::cout
        << "Usage:\n"
        << "  DOTSCRIPT USAGE\n"
        << "  DOTSCRIPT <file>\n"
        << "  DOTSCRIPT @<file>\n"
        << "  DOTSCRIPT <file> OUT|OUTPUT <transcript-file> [APPEND]\n"
        << "  DOTSCRIPT TRACE\n"
        << "  DOTSCRIPT TRACE ON|OFF\n"
        << "  DOTSCRIPT TRACE <file>\n"
        << "  DOTSCRIPT TRACE @<file>\n"
        << "  DOTSCRIPT TRACE ON|OFF <file>\n"
        << "  DOTSCRIPT TRACE ON|OFF @<file>\n"
        << "  DOTSCRIPT WHICH <file>\n"
        << "Notes:\n"
        << "  - Bare names: the calling script's folder (inside a script), then SET PATH\n"
        << "    SCRIPTS, then the default DATA/scripts. The first existing file wins; when\n"
        << "    a name exists in more than one, DO names what it shadowed.\n"
        << "  - Missing extension means .dts. Qualified relative paths use DATA, at the\n"
        << "    prompt and inside a script alike. Never the working directory or tests/.\n"
        << "  - WHICH shows the search and the file that would run; it runs nothing.\n"
        << "  - Absolute paths are exact.\n"
        << "  - Lines beginning with *, //, &&, or ; after trimming are skipped.\n"
        << "  - DOTSCRIPT executes commands; side effects depend on script contents.\n"
        << "  - OUT/OUTPUT tees full command output to a transcript file.\n"
        << "  - At most " << dottalk::dotscript::kDotScriptMaxScriptDepth
        << " scripts may be active at once, the outermost included.\n";
}


static bool is_dotscript_usage_request(const std::string& raw)
{
    const std::string t = upper_copy(trim_copy(raw));
    return t == "USAGE" || t == "HELP" || t == "?";
}

static void maybe_print_trace_banner() {
    if (g_trace_banner_printed) return;
    g_trace_banner_printed = true;

    std::cout
        << "DOTSCRIPT TRACE: resolver search order:\n"
        << "  1) <typed>\n"
        << "  2) <typed>.dts (if no extension)\n"
        << "  3) scripts/<typed>(.dts) (if no parent path)\n"
        << "  4) tests/<typed>(.dts)   (if no parent path)\n";
}

} // namespace

// OI-050: true while a DOTSCRIPT is running on this thread. A command that would
// ask a human (USER LOGIN's no-echo password prompt) consults it: stdin can still
// be the operator's console inside a script, and a script line has nobody to answer.
bool dotscript_active() { return g_dotscript_depth > 0; }

// @dottalk.contract DOTSCRIPT TRANSCRIPT v1
// command: DOTSCRIPT
// source: cmd_dotscript.cpp
// contract_update: MDO-377G v1.1
// purpose: DOTSCRIPT executes .dts command scripts and may tee full runtime output to a transcript.
// @dottalk.usage v1
// owner: DOT|DOTSCRIPT
// command: DOTSCRIPT
// category: transcript
// status: supplemental
// usage: DOTSCRIPT <file>
// usage: DOTSCRIPT @<file>
// usage: DOTSCRIPT <file> OUT <transcript-file>
// usage: DOTSCRIPT <file> OUTPUT <transcript-file>
// usage: DOTSCRIPT TRACE <file>
// usage: DOTSCRIPT TRACE <file> OUT <transcript-file>
// usage: DOTSCRIPT <file> OUT <transcript-file> APPEND
// behavior: OUT/OUTPUT captures full command output -- std::cout, routed command messages (cli::cmdout) and std::cerr -- through the OutputRouter capture, while preserving console visibility.
// behavior: OUT is a router TAP, so it nests inside REGRESSION ... LOG and SET ALTERNATE without displacing either.
// behavior: APPEND appends to an existing transcript; default OUT/OUTPUT truncates/rewrites the transcript.
// behavior: transcript capture does not make script commands safe; side effects still depend on script contents.
// boundary: transcript capture itself does not mutate DBF/CDX/LMDB, MAN*/MANSTAR, reader pointers, HELP, or CMDHELPCHK.
// note: TEST is intentionally not refactored in this patch; TEST may become a later consumer of shell_transcript.
// provenance: MDO-377G v1.1 shell transcript service source patch with usage-contract update.
// @dottalk.contract.end

void cmd_DOTSCRIPT(DbArea& area, std::istringstream& args)
{
    std::string rest;
    std::getline(args, rest);
    rest = trim_copy(std::move(rest));

    if (rest.empty() || is_dotscript_usage_request(rest)) {
        print_usage();
        return;
    }

    bool trace_for_this_run = g_dotscript_trace;
    std::string file_spec;
    std::string transcript_spec;
    bool transcript_append = false;

    {
        std::istringstream ss(rest);
        std::string t1;
        ss >> t1;

        if (t1.empty()) {
            print_usage();
            return;
        }

        const std::string t1u = upper_copy(t1);

        if (t1u == "WHICH") {
            std::string tail;
            std::getline(ss, tail);
            tail = strip_at_prefix(unquote_copy(trim_copy(std::move(tail))));
            if (tail.empty()) { print_usage(); return; }
            print_which(tail);
            return;
        }

        if (t1u == "TRACE") {
            std::string t2;
            if (!(ss >> t2) || t2.empty()) {
                std::cout << "DOTSCRIPT TRACE is " << (g_dotscript_trace ? "ON" : "OFF") << "\n";
                print_usage();
                return;
            }

            const std::string t2u = upper_copy(t2);

            if (t2u == "ON" || t2u == "OFF") {
                g_dotscript_trace = (t2u == "ON");
                trace_for_this_run = g_dotscript_trace;

                std::string tail;
                std::getline(ss, tail);
                tail = trim_copy(std::move(tail));
                if (tail.empty()) {
                    std::cout << "DOTSCRIPT TRACE is now " << (g_dotscript_trace ? "ON" : "OFF") << "\n";
                    return;
                }
                file_spec = tail;
            } else {
                // TRACE <file...> => run once with trace ON; global unchanged.
                trace_for_this_run = true;

                std::string tail;
                std::getline(ss, tail);
                tail = trim_copy(std::move(tail));

                std::string joined = t2;
                if (!tail.empty()) joined += " " + tail;

                file_spec = std::move(joined);
            }
        } else {
            // DOTSCRIPT <file...> or DOTSCRIPT @<file...>
            file_spec = std::move(rest);
        }
    }

    std::string transcript_error;
    if (!extract_dotscript_output_clause(file_spec, transcript_spec, transcript_append, &transcript_error)) {
        std::cout << "DOTSCRIPT: " << transcript_error << "\n";
        return;
    }
    // Keep quoting until OUT/OUTPUT has been parsed. Otherwise an exact
    // filename containing " OUT " can be mistaken for a transcript clause.
    file_spec = strip_at_prefix(unquote_copy(std::move(file_spec)));

    if (file_spec.empty()) {
        print_usage();
        return;
    }

    // AIF-218 M4: script depth under a named cap, checked before anything is
    // opened (C5). Until 2026-12-29 this refused at 2: main + 1 subscript.
    // Function frames are counted apart, under kDotScriptMaxCallDepth. The
    // leading words stay: LabTalk matches "DOTSCRIPT: nesting limit reached".
    if (static_cast<std::size_t>(g_dotscript_depth) >= dottalk::dotscript::kDotScriptMaxScriptDepth) {
        std::cout << "DOTSCRIPT: nesting limit reached (max "
                  << dottalk::dotscript::kDotScriptMaxScriptDepth << " active scripts).\n";
        return;
    }

    if (trace_for_this_run) {
        maybe_print_trace_banner();
    }

    std::string attempts;
    const auto resolved = resolve_existing_script_path(file_spec, &attempts);
    if (!resolved) {
        std::cout << "DOTSCRIPT: script not found.\n" << attempts;
        return;
    }

    std::optional<shell_transcript::ScopedShellTranscript> transcript_guard;
    if (!transcript_spec.empty()) {
        std::string transcript_open_error;
        transcript_guard.emplace(
            std::filesystem::path(transcript_spec),
            transcript_append,
            true,
            true,   // stderr too: OUT is documented as the full transcript
            &transcript_open_error
        );
        if (!transcript_guard->ok()) {
            std::cout << "DOTSCRIPT: transcript open failed: " << transcript_open_error << "\n";
            return;
        }
        std::cout << "DOTSCRIPT OUT: " << transcript_spec
                  << (transcript_append ? " (append)" : " (write)") << "\n";
    }

    if (trace_for_this_run) {
        std::cout << "DOTSCRIPT TRACE: resolved: " << resolved->string() << "\n";
    }

    const bool as_subscript = shell_script_active();

    std::string push_err;
    if (!shell_script_push(*resolved, as_subscript, &push_err)) {
        std::cout << "DOTSCRIPT: " << push_err << ": " << resolved->string() << "\n";
        return;
    }

    ScopeExit pop_guard{[] { shell_script_pop(); }};
    ++g_dotscript_depth;
    ++sqlsel::script_depth;
    const bool caller_transaction = sqlsel::transaction_active();
    ScopeExit depth_guard{[] { --g_dotscript_depth; --sqlsel::script_depth; }};

    std::ifstream in(*resolved, std::ios::binary);
    if (!in) {
        std::cout << "DOTSCRIPT: unable to open '" << resolved->string() << "'\n";
        return;
    }
    std::cout << "DOTSCRIPT: running " << resolved->string() << "\n";
    dottalk::blocks::Scope open_blocks(resolved->string());   // AIF-219 E15
    bool stopped_early = false;

    std::string line;
    size_t lineno = 0;      // physical lines consumed so far
    int consumed = 0;
    dottalk::dotscript::FunctionReader functions(dottalk::dotscript::ReaderKind::Capture, resolved->string());
    dottalk::blocks::NestCounter nest;   // AIF-218 M4

    // Read logical commands: read_script_command joins ';'-continued lines the
    // same way the interactive shell does, so multi-line CREATE (and any other
    // continued command) behaves identically under DOTSCRIPT. cmd_start is the
    // first physical line of the command, for accurate trace/error reporting.
    while (read_script_command(in, line, consumed)) {
        const size_t cmd_start = lineno + 1;
        lineno += static_cast<size_t>(consumed > 0 ? consumed : 1);
        functions.at_line(cmd_start);

        const std::string trimmed = trim_copy(line);
        if (looks_like_comment_or_blank(trimmed)) continue;
        open_blocks.at_line(cmd_start);

        if (trace_for_this_run) {
            std::cout << resolved->string() << ":" << cmd_start << "> " << trimmed << "\n";
        }

        // ------------------------------------------------------------------
        // BODY BUFFERING. SCAN / LOOP / WHILE / UNTIL are LINE-CAPTURING: the
        // opening verb sets a flag and the READER diverts every following line
        // into a buffer until the closing verb executes it. The capture is the
        // reader's job, not the command's, and until 2026-09-01 this reader did
        // not do it -- so a SCAN body executed ONCE, immediately, as ordinary
        // commands, and ENDSCAN then iterated an empty buffer.
        //
        // MEASURED before the fix, same binary, same session
        // (dotscript_control_flow_probe.dts):
        //
        //   under DOTSCRIPT : ENDSCAN: 4 match(es), 4 iteration(s) over 0 line(s)
        //   interactive     : ENDSCAN: 4 match(es), 4 iteration(s) over 1 line(s)
        //
        // `over 0 line(s)` is the defect in one number.
        //
        // IF IS NOT AFFECTED AND NEVER WAS, which is what named the boundary:
        // IF's capture lives INSIDE shell_execute_line, so it already reached
        // this reader. The broken set is exactly the constructs whose capture
        // sits in the reader ABOVE that call -- shell.cpp:695 for the shell,
        // this block for DOTSCRIPT.
        //
        // THIS CALLS THE NAMESPACED GATE AND THE INTERACTIVE SHELL DOES NOT,
        // and that asymmetry is deliberate rather than an oversight. shell.cpp
        // includes this same header at line 89 and then defines its OWN static
        // handle_buffers_if_active at 398, which shadows it. The two differ:
        // the static has no WHILE branch, because the interactive shell routes
        // WHILE through loop_capture_state() at 729/659 instead. Removing the
        // shadow would hand the shell TWO WHILE handlers to fix a DOTSCRIPT
        // gap, so the shadow is left standing and named here. Reconciling the
        // two readers onto one gate is a separate change with its own proof.
        std::string cmdToken;
        { std::istringstream tok(trimmed); tok >> cmdToken; }
        const std::string U = dottalk::lexicon::normalize_token(cmdToken);

        if (functions.take(trimmed)) continue;   // AIF-218: body of a FUNCTION

        if (xbase::XBaseEngine* eng = shell_engine()) {
            if (dottalk::handle_buffers_if_active(*eng, U, trimmed, trimmed, &nest)) {
                // Buffered, not executed. STOP_ON_ERROR is deliberately NOT
                // consulted here: nothing ran, so there is nothing to have
                // failed. The body's errors surface when the closing verb
                // executes the buffer -- see the note on granularity below.
                continue;
            }
        }

        DbArea& cur = current_shell_area_or(area);
        const auto err_gen0 = xbase::error::error_generation();
        if (!shell_execute_line(cur, trimmed)) {
            std::cout << "DOTSCRIPT: " << resolved->string() << ":" << cmd_start
                      << ": Unknown command: " << trimmed << "\n";
        }

        // stop_on_error[severity]: abort the run if this line recorded a new
        // error at or above the configured threshold.
        //
        // GRANULARITY, STATED RATHER THAN LEFT TO BE DISCOVERED: this check is
        // PER LOGICAL LINE OF THE SCRIPT. A buffered body is not a line of the
        // script -- it is executed inside the closing verb's single dispatch --
        // so a SCAN whose body errors on iteration 2 of 4 does not stop here
        // until ENDSCAN has returned, by which point the remaining iterations
        // have run. Whether that is a defect or the correct semantics for a
        // set-oriented verb is an open question and NOT settled by this commit.
        // What is settled is that it should be findable in the source rather
        // than by surprise.
        if (xbase::error::errorstop_tripped(err_gen0)) {
            std::cout << "DOTSCRIPT: " << resolved->string() << ":" << cmd_start
                      << ": stopped (STOP_ON_ERROR "
                      << xbase::error::errorstop_level_name(xbase::error::get_errorstop())
                      << ")\n";
            // A transaction that was open before this script is the caller's to end.
            if (!caller_transaction) sqlsel::abandon_script_transaction();
            stopped_early = true;
            break;
        }
    }
    functions.finish();

    // AIF-219 E15: a block this script opened and never closed. The block
    // state is left as it was. With STOP_ON_ERROR on, the same stop as above.
    size_t open_line = 0;
    if (!stopped_early && open_blocks.report_open(&open_line)) {
        std::cout << "DOTSCRIPT: " << resolved->string() << ":" << open_line
                  << ": stopped (STOP_ON_ERROR "
                  << xbase::error::errorstop_level_name(xbase::error::get_errorstop())
                  << ")\n";
        if (!caller_transaction) sqlsel::abandon_script_transaction();
    }
}
