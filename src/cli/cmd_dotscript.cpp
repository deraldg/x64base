// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/commands/cmd_dotscript.cpp
// DO and DOTSCRIPT runner with TRACE banner, deterministic paths, @file and nested subscripts.
// AIF-220: DO and RUN prefer .prg and fall back to .dts; DOTSCRIPT runs .dts only.
// DO and RUN stay shortcuts for DOTSCRIPT. The typed word is kept before expansion.
// Both extensions run as DotScript. This is not a FoxPro interpreter.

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
//   Run a DotTalk++ .dts script file, resolving bare names through SCRIPTS,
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
//   DOTSCRIPT myscript.dts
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
//   AIF-220 (owner ruling 2026-12-30): DOTSCRIPT is .dts only. A bare name
//   never resolves to .prg, and an explicit DOTSCRIPT <file>.prg (also under
//   WHICH and TRACE) is refused with DOTSCRIPT_PRG_REFUSED, which points to DO.
//   RUN remains a shortcut for DOTSCRIPT, and uses the DO lookup: .prg first,
//   then .dts. OS commands stay on ! (BANG).
//   AIF-224: a .prg whose first line is DOT <version> is a Dot program. Builds of
//   the DEVELOPMENT product run it; every other build refuses it with
//   DOT_NOT_AVAILABLE. Every other .prg runs as DotScript, as before.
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

// @dottalk.usage v1
// owner: DOT|DOTSCRIPT
// command: DO
// category: script
// status: supported
// noargs: usage
// effect: execute
// mutates: delegates script commands session
// usage-access: DO USAGE
// summary:
//   Run a DotTalk++ program (.prg) or script (.dts), preferring .prg,
//   with the same runner and subcommands as DOTSCRIPT
//
// usage:
//   DO USAGE
//   DO <file>
//   DO @<file>
//   DO <file> OUT|OUTPUT <transcript-file> [APPEND]
//   DO <file> WITH <value>[, <value>...] [OUT <transcript-file>]
//   DO TRACE
//   DO TRACE ON
//   DO TRACE OFF
//   DO TRACE <file>
//   DO TRACE @<file>
//   DO TRACE ON <file>
//   DO TRACE OFF <file>
//   DO TRACE ON @<file>
//   DO TRACE OFF @<file>
//   DO WHICH <file>
//
// examples:
//   DO myprog
//   DO myprog.prg
//   DO TRACE myprog
//   DO myprog OUT run.txt
//   DO WHICH myprog
//   DO "my pay.prg" WITH 2026, $dept
//
// notes:
//   WITH (AIF-224) hands values to a Dot program, which names them on its
//   PARAMETERS line. WITH outside quotes ends the file name. A file that is
//   DotScript cannot receive values and is refused with DOT_CROSSING. Numbers,
//   text, logicals, NIL and arrays cross; an array is copied.
//   AIF-220 (owner ruling 2026-12-30): .prg names a program, like FoxPro; .dts
//   remains the script extension. DO runs both as DotScript. This is not a
//   FoxPro interpreter.
//   A bare name is looked for in the calling script's folder (inside a script),
//   then the SET PATH SCRIPTS slot, then the default DATA/scripts, then any
//   configured per-user script folders. At each place DO tries NAME.prg, then
//   NAME.dts; the first file found wins. An absolute path, a qualified path
//   and a ./ or ../ path inside a script use the same place as DOTSCRIPT does,
//   and try .prg then .dts there when no extension is typed.
//   When a bare name falls back to .dts, DO prints DO_FALLBACK_TO_DTS.
//   A typed extension is exact: DO myprog.prg and DO myscript.dts run that
//   file. An explicit .dts prints no fallback notice.
//   Other existing files in the same place or in later places are reported as
//   shadowed. Never the process working directory, never tests/.
//   DO WHICH <file> prints DO's search rung by rung and executes nothing.
//   TRACE, OUT/OUTPUT and @file are the DOTSCRIPT runner's.
//   Existing DO...ENDDO block handling inside captured shell blocks is unchanged.
//
// related:
//   DOTSCRIPT
//   TEST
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
#include "dot_program_header.hpp"   // AIF-224
#if DOTTALK_COMPONENT_DOT
#include "cli/expr/fn_error.hpp"
#include "dot/dot_program.hpp"
#include "dot/dot_transaction.hpp"
#endif
#include "cli/command_output.hpp"   // AIF-220
#include <unordered_map>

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


