// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: where each open DotScript block began, and the report of blocks left open at the end of a script
// project: project.x64base.runtime
// lane: AIF-219
// owner: member.derald
// status: supported

// src/cli/unclosed_blocks.cpp -- see unclosed_blocks.hpp.

#include "unclosed_blocks.hpp"

#include <algorithm>
#include <array>
#include <unordered_map>
#include <utility>
#include <vector>

#include "cli/command_output.hpp"
#include "loop_state.hpp"
#include "scan_state.hpp"
#include "shell_control_utils.hpp"
#include "xbase_error_context.hpp"

extern "C" bool while_is_active();
extern "C" bool until_is_active();

namespace dottalk::blocks {

namespace {

using dottalk::helpdata::MessageId;

struct Site {
    std::uint64_t owner = 0;   // 0: opened outside any tracked script
    std::size_t line = 0;
};

struct Registry {
    Site current;
    std::uint64_t next_id = 1;
    std::array<Site, 4> loops{};
    std::vector<Site> ifs;     // parallel to dottalk::g_if_stack
    std::string shell_file;
};

Registry& reg()
{
    static Registry r;
    return r;
}

struct Names { const char* opener; const char* closer; };

constexpr std::array<Names, 4> kLoops = {{
    {"SCAN", "ENDSCAN"}, {"WHILE", "ENDWHILE"}, {"UNTIL", "ENDUNTIL"}, {"LOOP", "ENDLOOP"}
}};

bool loop_is_open(std::size_t i)
{
    switch (static_cast<Kind>(i)) {
        case Kind::Scan:  return scanblock::state().active;
        case Kind::While: return while_is_active();
        case Kind::Until: return until_is_active();
        case Kind::Loop:  return loopblock::state().active;
    }
    return false;
}

} // namespace

void loop_opened(Kind kind) { reg().loops[static_cast<std::size_t>(kind)] = reg().current; }

void if_opened()
{
    // Called after the push.
    auto& ifs = reg().ifs;
    ifs.resize(dottalk::g_if_stack.size());
    if (!ifs.empty()) ifs.back() = reg().current;
}

void if_closed() { reg().ifs.resize(dottalk::g_if_stack.size()); }

void set_shell_script(const std::string& file) { reg().shell_file = file; }
const std::string& shell_script() { return reg().shell_file; }

Scope::Scope(std::string file)
{
    auto& r = reg();
    outer_id_ = r.current.owner;
    outer_line_ = r.current.line;
    if (file.empty()) return;
    id_ = r.next_id++;
    file_ = std::move(file);
    r.current = Site{id_, 0};
}

Scope::~Scope()
{
    if (!id_) return;
    reg().current = Site{outer_id_, outer_line_};
}

void Scope::at_line(std::size_t line)
{
    if (id_) reg().current.line = line;
}

bool Scope::report_open(std::size_t* first_line, bool held_while, bool held_until)
{
    if (!id_) return false;
    auto& r = reg();

    std::vector<std::pair<std::size_t, Names>> open;
    for (const Site& s : r.ifs)
        if (s.owner == id_) open.push_back({s.line, Names{"IF", "ENDIF"}});
    for (std::size_t i = 0; i < kLoops.size(); ++i) {
        if (r.loops[i].owner != id_ || !loop_is_open(i)) continue;
        if (static_cast<Kind>(i) == Kind::While && !held_while) continue;
        if (static_cast<Kind>(i) == Kind::Until && !held_until) continue;
        open.push_back({r.loops[i].line, kLoops[i]});
    }
    if (open.empty()) return false;
    std::stable_sort(open.begin(), open.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    if (first_line) *first_line = open.front().first;

    const bool hard = xbase::error::get_errorstop() != xbase::error::errorstop_level::off;
    const auto gen0 = xbase::error::error_generation();
    for (const auto& [line, names] : open) {
        const std::unordered_map<std::string, std::string> vars = {
            {"file", file_}, {"line", std::to_string(line)},
            {"opener", names.opener}, {"closer", names.closer}};
        if (hard) {
            cli::cmdout::emit_error(MessageId::ScriptUnclosedBlockError,
                                    xbase::error::e_cli_parse_error(), vars);
        } else {
            // Printed only. Recording it would change ERROR_STATUS for
            // scripts that run today.
            cli::cmdout::print_message(MessageId::ScriptUnclosedBlockWarning, vars);
        }
    }
    return hard && xbase::error::errorstop_tripped(gen0);
}

} // namespace dottalk::blocks
