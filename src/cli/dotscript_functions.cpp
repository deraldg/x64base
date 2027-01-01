// @dottalk.file v1
// subsystem: cli
// layer: core
// owns: DotScript function capture, execution and the seams the readers and commands use
// project: project.x64base.runtime
// lane: AIF-218
// owner: member.derald
// status: experimental

// src/cli/dotscript_functions.cpp -- AIF-218 M2.
// Normative: docs/maintenance/DOTSCRIPT_FUNCTIONS_SPEC_V1.md.

#include "cli/dotscript_functions.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cli/cli_comment.hpp"
#include "cli/command_output.hpp"
#include "cli/command_registry.hpp"
#include "cli/dotscript_frames.hpp"
#include "cli/expr/dotscript_predicate_bridge.hpp"
#include "cli/expr/fn_custom.hpp"
#include "cli/expr/function_catalog.hpp"
#include "cli/expr/function_signature.hpp"
#include "cli/expr/rhs_eval.hpp"
#include "block_run.hpp"
#include "dotscript_lexing.hpp"
#include "set_relations.hpp"
#include "dotscript_var_name.hpp"
#include "shell_api.hpp"
#include "shell_control_utils.hpp"
#include "unclosed_blocks.hpp"   // AIF-219 E15: the open-IF list follows g_if_stack
#include "shell_shortcuts.hpp"
#include "sqlsel/mode.hpp"
#include "sqlsel_statement.hpp"
#include "xbase.hpp"
#include "xbase_error_context.hpp"

extern "C" xbase::XBaseEngine* shell_engine();