// AIF-220: DO and RUN prefer .prg. The shared resolver stays generic: a missing
// extension means .dts, and an explicit extension is exact. Ask it once for
// .prg and once for .dts, then visit each place .prg first, then .dts.
static ScriptResolution resolve_script_for_verb(const std::string& spec, bool prg_first)
{
    namespace fs = std::filesystem;
    if (!prg_first || fs::path(spec).has_extension())
        return shell_resolve_script(spec);

    const ScriptResolution prg = shell_resolve_script(spec + ".prg");
    const ScriptResolution dts = shell_resolve_script(spec + ".dts");
    ScriptResolution r;
    r.rule = dts.rule;
    const std::size_t n = std::min(prg.tried.size(), dts.tried.size());
    auto exists_file = [](const fs::path& c) {
        std::error_code ec;
        return fs::is_regular_file(c, ec);
    };
    for (std::size_t i = 0; i < n; ++i) {
        const std::pair<std::string, fs::path> sides[] = {prg.tried[i], dts.tried[i]};
        for (const auto& side : sides) {
            r.tried.push_back(side);
            if (!exists_file(side.second)) continue;
            if (!r.found) { r.chosen = side.second; r.found = true; }
            else r.shadowed.push_back(side.second);
        }
    }
    if (!r.found && !r.tried.empty()) r.chosen = r.tried.front().second;
    return r;
}

static bool prg_first_verb(const std::string& verb) {
    return verb == "DO" || verb == "RUN";
}

// AIF-145 script side (owner rulings S-1..S-3, 2026-12-09). A miss names
// EVERY place the ladder looked, so "script not found" says why; a bare name
// that exists in more than one rung runs the first and says what it shadowed.
static bool is_prg_name(const std::string& spec) {
    return upper_copy(std::filesystem::path(spec).extension().string()) == ".PRG";
}

// DOTSCRIPT is .dts only (AIF-220). Checked before opening anything.
static bool refuse_dotscript_prg(const std::string& spec, const std::string& verb) {
    if (prg_first_verb(verb) || !is_prg_name(spec)) return false;
    cli::cmdout::emit_error(dottalk::helpdata::MessageId::DotscriptPrgRefused,
                            xbase::error::e_cli_parse_error(), {{"file", spec}});
    return true;
}

static std::optional<std::filesystem::path> resolve_existing_script_path(
    const std::string& spec,
    std::string* attempts_out,
    const std::string& verb
) {
    const bool do_command = prg_first_verb(verb);
    const ScriptResolution r = resolve_script_for_verb(spec, do_command);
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
        std::cout << verb << ": '" << spec
                  << "' exists in more than one place; running "
                  << r.chosen.string() << "\n";
        for (const auto& sh : r.shadowed)
            std::cout << "  shadowed: " << sh.string() << "\n";
        std::cout << "  (" << verb << " WHICH " << spec
                  << " shows the search; a qualified path picks one.)\n";
    }
    return r.chosen;
}

// DO WHICH <name> / DOTSCRIPT WHICH <name>: the search each would make
// from here, rung by rung, and the file it would run. Runs nothing.
static void print_which(const std::string& spec, const std::string& verb)
{
    const bool do_command = prg_first_verb(verb);
    if (refuse_dotscript_prg(spec, verb)) return;
    const ScriptResolution r = resolve_script_for_verb(spec, do_command);
    std::cout << verb << " WHICH " << spec << "  [" << r.rule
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
        std::cout << "  Not found: " << verb + " " << spec
                  << " would report script not found.\n";
    }
}

static thread_local int g_dotscript_depth = 0;
static bool g_dotscript_trace = false;
static bool g_trace_banner_printed = false;
static bool g_do_trace_banner_printed = false;

