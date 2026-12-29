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
#include "dotscript_lexing.hpp"
#include "dotscript_var_name.hpp"
#include "shell_api.hpp"
#include "shell_control_utils.hpp"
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

// F53, F54: catalogued text, recorded at error severity.
std::string fail(MessageId id, const Vars& vars, const std::string& site,
                 xbase::error::code code = xbase::error::e_invalid_argument()) {
    std::string text = cli::cmdout::message_text(id, vars);
    if (!site.empty()) text = cli::cmdout::message_text(MessageId::FuncSite, {{"message", text}, {"site", site}});
    cli::cmdout::print_line(text);
    xbase::error::set_last_error(code);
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

// ---- readers -----------------------------------------------------------------

struct FunctionReader::State {
    ReaderKind kind = ReaderKind::Capture;
    SourceSite site;
    int dispatch_depth = 0;
    bool open = false;        // capturing (Capture) or skipping (others)
    bool closing = false;     // ENDFUNC handed to the dispatcher
    bool discard = false;     // refused definition in a capture reader: skip its body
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

std::string here_text() {
    const SourceSite s = here();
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

// The loop commands refused inside a body until M4 (FQ7).
bool is_block_command(const std::string& w) {
    static const std::unordered_set<std::string> kBlocks = {
        "SCAN", "ENDSCAN", "LOOP", "ENDLOOP", "WHILE", "ENDWHILE", "UNTIL", "ENDUNTIL",
        "SCAN_BUFFER", "LOOP_BUFFER", "WHILE_BUFFER", "UNTIL_BUFFER"};
    return kBlocks.count(w) != 0;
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
    if (dottalk::expr::find_custom_fn(def->name)) {
        fail(MessageId::FuncNameConflict, {{"name", def->name}, {"origin", "DEFFN"}}, site);
        return;
    }
    if (auto held = dottalk::expr::find_user_fn(def->name); held && held->origin != origin_name(def->origin)) {
        fail(MessageId::FuncNameConflict, {{"name", def->name}, {"origin", held->origin}}, site);
        return;
    }

    int depth = 0;
    for (const BodyLine& b : def->body) {
        const std::string w = command_of(b.text);
        const std::string at = def->defined_at.file.empty() ? std::string() : site_text({def->defined_at.file, b.line});
        if (w == "FUNCTION" && looks_like_definition(after_first_word(b.text))) {
            fail(MessageId::FuncDefineContext, {{"context", "inside another function"}}, at);
            return;
        }
        if (is_block_command(w)) {
            fail(MessageId::FuncBlockInBody, {{"command", w}}, at, xbase::error::e_not_implemented());
            return;
        }
        const std::string arg = upper(after_first_word(b.text));
        if (arg == "USAGE" || arg == "HELP" || arg == "?") continue;
        if (w == "IF") ++depth;
        else if ((w == "ELSE" || w == "ENDIF") && depth == 0) return syntax(w + " without IF in the body", at);
        else if (w == "ENDIF") --depth;
    }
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

void install_hooks() {}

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

} // namespace dottalk::dotscript