namespace dottalk::dotscript {

namespace {

using dottalk::helpdata::MessageId;
using Vars = std::unordered_map<std::string, std::string>;

std::string trim(const std::string& s) {
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string upper(const std::string& s) { return uppercase_ascii(s); }

std::string first_word(const std::string& line) {
    const std::string t = trim(line);
    std::size_t e = 0;
    while (e < t.size() && !std::isspace(static_cast<unsigned char>(t[e]))) ++e;
    return upper(t.substr(0, e));
}

std::string after_first_word(const std::string& line) {
    const std::string t = trim(line);
    std::size_t e = 0;
    while (e < t.size() && !std::isspace(static_cast<unsigned char>(t[e]))) ++e;
    return trim(t.substr(e));
}

bool ident_start(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool ident_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

bool is_ident(const std::string& s) {
    return !s.empty() && ident_start(s[0]) && std::all_of(s.begin(), s.end(), ident_char);
}

std::string site_text(const SourceSite& s) {
    const std::string file = s.file.empty() ? std::string("prompt") : s.file;
    return s.line ? file + ":" + std::to_string(s.line) : file;
}

std::string g_reported;   // last text fail() printed

// F53, F54: catalogued text, recorded at error severity.
std::string fail(MessageId id, const Vars& vars, const std::string& site,
                 xbase::error::code code = xbase::error::e_invalid_argument()) {
    std::string text = cli::cmdout::message_text(id, vars);
    if (!site.empty()) text = cli::cmdout::message_text(MessageId::FuncSite, {{"message", text}, {"site", site}});
    cli::cmdout::print_line(text);
    xbase::error::set_last_error(code);
    g_reported = text;
    return text;
}

CallStack& stack() {
    static CallStack s(session_vars());
    return s;
}

FunctionRef def_of(const dottalk::expr::UserFnEntry& e) {
    return std::static_pointer_cast<const FunctionDef>(e.definition);
}

} // namespace

std::size_t active_call_depth() { return stack().depth() + stack().outside; }

WaitingDotCalls::WaitingDotCalls(std::size_t calls) : calls_(calls) { stack().outside += calls_; }
WaitingDotCalls::~WaitingDotCalls() { stack().outside -= calls_; }

// ---- readers -----------------------------------------------------------------

struct FunctionReader::State {
    ReaderKind kind = ReaderKind::Capture;
    SourceSite site;
    int dispatch_depth = 0;
    bool open = false;        // capturing (Capture) or skipping (others)
    bool closing = false;     // ENDFUNC handed to the dispatcher
    bool discard = false;     // refused definition in a capture reader: skip its body
    std::size_t frame_depth = 0;
    std::string signature;
    SourceSite opened_at;
    std::vector<BodyLine> body;
};

namespace {

std::vector<FunctionReader::State*>& readers() {
    static std::vector<FunctionReader::State*> r;
    return r;
}
int g_dispatch_depth = 0;
std::string& shell_file() { static std::string f; return f; }

// The reader whose own line is being dispatched now, if any.
FunctionReader::State* current_reader() {
    auto& r = readers();
    if (r.empty() || r.back()->dispatch_depth + 1 != g_dispatch_depth) return nullptr;
    return r.back();
}

SourceSite here() {
    auto& r = readers();
    return r.empty() ? SourceSite{} : r.back()->site;
}

SourceSite current_site();

std::string here_text() {
    const SourceSite s = current_site();
    return s.file.empty() ? std::string() : site_text(s);
}

void close_reader_capture(FunctionReader::State& r) {
    r.open = r.closing = r.discard = false;
    r.signature.clear();
    r.body.clear();
}

} // namespace

void set_shell_script_file(const std::string& file) { shell_file() = file; }
const std::string& shell_script_file() { return shell_file(); }

FunctionReader::FunctionReader(ReaderKind kind, std::string file) : state_(new State) {
    state_->kind = kind;
    if (kind == ReaderKind::Block) state_->site = here();
    else state_->site.file = std::move(file);
    state_->dispatch_depth = g_dispatch_depth;
    state_->frame_depth = stack().depth();
    readers().push_back(state_);
}

FunctionReader::~FunctionReader() {
    auto& r = readers();
    r.erase(std::remove(r.begin(), r.end(), state_), r.end());
    delete state_;
}

void FunctionReader::at_line(std::size_t line) { state_->site.line = line; }
bool FunctionReader::capturing() const { return state_->open; }

bool FunctionReader::take(const std::string& line) {
    if (!state_->open) return false;
    if (state_->discard) {
        if (first_word(line) == "ENDFUNC") close_reader_capture(*state_);
        return true;
    }
    if (first_word(line) == "ENDFUNC") {
        state_->closing = true;   // the ENDFUNC command files it
        return false;
    }
    state_->body.push_back({trim(line), state_->site.line});
    return true;
}

void FunctionReader::finish() {
    if (!state_->open) return;
    if (state_->kind == ReaderKind::Capture && !state_->discard)
        fail(MessageId::FuncSyntax, {{"reason", "no ENDFUNC before the end of the script; definition discarded"}},
             site_text(state_->opened_at), xbase::error::e_cli_parse_error());
    close_reader_capture(*state_);
}

DispatchScope::DispatchScope(const std::string& line) {
    ++g_dispatch_depth;
    if (dottalk::expr::any_user_fn() || !stack().empty()) {
        enter_dispatch(line);
        // A RETURN in a subscript ends the frame that ran it: nothing after it runs.
        if (!stack().empty() && (stack().top().returned || stack().top().failed)) { skip_ = true; return; }
    }
    FunctionReader::State* r = current_reader();
    if (r && r->open && r->kind != ReaderKind::Capture) {
        if (first_word(line) == "ENDFUNC") close_reader_capture(*r);
        skip_ = true;
    }
}

DispatchScope::~DispatchScope() {
    // An ENDFUNC the dispatcher did not deliver must not leave capture open.
    FunctionReader::State* r = current_reader();
    if (r && r->closing) close_reader_capture(*r);
    --g_dispatch_depth;
    if (entered_) leave_dispatch();
}

// ---- definitions ---------------------------------------------------------------

namespace {

// "$a, $b" -> {A, B}. False with a reason.
bool parse_params(const std::string& list, std::vector<std::string>& out, std::string& why) {
    const std::string t = trim(list);
    if (t.empty()) return true;
    std::size_t start = 0;
    for (;;) {
        const std::size_t comma = t.find(',', start);
        const std::string item = trim(t.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
        if (item.size() < 2 || item[0] != '$') {
            why = item.empty() ? std::string("empty name in list") : "'" + item + "' must be written $name";
            return false;
        }
        const VarNameCheck check = validate_var_name(item.substr(1));
        if (!check.ok) { why = check.message; return false; }
        if (std::find(out.begin(), out.end(), check.normalized) != out.end()) {
            why = "$" + check.normalized + " is named twice";
            return false;
        }
        out.push_back(check.normalized);
        if (comma == std::string::npos) return true;
        start = comma + 1;
    }
}

// F6.
bool reserved_function_name(const std::string& n) {
    static const std::unordered_set<std::string> kOwn = {"LIST", "INFO", "USAGE", "HELP", "FUNCTION", "ENDFUNC", "RETURN", "LOCAL"};
    return kOwn.count(n) != 0 || is_hard_reserved(n) || is_expression_reserved(n);
}

// F30: wider than is_builtin_fn.
bool any_builtin(const std::string& n) {
    using namespace dottalk::expr;
    if (is_builtin_fn(n) || function_is_callable(n) || get_function_doc(n) || find_function_signature(n)) return true;
    return n == "CAST" || n == "EXTRACT";   // answered by the parser (src/cli/expr/parser.cpp)
}

// SQLSEL aggregate names (src/cli/sqlsel_quoted_names.hpp) stay reserved so a
// user function cannot shadow SUM(, COUNT(, etc. in SQLSEL for the session.
bool sql_aggregate_name(const std::string& n) {
    static const std::unordered_set<std::string> kAgg = {
        "COUNT", "SUM", "AVG", "MIN", "MAX", "STDDEV", "STDDEV_SAMP", "VAR_SAMP", "VARIANCE"};
    return kAgg.count(n) != 0;
}

// The internal capture commands. Loops themselves are allowed since M4 (FQ7).
bool is_buffer_command(const std::string& w) {
    static const std::unordered_set<std::string> kBuffers = {"SCAN_BUFFER", "LOOP_BUFFER", "WHILE_BUFFER", "UNTIL_BUFFER"};
    return kBuffers.count(w) != 0;
}

std::string command_of(const std::string& line) {
    const std::string t = trim(line);
    std::size_t e = 0;
    while (e < t.size() && !std::isspace(static_cast<unsigned char>(t[e]))) ++e;
    return upper(shell_shortcuts::resolve(t.substr(0, e)));
}

// F7: a definition is recognized when '(' follows the name.
bool looks_like_definition(const std::string& args) {
    std::size_t i = 0;
    while (i < args.size() && !std::isspace(static_cast<unsigned char>(args[i])) && args[i] != '(') ++i;
    if (i == 0) return false;
    while (i < args.size() && std::isspace(static_cast<unsigned char>(args[i]))) ++i;
    return i < args.size() && args[i] == '(';
}

void syntax(const std::string& why, const std::string& site) {
    fail(MessageId::FuncSyntax, {{"reason", why}}, site, xbase::error::e_cli_parse_error());
}

void file_definition(FunctionReader::State& r) {
    const std::string sig = r.signature;
    const std::string site = r.opened_at.file.empty() ? std::string() : site_text(r.opened_at);
    auto def = std::make_shared<FunctionDef>();
    def->defined_at = r.opened_at;
    def->body = std::move(r.body);
    close_reader_capture(r);

    const std::size_t open = sig.find('(');
    const std::size_t close = sig.find(')', open);
    const std::string raw = trim(sig.substr(0, open));
    if (!is_ident(raw)) return syntax("'" + raw + "' is not a valid function name", site);
    if (close == std::string::npos) return syntax("missing ')' in the signature", site);
    if (!trim(sig.substr(close + 1)).empty()) return syntax("unexpected text after ')'", site);
    def->name = upper(raw);
    if (reserved_function_name(def->name)) return syntax(def->name + " is a reserved word", site);
    std::string why;
    if (!parse_params(sig.substr(open + 1, close - open - 1), def->params, why)) return syntax(why, site);

    if (any_builtin(def->name)) {
        fail(MessageId::FuncRedefineBuiltin, {{"name", def->name}}, site);
        return;
    }
    if (sql_aggregate_name(def->name)) {
        return syntax(def->name + " is a reserved SQL aggregate name", site);
    }
    if (dottalk::expr::find_custom_fn(def->name)) {
        fail(MessageId::FuncNameConflict, {{"name", def->name}, {"origin", "DEFFN"}}, site);
        return;
    }
    if (auto held = dottalk::expr::find_user_fn(def->name); held && held->origin != origin_name(def->origin)) {
        fail(MessageId::FuncNameConflict, {{"name", def->name}, {"origin", held->origin}}, site);
        return;
    }

    using dottalk::blocks::BlockKind;
    int depth = 0;
    struct Open { BlockKind kind; std::size_t at; int if_depth; };
    std::vector<Open> loops;
    def->block_end.assign(def->body.size(), dottalk::blocks::kNone);
    for (std::size_t i = 0; i < def->body.size(); ++i) {
        const BodyLine& b = def->body[i];
        const std::string w = command_of(b.text);
        const std::string at = def->defined_at.file.empty() ? std::string() : site_text({def->defined_at.file, b.line});
        if (w == "FUNCTION" && looks_like_definition(after_first_word(b.text))) {
            fail(MessageId::FuncDefineContext, {{"context", "inside another function"}}, at);
            return;
        }
        if (is_buffer_command(w)) return syntax(w + " is an internal command", at);
        const std::string arg = upper(after_first_word(b.text));
        if (arg == "USAGE" || arg == "HELP" || arg == "?") continue;
        const int floor = loops.empty() ? 0 : loops.back().if_depth;
        if (const BlockKind k = dottalk::blocks::opener_of(b.text); k != BlockKind::None) {
            loops.push_back({k, i, depth});
        } else if (const BlockKind c = dottalk::blocks::closer_of(b.text); c != BlockKind::None) {
            if (loops.empty() || loops.back().kind != c)
                return syntax(w + " without " + dottalk::blocks::opener_name(c) + " in the body", at);
            if (depth != floor) return syntax("IF without ENDIF inside " + std::string(dottalk::blocks::opener_name(c)), at);
            def->block_end[loops.back().at] = i;
            loops.pop_back();
        } else if (dottalk::blocks::opener_of(w) != BlockKind::None || dottalk::blocks::closer_of(w) != BlockKind::None) {
            return syntax("write " + w + " in full inside a body", at);   // a shortcut for a block command, such as EL
        } else if (w == "IF") ++depth;
        else if ((w == "ELSE" || w == "ENDIF") && depth == floor) return syntax(w + " without IF in the body", at);
        else if (w == "ENDIF") --depth;
    }
    if (!loops.empty())
        return syntax(std::string(dottalk::blocks::opener_name(loops.back().kind)) + " without " +
                      dottalk::blocks::closer_name(loops.back().kind) + " in the body", site);
    if (depth != 0) return syntax("IF without ENDIF in the body", site);

    dottalk::expr::UserFnEntry entry;
    entry.name = def->name;
    entry.origin = origin_name(def->origin);
    entry.arity = static_cast<int>(def->params.size());
    entry.definition = std::shared_ptr<const FunctionDef>(def);
    if (!dottalk::expr::register_user_fn(std::move(entry)))
        fail(MessageId::FuncNameConflict, {{"name", def->name}, {"origin", "DEFFN"}}, site);
}

void print_row(const FunctionDef& d) {
    cli::cmdout::print_message(MessageId::FuncListRow, {
        {"name", d.name}, {"arity", std::to_string(d.params.size())}, {"lines", std::to_string(d.body.size())},
        {"origin", origin_name(d.origin)}, {"site", site_text(d.defined_at)}});
}

void list_functions() {
    const auto all = dottalk::expr::user_fns();
    if (all.empty()) { cli::cmdout::print_message(MessageId::FuncListEmpty); return; }
    cli::cmdout::print_message(MessageId::FuncListHeader, {{"count", std::to_string(all.size())}});
    for (const auto& e : all) print_row(*def_of(*e));
}

void info_function(const std::string& name) {
    const auto e = dottalk::expr::find_user_fn(name);
    if (!e) { fail(MessageId::FuncUndefined, {{"name", upper(name)}}, here_text()); return; }
    const FunctionRef d = def_of(*e);
    print_row(*d);
    std::string sig = d->name + "(";
    for (std::size_t i = 0; i < d->params.size(); ++i) sig += (i ? ", $" : "$") + d->params[i];
    sig += ")";
    cli::cmdout::print_message(MessageId::FuncInfoSignature,
        {{"signature", sig}, {"active", std::to_string(stack().active_count(d->name))}});
}

// ---- execution -------------------------------------------------------------------

using Journal = dottalk::expr::UserCallJournal;

// The statement a frame is running, while it waits for a nested call.
struct Waiting {
    std::unique_ptr<Journal> journal;
    std::string line;
    bool expanded = false;
    std::string typed_verb;   // AIF-220: first token before shortcut expansion
    xbase::DbArea* area = nullptr;
    std::uint64_t gen = 0;
    std::vector<std::unique_ptr<dottalk::blocks::Run>> loops;   // M4: loops open in this frame
};
std::vector<Waiting>& waiting() { static std::vector<Waiting> w; return w; }

Journal* g_handoff = nullptr;       // journal for the dispatch the driver makes next
bool g_stopped = false;             // STOP_ON_ERROR tripped inside this chain of calls
xbase::error::code g_stop_code = xbase::error::ok();
std::string g_command;              // command being dispatched
std::string g_refused;              // last refusal in this dispatch

SourceSite current_site() {
    if (!stack().empty()) {
        const Frame& f = stack().top();
        // A subscript run from the body has its own reader.
        auto& r = readers();
        if (r.empty() || r.back()->frame_depth < stack().depth()) {
            const auto& body = f.function->body;
            const std::size_t i = f.pc ? f.pc - 1 : 0;
            return {f.function->defined_at.file, i < body.size() ? body[i].line : f.function->defined_at.line};
        }
    }
    return here();
}

std::string site_or_empty(const SourceSite& s) { return s.file.empty() ? std::string() : site_text(s); }

bool stop_tripped(std::uint64_t gen) {
    if (g_stopped) return true;
    if (sqlsel::script_depth > 0 && xbase::error::errorstop_tripped(gen)) {
        g_stopped = true;
        g_stop_code = xbase::error::get_last_error();
    }
    return g_stopped;
}

xbase::DbArea* current_area(xbase::DbArea* fallback) {
    if (auto* eng = shell_engine()) {
        try { return &eng->area(eng->currentArea()); } catch (...) {}
    }
    return fallback;
}

// Opens a frame, or reports why not.
bool enter_frame(const dottalk::expr::UserFnEntry& entry, std::vector<Value> args, std::string& error) {
    FunctionRef def = def_of(entry);
    const SourceSite site = current_site();
    const std::size_t argc = args.size();
    const EnterStatus st = stack().enter(def, std::move(args), site, dottalk::g_if_stack.size());
    if (st == EnterStatus::ParamCount) {
        error = fail(MessageId::FuncParamCount, {{"name", def->name}, {"expected", std::to_string(def->params.size())},
                                                 {"actual", std::to_string(argc)}}, site_or_empty(site));
        return false;
    }
    if (st == EnterStatus::Depth) {
        error = fail(MessageId::FuncDepth, {{"name", def->name}, {"limit", std::to_string(kDotScriptMaxCallDepth)}},
                     site_or_empty(site));
        return false;
    }
    waiting().emplace_back();
    return true;
}

// Closes the innermost loop of a frame. An abandoned loop prints nothing.
void close_loop(Waiting& w, bool report) {
    auto run = std::move(w.loops.back());
    w.loops.pop_back();
    if (report) run->finish();
    run.reset();   // SCAN restores its cursor here
    relations_api::refresh_if_enabled();
}

// F43: every exit closes the frame and the IF levels it opened.
Frame leave_frame() {
    while (!waiting().back().loops.empty()) close_loop(waiting().back(), false);
    waiting().pop_back();
    Frame f = stack().leave();
    if (dottalk::g_if_stack.size() > f.if_depth) {
        dottalk::g_if_stack.resize(f.if_depth);
        // AIF-219 E15: a RETURN from inside an IF closes those levels here, not
        // through ENDIF, so the list of open IFs is trimmed to match. It resizes
        // to the current size, so every popped level goes, and levels the caller
        // had open stay.
        dottalk::blocks::if_closed();
    }
    return f;
}

struct JournalScope {
    Journal* saved;
    explicit JournalScope(Journal* j) : saved(dottalk::expr::armed_user_call_journal()) { dottalk::expr::arm_user_call_journal(j); }
    ~JournalScope() { dottalk::expr::arm_user_call_journal(saved); }
};

// F9: the whole line is one call of a defined user function.
bool is_call_statement(const std::string& line) {
    if (!dottalk::expr::any_user_fn()) return false;
    const std::string t = cliutil::strip_inline_comments(line);
    if (t.empty() || !ident_start(t[0]) || t.back() != ')') return false;
    std::size_t i = 1;
    while (i < t.size() && ident_char(t[i])) ++i;
    std::size_t k = i;
    while (k < t.size() && std::isspace(static_cast<unsigned char>(t[k]))) ++k;
    if (k >= t.size() || t[k] != '(' || !dottalk::expr::find_user_fn(t.substr(0, i))) return false;
    int depth = 0;
    char q = 0;
    for (; k < t.size(); ++k) {
        const char c = t[k];
        if (q) { if (c == q) q = 0; continue; }
        if (c == '"' || c == '\'') { q = c; continue; }
        if (c == '(') ++depth;
        else if (c == ')' && --depth == 0) return k + 1 == t.size();
    }
    return false;
}

// Statements that evaluate one expression once and do nothing before it.
bool resumable(const std::string& line) {
    if (dottalk::expr::user_call_in(line).empty()) return false;
    const std::string w = command_of(line);
    if (w == "FORMULA" || w == "CALC" || w == "VAR" || w == "IF" || w == "RETURN") return true;
    if (!w.empty() && w[0] == '$') {   // bare $a[i] = expr runs as VAR
        std::string rest;
        return dottalk::array::bare_indexed_assignment(line, rest);
    }
    return is_call_statement(line);
}

void deliver(Journal& j, bool ok, Value v, std::string error) {
    j.delivered = true;
    j.ok = ok;
    j.result = std::move(v);
    j.error = std::move(error);
    j.pending.reset();
}

// F35: runs frames above 'base' on the explicit stack. A nested call made by a
// resumable statement pushes a frame here instead of recursing in C++.
bool drive(std::size_t base, xbase::DbArea* fallback, Value& result, std::string& error) {
    struct Unwind {
        std::size_t base;
        ~Unwind() { while (stack().depth() > base) leave_frame(); }
    } unwind{base};
    JournalScope no_outer(nullptr);
    dottalk::expr::UserCallScope deny(false);

    // STOP_ON_ERROR: each open loop, innermost first, reports where it stopped.
    auto stop_loops = [base] {
        auto& all = waiting();
        for (std::size_t n = all.size(); n-- > base;) {
            while (!all[n].loops.empty()) {
                all[n].loops.back()->halt();
                close_loop(all[n], true);
            }
        }
    };

    for (;;) {
        Frame& f = stack().top();
        Waiting& w = waiting().back();
        const FunctionRef def = f.function;
        if (f.returned || f.failed || (!w.journal && w.loops.empty() && f.pc >= def->body.size())) {
            Frame done = leave_frame();
            if (stack().depth() == base) {
                result = std::move(done.result);
                error = std::move(done.failure);
                return !done.failed;
            }
            deliver(*waiting().back().journal, !done.failed, std::move(done.result), std::move(done.failure));
            continue;
        }

        if (!w.journal) {
            w.gen = xbase::error::error_generation();
            if (!w.loops.empty()) {
                dottalk::blocks::Run& run = *w.loops.back();
                const std::string* next = run.next();
                if (stop_tripped(w.gen)) { stop_loops(); error = "stopped"; return false; }
                if (!next) { close_loop(w, true); continue; }
                w.line = *next;
                w.area = &run.area();
            } else {
                const std::size_t at = f.pc++;
                w.line = def->body[at].text;
                w.area = current_area(fallback);
                if (!w.area) {
                    f.failed = true;
                    f.failure = def->name;
                    continue;
                }
                const std::size_t end = at < def->block_end.size() ? def->block_end[at] : dottalk::blocks::kNone;
                if (end != dottalk::blocks::kNone) {
                    f.pc = end + 1;
                    if (dottalk::shell_if_is_suppressed()) continue;
                    const auto kind = dottalk::blocks::opener_of(w.line);
                    shell_execute_line(*w.area, w.line);
                    if (stop_tripped(w.gen)) {
                        dottalk::blocks::drop_capture(kind);
                        stop_loops();
                        error = "stopped";
                        return false;
                    }
                    if (!dottalk::blocks::capturing(kind)) continue;   // refused opener: body not run
                    for (std::size_t i = at + 1; i < end; ++i) dottalk::blocks::capture_line(kind, *w.area, def->body[i].text);
                    w.line = def->body[end].text;
                }
            }
            if (dottalk::blocks::closer_of(w.line) != dottalk::blocks::BlockKind::None) {
                std::unique_ptr<dottalk::blocks::Run> run;
                {
                    dottalk::blocks::Deferral defer;
                    shell_execute_line(*w.area, w.line);
                    run = defer.take();
                }
                if (!w.loops.empty()) w.loops.back()->after();
                if (run) w.loops.push_back(std::move(run));
                if (stop_tripped(w.gen)) { stop_loops(); error = "stopped"; return false; }
                continue;
            }
            std::string expanded_line;
            {
                std::istringstream typed_in(w.line);
                typed_in >> w.typed_verb;
            }
            w.expanded = shell_preexpand_line(w.line, expanded_line);
            w.line = std::move(expanded_line);
            if (resumable(w.line)) w.journal = std::make_unique<Journal>();
        }
        Journal* j = w.journal.get();
        const std::uint64_t gen = w.gen;
        g_handoff = j;
        // AIF-220: pre-expansion already replaced a leading DO with DOTSCRIPT.
        // Keep the typed word across this dispatch. If this line was not
        // expanded here, shell_execute_line records the typed word itself.
        std::unique_ptr<ShellTypedVerbScope> typed_scope;
        if (w.expanded) typed_scope = std::make_unique<ShellTypedVerbScope>(w.typed_verb, true);
        if (w.expanded) shell_execute_expanded_line(*w.area, w.line);
        else shell_execute_line(*w.area, w.line);
        g_handoff = nullptr;

        if (stop_tripped(gen)) {
            stop_loops();
            error = "stopped";
            return false;
        }
        if (j && j->suspended) {
            j->suspended = false;
            auto callee = j->pending;
            std::vector<Value> args = std::move(j->args);
            j->args.clear();
            std::string why;
            const std::uint64_t before = xbase::error::error_generation();
            if (!enter_frame(*callee, std::move(args), why)) {
                if (stop_tripped(before)) { stop_loops(); error = why; return false; }
                deliver(*j, false, Value{}, std::move(why));
            }
            continue;
        }
        Waiting& now = waiting().back();
        now.journal.reset();
        if (!now.loops.empty()) now.loops.back()->after();
    }
}

bool run_call(const dottalk::expr::UserFnEntry& entry, std::vector<Value> args, xbase::DbArea* area,
              Value& result, std::string& error) {
    if (g_stopped) { error = "stopped"; return false; }
    const std::size_t base = stack().depth();
    const std::uint64_t gen = xbase::error::error_generation();
    bool ok = false;
    if (enter_frame(entry, std::move(args), error)) ok = drive(base, area, result, error);
    else stop_tripped(gen);
    if (g_stopped) {
        xbase::error::set_last_error(g_stop_code);   // the entry point's own stop handling runs next
        error = std::string("stopped (STOP_ON_ERROR ") + xbase::error::errorstop_level_name(xbase::error::get_errorstop()) + ")";
        return false;
    }
    return ok;
}

std::string refuse(const std::string& name, const std::string& context) {
    std::string where = context;
    if (!g_command.empty() && (context == "this expression" || context == "a condition here")) {
        if (g_command == "ENDSCAN") where = "a FOR clause";
        else if (g_command == "CALC") where = "CALCWRITE";   // the only refused form of CALC
        else where = g_command;
    }
    const std::string site = site_or_empty(current_site());
    if (g_refused == name) {   // once per dispatch, however many rows ask
        std::string text = cli::cmdout::message_text(MessageId::FuncCallContext, {{"name", name}, {"context", where}});
        return site.empty() ? text : cli::cmdout::message_text(MessageId::FuncSite, {{"message", text}, {"site", site}});
    }
    g_refused = name;
    return fail(MessageId::FuncCallContext, {{"name", name}, {"context", where}}, site, xbase::error::e_not_implemented());
}

void install_hooks() {
    static bool done = false;
    if (done) return;
    done = true;
    dottalk::expr::set_user_fn_hooks({run_call, refuse});
}

// The text after a top-level FOR, outside quotes.
std::string for_clause(const std::string& args) {
    char q = 0;
    for (std::size_t i = 0; i + 3 < args.size(); ++i) {
        const char c = args[i];
        if (q) { if (c == q) q = 0; continue; }
        if (c == '"' || c == '\'') { q = c; continue; }
        if ((i == 0 || std::isspace(static_cast<unsigned char>(args[i - 1]))) &&
            std::isspace(static_cast<unsigned char>(args[i + 3])) && upper(args.substr(i, 3)) == "FOR")
            return args.substr(i + 3);
    }
    return {};
}

// FQ3: contexts refused before the command starts, so nothing is half done.
// WHILE, UNTIL and SCAN are refused by their condition evaluators instead,
// because the reader must still capture their bodies.
bool refused_up_front(const std::string& cmd, const std::string& args) {
    static const std::unordered_set<std::string> kWhole = {
        "REPLACE", "MULTIREP", "CALCWRITE", "SETFILTER", "INDEX", "RULE", "SQLSEL", "SQL", "INSERT", "UPDATE", "WHERE"};
    static const std::unordered_set<std::string> kFor = {
        "COUNT", "LIST", "DISPLAY", "LOCATE", "DELETE", "RECALL", "COPY", "SORT", "SUM", "AVG", "AVERAGE",
        "MIN", "MAX", "SMARTLIST", "EXPORT", "BROWSE", "APPEND"};
    std::string call, where = cmd;
    if (kWhole.count(cmd)) call = dottalk::expr::user_call_in(args);
    else if (cmd == "SET" && first_word(args) == "FILTER") { call = dottalk::expr::user_call_in(args); where = "SET FILTER"; }
    else if (kFor.count(cmd)) { call = dottalk::expr::user_call_in(for_clause(args)); where = "a FOR clause"; }
    if (call.empty()) return false;
    refuse(call, where);
    return true;
}

} // namespace

void command_function(const std::string& raw) {
    const std::string args = cliutil::strip_inline_comments(raw);
    const std::string w = first_word(args);
    if (args.empty() || (args.find('(') == std::string::npos && (w == "USAGE" || w == "HELP" || w == "?"))) {
        cli::cmdout::print_message(MessageId::FuncUsage);
        return;
    }
    if (!looks_like_definition(args)) {
        const std::string rest = after_first_word(args);
        if (w == "LIST" && rest.empty()) return list_functions();
        if (w == "INFO" && !rest.empty()) return info_function(rest);
        return syntax("expected FUNCTION <name>(...) or FUNCTION LIST|INFO <name>|USAGE", here_text());
    }

    FunctionReader::State* r = current_reader();
    std::string refused;
    if (!stack().empty()) refused = "inside another function";
    else if (!dottalk::g_if_stack.empty()) refused = "inside an IF block";
    else if (r && r->kind == ReaderKind::Block) refused = "inside a SCAN, LOOP, WHILE or UNTIL body";
    else if (!r || r->kind != ReaderKind::Capture) refused = "here; use DOTSCRIPT or --script";
    if (!refused.empty()) {
        fail(MessageId::FuncDefineContext, {{"context", refused}}, here_text());
        // F37: the body that follows must not run as ordinary commands.
        if (r) {
            r->open = true;
            r->discard = r->kind == ReaderKind::Capture;
        }
        return;
    }
    install_hooks();
    r->open = true;
    r->signature = args;
    r->opened_at = r->site;
    r->body.clear();
}

void command_endfunc(const std::string& raw) {
    FunctionReader::State* r = current_reader();
    if (!r || !r->open || r->kind != ReaderKind::Capture) return syntax("ENDFUNC without FUNCTION", here_text());
    const std::string extra = cliutil::strip_inline_comments(raw);
    if (!extra.empty()) {
        close_reader_capture(*r);
        return syntax("unexpected text after ENDFUNC", here_text());
    }
    file_definition(*r);
}

void DispatchScope::enter_dispatch(const std::string& line) {
    entered_ = true;
    saved_allowed_ = dottalk::expr::user_calls_allowed();
    saved_journal_ = dottalk::expr::armed_user_call_journal();
    saved_command_ = std::move(g_command);
    g_command = command_of(line);
    g_refused.clear();
    if (g_dispatch_depth == 1) g_stopped = false;
    dottalk::expr::arm_user_call_journal(g_handoff);
    g_handoff = nullptr;
    dottalk::expr::set_user_calls_allowed(false);
}

void DispatchScope::leave_dispatch() {
    dottalk::expr::set_user_calls_allowed(saved_allowed_);
    dottalk::expr::arm_user_call_journal(static_cast<Journal*>(saved_journal_));
    g_command = std::move(saved_command_);
    g_refused.clear();
    if (g_dispatch_depth == 0) g_stopped = false;
}

bool refuse_condition(const std::string& condition, const std::string& context) {
    const std::string call = dottalk::expr::user_call_in(condition);
    if (call.empty()) return false;
    refuse(call, context);
    return true;
}

bool handle_routed_line(xbase::DbArea& area, const std::string& command, const std::string& line) {
    if (!dottalk::expr::any_user_fn() || line.find('(') == std::string::npos) return false;
    if (sqlsel::sql_mode()) return false;
    g_command = command;
    if (is_call_statement(line)) {
        dottalk::expr::UserCallScope allow(true);
        Value v;
        std::string err;
        g_reported.clear();
        if (!dottalk::expr::eval_rhs_avalue(&area, cliutil::strip_inline_comments(line), v, &err) &&
            !dottalk::expr::user_call_suspended() && !g_stopped && err != g_reported)
            cli::cmdout::print_line(err);
        return true;
    }
    return refused_up_front(command, after_first_word(line));
}

// F19.
void command_local(const std::string& raw) {
    const std::string args = cliutil::strip_inline_comments(raw);
    const std::string w = upper(args);
    if (w == "USAGE" || w == "HELP" || w == "?") { cli::cmdout::print_message(MessageId::FuncUsage); return; }
    if (stack().empty()) { fail(MessageId::LocalOutsideFrame, {}, here_text()); return; }
    if (args.empty()) return syntax("LOCAL needs at least one $name", here_text());
    std::vector<std::string> names;
    std::string why;
    if (!parse_params(args, names, why)) return syntax(why, here_text());
    for (const std::string& n : names) {
        if (session_vars().in_current_scope(n)) {
            fail(MessageId::LocalRedeclared, {{"name", "$" + n}}, here_text());
            return;
        }
    }
    for (const std::string& n : names) stack().declare_local(n);
}
// F24-F27.
void command_return(xbase::DbArea& area, const std::string& raw) {
    const std::string expr = cliutil::strip_inline_comments(raw);
    if (stack().empty()) {
        if (upper(expr) == "USAGE") { cli::cmdout::print_message(MessageId::FuncUsage); return; }
        fail(MessageId::ReturnOutsideFrame, {}, here_text());
        return;
    }
    if (expr.empty()) { stack().set_return(Value{}); return; }
    Value v;
    std::string err;
    bool ok;
    {
        dottalk::expr::UserCallScope allow(true);
        ok = dottalk::expr::eval_rhs_avalue(&area, expr, v, &err);
        if (dottalk::expr::user_call_suspended()) return;   // the executor resumes this line
    }
    if (ok) { stack().set_return(std::move(v)); return; }
    // No value to return: the call fails (F55). An ordinary evaluation failure
    // is not recorded, as for VAR (F54).
    if (err.empty()) err = "evaluation failed";
    Frame& f = stack().top();
    f.failed = true;
    f.failure = err;
}

// ---- M6: opt-in DEFFN / DEFCMD promotion (F45-F47) ---------------------------

namespace {

bool parse_optin_def_header(const std::string& rest,
                            const char* kind_label,
                            std::string& out_name,
                            std::vector<std::string>& out_params,
                            std::string& out_body) {
    const std::string site = site_or_empty(current_site());
    const std::string s = trim(cliutil::strip_inline_comments(rest));
    const std::size_t open = s.find('(');
    const std::size_t close = open == std::string::npos ? std::string::npos : s.find(')', open);
    const std::string raw_name = open == std::string::npos ? std::string() : trim(s.substr(0, open));
    if (!is_ident(raw_name)) {
        syntax("'" + raw_name + "' is not a valid " + kind_label + " name", site);
        return false;
    }
    if (close == std::string::npos) {
        syntax("missing ')' in the signature", site);
        return false;
    }
    out_name = upper(raw_name);
    out_params.clear();
    std::string why;
    if (!parse_params(s.substr(open + 1, close - open - 1), out_params, why)) {
        syntax(why, site);
        return false;
    }
    const std::string after = trim(s.substr(close + 1));
    if (after.empty() || after[0] != '=') {
        syntax("expected '=' after ')'", site);
        return false;
    }
    out_body = trim(after.substr(1));
    if (out_body.empty()) {
        syntax("missing body after '='", site);
        return false;
    }
    return true;
}

bool split_defcmd_args(const std::string& raw, std::vector<std::string>& out, std::string& why) {
    out.clear();
    const std::string s = trim(cliutil::strip_inline_comments(raw));
    if (s.empty()) return true;

    std::size_t start = 0;
    int paren = 0, bracket = 0, brace = 0;
    char quote = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (quote) {
            if (c == quote) {
                if (i + 1 < s.size() && s[i + 1] == quote) { ++i; continue; }
                quote = 0;
            }
            continue;
        }
        if (c == '"' || c == '\'') { quote = c; continue; }
        if (c == '(') { ++paren; continue; }
        if (c == ')') { --paren; continue; }
        if (c == '[') { ++bracket; continue; }
        if (c == ']') { --bracket; continue; }
        if (c == '{') { ++brace; continue; }
        if (c == '}') { --brace; continue; }
        if (c == ',' && paren == 0 && bracket == 0 && brace == 0) {
            const std::string item = trim(s.substr(start, i - start));
            if (item.empty()) { why = "empty argument in argument list"; return false; }
            out.push_back(item);
            start = i + 1;
        }
    }
    if (quote != 0) { why = "unclosed string literal in argument list"; return false; }
    if (paren != 0 || bracket != 0 || brace != 0) { why = "unbalanced delimiter in argument list"; return false; }
    const std::string last = trim(s.substr(start));
    if (last.empty()) { why = "empty argument after ','"; return false; }
    out.push_back(last);
    return true;
}

} // namespace

bool is_optin_def_syntax(const std::string& rest) {
    const std::string t = trim(rest);
    std::size_t i = 0;
    while (i < t.size() && !std::isspace(static_cast<unsigned char>(t[i])) && t[i] != '(' && t[i] != '=') ++i;
    return i > 0 && i < t.size() && t[i] == '(';
}

void define_optin_deffn(const std::string& rest) {
    const std::string site = site_or_empty(current_site());
    std::string name, expr;
    std::vector<std::string> params;
    if (!parse_optin_def_header(rest, "function", name, params, expr)) return;

    if (reserved_function_name(name)) {
        syntax(name + " is a reserved word", site);
        return;
    }
    if (any_builtin(name)) {
        fail(MessageId::FuncRedefineBuiltin, {{"name", name}}, site);
        return;
    }
    // Same refusal as FUNCTION (development review fix): SQLSEL aggregate names stay reserved.
    if (sql_aggregate_name(name)) {
        syntax(name + " is a reserved SQL aggregate name", site);
        return;
    }
    if (auto held = dottalk::expr::find_user_fn(name); held && held->origin != "DEFFN") {
        fail(MessageId::FuncNameConflict, {{"name", name}, {"origin", held->origin}}, site);
        return;
    }

    auto def = std::make_shared<FunctionDef>();
    def->name = name;
    def->origin = FunctionOrigin::DefFn;
    def->params = std::move(params);
    def->defined_at = current_site();
    def->body.push_back({"RETURN " + expr, def->defined_at.line});
    def->block_end.assign(1, dottalk::blocks::kNone);

    install_hooks();

    dottalk::expr::UserFnEntry entry;
    entry.name = def->name;
    entry.origin = origin_name(def->origin);
    entry.arity = static_cast<int>(def->params.size());
    entry.definition = std::shared_ptr<const FunctionDef>(def);
    if (!dottalk::expr::register_user_fn(std::move(entry))) {
        fail(MessageId::FuncNameConflict, {{"name", def->name}, {"origin", "FUNCTION"}}, site);
        return;
    }

    std::cout << "DEFFN: defined " << def->name << "\n";
}

std::shared_ptr<const FunctionDef> parse_optin_defcmd(const std::string& rest,
                                                      std::string& out_name,
                                                      std::string& out_display) {
    std::string name, body_line;
    std::vector<std::string> params;
    if (!parse_optin_def_header(rest, "command", name, params, body_line)) return nullptr;

    // Review #2218 (3): a DEFCMD body is one command line, so a SCAN, LOOP,
    // WHILE or UNTIL opener in it can never be closed inside the body. Run, it
    // would open a loop that swallows the script lines after the call. Refuse it
    // at definition, with the same checks and messages as a FUNCTION body.
    {
        using dottalk::blocks::BlockKind;
        const std::string w = command_of(body_line);
        const std::string at = current_site().file.empty() ? std::string() : site_text(current_site());
        if (is_buffer_command(w)) {
            syntax(w + " is an internal command", at);
            return nullptr;
        }
        if (const BlockKind k = dottalk::blocks::opener_of(body_line); k != BlockKind::None) {
            syntax(std::string(dottalk::blocks::opener_name(k)) + " without " +
                   dottalk::blocks::closer_name(k) + " in the body", at);
            return nullptr;
        }
        if (dottalk::blocks::opener_of(w) != BlockKind::None) {
            syntax("write " + w + " in full inside a body", at);   // a shortcut for a block command, such as EL
            return nullptr;
        }
    }

    auto def = std::make_shared<FunctionDef>();
    def->name = name;
    def->origin = FunctionOrigin::DefCmd;
    def->params = params;
    def->defined_at = current_site();
    def->body.push_back({body_line, def->defined_at.line});
    def->block_end.assign(1, dottalk::blocks::kNone);

    install_hooks();

    out_name = name;
    out_display = name + "(";
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (i) out_display += ", ";
        out_display += "$" + params[i];
    }
    out_display += ") = " + body_line;
    return def;
}

// Review #2218 (2): opt-in DEFCMD runs active on the C++ stack right now.
std::size_t g_defcmd_depth = 0;
struct DefCmdDepthScope {
    DefCmdDepthScope() { ++g_defcmd_depth; }
    ~DefCmdDepthScope() { --g_defcmd_depth; }
};

void run_optin_defcmd(xbase::DbArea& area,
                      const std::shared_ptr<const FunctionDef>& def,
                      const std::string& raw_args) {
    if (!def) return;
    const std::string site = site_or_empty(current_site());

    // Review #2218 (2): a nested opt-in DEFCMD (direct, or through a FUNCTION
    // body) recurses on the C++ stack. Refuse past the build-vector cap, before
    // evaluating arguments, so a runaway recursion stops cleanly.
    if (g_defcmd_depth >= kDotScriptMaxDefCmdDepth) {
        fail(MessageId::FuncDepth,
             {{"name", def->name}, {"limit", std::to_string(kDotScriptMaxDefCmdDepth)}},
             site);
        return;
    }
    DefCmdDepthScope defcmd_depth;

    std::vector<std::string> arg_exprs;
    std::string why;
    if (!split_defcmd_args(raw_args, arg_exprs, why)) {
        syntax(why, site);
        return;
    }

    // Check arity and depth BEFORE evaluating arguments or allocating a frame (C5, F15, F34).
    const EnterStatus st = stack().check(*def, arg_exprs.size());
    if (st == EnterStatus::ParamCount) {
        fail(MessageId::FuncParamCount,
             {{"name", def->name},
              {"expected", std::to_string(def->params.size())},
              {"actual", std::to_string(arg_exprs.size())}},
             site);
        return;
    }
    if (st == EnterStatus::Depth) {
        fail(MessageId::FuncDepth,
             {{"name", def->name}, {"limit", std::to_string(kDotScriptMaxCallDepth)}},
             site);
        return;
    }

    if (stack().empty()) g_stopped = false;

    std::vector<Value> args;
    args.reserve(arg_exprs.size());
    {
        dottalk::expr::UserCallScope allow(true);
        JournalScope no_journal(nullptr);
        for (const std::string& expr : arg_exprs) {
            Value v;
            std::string err;
            g_reported.clear();
            const std::uint64_t before = xbase::error::error_generation();
            if (!dottalk::expr::eval_rhs_avalue(&area, expr, v, &err)) {
                if (!g_stopped && !err.empty() && err != g_reported)
                    cli::cmdout::print_line(err);
                if (xbase::error::error_generation() == before)
                    xbase::error::set_last_error(xbase::error::e_invalid_argument());
                return;
            }
            args.push_back(std::move(v));
        }
    }

    dottalk::expr::UserFnEntry entry;
    entry.name = def->name;
    entry.origin = origin_name(def->origin);
    entry.arity = static_cast<int>(def->params.size());
    entry.definition = def;
    Value result;
    std::string error;
    run_call(entry, std::move(args), &area, result, error);
}

bool with_values(xbase::DbArea& area, const std::string& raw, std::vector<Value>& out) {
    const std::string site = site_or_empty(current_site());
    std::vector<std::string> parts;
    std::string err;
    if (!split_defcmd_args(raw, parts, err)) { syntax(err, site); return false; }
    if (parts.empty()) { syntax("WITH needs at least one value", site); return false; }
    // A numeric field or built-in is a number here, as in an array index.
    const auto numeric = [](const std::string& fn) {
        const auto* sig = dottalk::expr::find_function_signature(fn);
        return sig && sig->result == 'N';
    };
    for (const std::string& part : parts) {
        Value v;
        err.clear();
        if (!dottalk::expr::eval_rhs_index(&area, part, v, &err, numeric)) {
            cli::cmdout::print_line(err.empty() ? part : err);
            xbase::error::set_last_error(xbase::error::e_invalid_argument());
            return false;
        }
        out.push_back(std::move(v));
    }
    return true;
}
} // namespace dottalk::dotscript