// Cuts ` WITH <values>` off the file name of a DO (AIF-224). An OUT clause after the
// values goes back to the file name, where it is read.
static bool cut_with_clause(std::string& file_spec, std::string& values)
{
    // Where `word` starts outside quotes, from `from` on.
    const auto find_word = [&](const std::string& s, const char* word, std::size_t from) {
        const std::string upper = upper_copy(s), want = word;
        const auto blank = [&](std::size_t i) { return i >= s.size() || s[i] == ' ' || s[i] == '\t'; };
        char quote = 0;
        for (std::size_t i = from; i < s.size(); ++i) {
            if (quote) { if (s[i] == quote) quote = 0; continue; }
            if (s[i] == '"' || s[i] == '\'') { quote = s[i]; continue; }
            if (i > 0 && blank(i - 1) && blank(i + want.size()) && upper.compare(i, want.size(), want) == 0) return i;
        }
        return std::string::npos;
    };
    const std::size_t with = find_word(file_spec, "WITH", 0);
    if (with == std::string::npos) return false;
    std::size_t out = find_word(file_spec, "OUT", with);
    if (out == std::string::npos) out = find_word(file_spec, "OUTPUT", with);
    const std::string clause = out == std::string::npos ? std::string() : " " + file_spec.substr(out);
    values = trim_copy(file_spec.substr(with + 4, out == std::string::npos ? out : out - with - 4));
    file_spec = trim_copy(file_spec.substr(0, with)) + clause;
    return true;
}

static void print_usage(const std::string& verb = "DOTSCRIPT") {
    const bool do_command = prg_first_verb(verb);
    const std::string c = verb;
    std::cout << "Usage:\n";
    for (const char* form : {
             " USAGE", " <file>", " @<file>",
             " <file> OUT|OUTPUT <transcript-file> [APPEND]",
             " TRACE", " TRACE ON|OFF", " TRACE <file>", " TRACE @<file>",
             " TRACE ON|OFF <file>", " TRACE ON|OFF @<file>", " WHICH <file>"})
        std::cout << "  " << c << form << "\n";
    if (do_command) std::cout << "  " << c << " <file> WITH <value>[, <value>...]\n";
    std::cout
        << "Notes:\n"
        << "  - Bare names: the calling script's folder (inside a script), then SET PATH\n"
        << "    SCRIPTS, then the default DATA/scripts, then any configured per-user\n"
        << "    script folders. The first existing file wins; when\n"
        << "    a name exists in more than one, " << c << " names what it shadowed.\n";
    if (do_command) {
        std::cout
            << "  - " << c << " tries NAME.prg, then NAME.dts, at each place. A fallback to .dts\n"
            << "    prints a notice. A typed extension is exact.\n"
            << "  - A .prg program runs as DotScript. This is not a FoxPro interpreter.\n"
            << "  - DO and RUN are shortcuts for DOTSCRIPT and use this .prg-first search.\n"
            << "    OS commands stay on ! (BANG).\n"
            << "  - Qualified relative paths use DATA, at the\n"
            << "    prompt and inside a script alike. Never the working directory or tests/.\n";
    } else {
        std::cout
            << "  - Missing extension means .dts. Qualified relative paths use DATA, at the\n"
            << "    prompt and inside a script alike. Never the working directory or tests/.\n"
            << "  - DOTSCRIPT runs .dts scripts only. Use DO to run a .prg program; a .prg\n"
            << "    runs as DotScript. This is not a FoxPro interpreter.\n";
    }
    std::cout
        << "  - WHICH shows the search and the file that would run; it runs nothing.\n"
        << "  - Absolute paths are exact.\n"
        << "  - Lines beginning with *, //, &&, or ; after trimming are skipped.\n"
        << "  - " << c << " executes commands; side effects depend on script contents.\n"
        << "  - OUT/OUTPUT tees full command output to a transcript file.\n"
        << "  - At most " << dottalk::dotscript::kDotScriptMaxScriptDepth
        << " scripts may be active at once, the outermost included.\n";
}


static bool is_dotscript_usage_request(const std::string& raw)
{
    const std::string t = upper_copy(trim_copy(raw));
    return t == "USAGE" || t == "HELP" || t == "?";
}

static bool g_run_trace_banner_printed = false;

static void maybe_print_trace_banner(const std::string& verb) {
    const bool do_command = prg_first_verb(verb);
    bool& printed = verb == "RUN" ? g_run_trace_banner_printed
                  : do_command ? g_do_trace_banner_printed : g_trace_banner_printed;
    if (printed) return;
    printed = true;
    const char* ext = do_command ? "<name>.prg, then <name>.dts" : "<name>.dts";

    std::cout
        << verb << " TRACE: resolver search order:\n"
        << "  1) calling script's folder (inside a script): " << ext << "\n"
        << "  2) SET PATH SCRIPTS: " << ext << "\n"
        << "  3) DATA/scripts: " << ext << "\n"
        << "  4) user scripts, public scripts, default user scripts (only if configured): " << ext << "\n"
        << "  absolute: that path; qualified relative: DATA; ./ and ../ inside a script: that script's folder\n"
        << "  a typed extension is exact; never the working directory, never tests/\n";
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

// DO and RUN say so when a name without an ending fell back to .dts (AIF-220).
// Informational only; it does not change ERROR_STATUS.
static void print_fallback_notice(const std::string& spec, const std::filesystem::path& resolved, const std::string& verb)
{
    if (!prg_first_verb(verb) || std::filesystem::path(spec).has_extension() ||
        upper_copy(resolved.extension().string()) != ".DTS") return;
    std::string notice = cli::cmdout::message_text(
        dottalk::helpdata::MessageId::DoFallbackToDts, {{"name", spec}, {"path", resolved.string()}});
    if (verb == "RUN" && notice.rfind("DO", 0) == 0) notice.replace(0, 2, "RUN");
    std::cout << notice << "\n";
}

// One running script or Dot program, after shell_script_push.
struct RunningScript {
    RunningScript() { ++g_dotscript_depth; ++sqlsel::script_depth; }
    ~RunningScript() { --g_dotscript_depth; --sqlsel::script_depth; shell_script_pop(); }
    RunningScript(const RunningScript&) = delete;
    RunningScript& operator=(const RunningScript&) = delete;
};

static void run_script_lines(DbArea& area, const std::filesystem::path& script, bool trace_for_this_run);

static void run_script_command(DbArea& area, std::istringstream& args, const std::string& verb)
{
    std::string rest;
    std::getline(args, rest);
    rest = trim_copy(std::move(rest));

    if (rest.empty() || is_dotscript_usage_request(rest)) {
        print_usage(verb);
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
            print_usage(verb);
            return;
        }

        const std::string t1u = upper_copy(t1);

        if (t1u == "WHICH") {
            std::string tail;
            std::getline(ss, tail);
            tail = strip_at_prefix(unquote_copy(trim_copy(std::move(tail))));
            if (tail.empty()) { print_usage(verb); return; }
            print_which(tail, verb);
            return;
        }

        if (t1u == "TRACE") {
            std::string t2;
            if (!(ss >> t2) || t2.empty()) {
                std::cout << "DOTSCRIPT TRACE is " << (g_dotscript_trace ? "ON" : "OFF") << "\n";
                print_usage(verb);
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

    std::string with_text;
    const bool with = prg_first_verb(verb) && cut_with_clause(file_spec, with_text);

    std::string transcript_error;
    if (!extract_dotscript_output_clause(file_spec, transcript_spec, transcript_append, &transcript_error)) {
        std::cout << "DOTSCRIPT: " << transcript_error << "\n";
        return;
    }
    // Keep quoting until OUT/OUTPUT has been parsed. Otherwise an exact
    // filename containing " OUT " can be mistaken for a transcript clause.
    file_spec = strip_at_prefix(unquote_copy(std::move(file_spec)));

    if (file_spec.empty()) {
        print_usage(verb);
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

    if (refuse_dotscript_prg(file_spec, verb)) return;

    if (trace_for_this_run) {
        maybe_print_trace_banner(verb);
    }

    std::string attempts;
    const auto resolved = resolve_existing_script_path(file_spec, &attempts, verb);
    if (!resolved) {
        std::cout << "DOTSCRIPT: script not found.\n" << attempts;
        return;
    }

    // AIF-224: a Dot program is never run as DotScript, and a .dts of the same
    // name never runs in its place.
    const bool dot_program = dottalk::dotprogram::is_dot_program(*resolved);
    if (dot_program && !DOTTALK_COMPONENT_DOT) {
        cli::cmdout::emit_error(dottalk::helpdata::MessageId::DotNotAvailable,
                                xbase::error::e_not_implemented(), {{"file", resolved->string()}});
        return;
    }

    if (with && !dot_program) {
        cli::cmdout::emit_error(dottalk::helpdata::MessageId::DotCrossing,
                                xbase::error::e_invalid_argument(), {{"what", "WITH " + with_text}});
        return;
    }
    std::vector<dottalk::array::Value> values;
    if (with && !dottalk::dotscript::with_values(area, with_text, values)) return;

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

    print_fallback_notice(file_spec, *resolved, verb);

    if (trace_for_this_run) {
        std::cout << "DOTSCRIPT TRACE: resolved: " << resolved->string() << "\n";
    }

    const bool as_subscript = shell_script_active();

    std::string push_err;
    if (!shell_script_push(*resolved, as_subscript, &push_err)) {
        std::cout << "DOTSCRIPT: " << push_err << ": " << resolved->string() << "\n";
        return;
    }
    const RunningScript running;

#if DOTTALK_COMPONENT_DOT
    if (dot_program) {
        dottalk::dot::run_file(*resolved, values);
        return;
    }
#endif
    run_script_lines(area, *resolved, trace_for_this_run);
}

#if DOTTALK_COMPONENT_DOT
std::filesystem::path dottalk::dot::find_required(const std::string& spec, const std::filesystem::path& from)
{
    const bool pushed = shell_script_push(from, true, nullptr);   // no: `from` is the program that runs
    const auto resolved = resolve_existing_script_path(spec, nullptr, "DO");
    if (pushed) shell_script_pop();
    return resolved.value_or(std::filesystem::path());
}

// DO in a Dot program (rules DL91 to DL98). What goes wrong is an error in Dot.
void dottalk::dot::run_do(const std::string& spec, bool with, std::vector<Value> values)
{
    using dottalk::helpdata::MessageId;
    if (static_cast<std::size_t>(g_dotscript_depth) >= dottalk::dotscript::kDotScriptMaxScriptDepth)
        raise(MessageId::DotFileLimit, {{"file", spec}, {"limit", std::to_string(dottalk::dotscript::kDotScriptMaxScriptDepth)}});
    const auto resolved = resolve_existing_script_path(spec, nullptr, "DO");
    if (!resolved) raise(MessageId::DotFileMissing, {{"file", spec}});
    const bool dot_program = dottalk::dotprogram::is_dot_program(*resolved);
    if (with && !dot_program) raise(MessageId::DotCrossing, {{"what", "WITH"}});
    // A script can COMMIT, and only ENDTRANSACTION may.
    if (!dot_program && transaction::open()) raise(MessageId::DotContext, {{"word", "DO " + spec}, {"context", message(MessageId::DotInTransaction)}});
    if (!shell_script_push(*resolved, true, nullptr)) raise(MessageId::DotFileRunning, {{"file", spec}});
    print_fallback_notice(spec, *resolved, "DO");
    const RunningScript running;
    if (dot_program) {
        run_called_file(*resolved, std::move(values));
        return;
    }

    auto* eng = shell_engine();
    const auto before = xbase::error::error_generation();
    run_script_lines(eng->area(eng->currentArea()), *resolved, g_dotscript_trace);
    const auto recorded = xbase::error::get_last_error();
    if (xbase::error::error_generation() == before || recorded.get_severity() != xbase::error::severity::error) return;
    // From here on it is Dot's error. If Dot catches it, the caller must not see it.
    xbase::error::clear_last_error();
    throw Error{dottalk::expr::error_code_text(recorded), xbase::error::to_string(recorded)};
}
#endif

static void run_script_lines(DbArea& area, const std::filesystem::path& script, bool trace_for_this_run)
{
    const std::filesystem::path* const resolved = &script;
    const bool caller_transaction = sqlsel::transaction_active();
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

void cmd_DOTSCRIPT(DbArea& area, std::istringstream& args)
{
    // AIF-220 (owner decisions 2026-12-30): DO and RUN stay shortcuts for
    // DOTSCRIPT. The typed-verb record, filled before shortcut expansion,
    // says which word was typed. DO and RUN prefer .prg and fall back to .dts.
    // DOTSCRIPT, and a direct call with no typed verb, stay .dts only.
    std::string verb = shell_typed_verb();
    if (verb != "DO" && verb != "RUN") verb = "DOTSCRIPT";

    if (verb == "DO" || verb == "RUN") {
        // DO WHILE and DO CASE keep the lookup they had before this change.
        const std::streampos pos = args.tellg();
        std::string first;
        args >> first;
        args.clear();
        // -1 means the arguments were already exhausted. Seeking to the
        // start of the stream would reread the command word itself.
        if (pos != std::istringstream::pos_type(-1)) args.seekg(pos);
        const std::string u = upper_copy(first);
        if (u == "WHILE" || u == "CASE") verb = "DOTSCRIPT";
    }
    run_script_command(area, args, verb);
}
