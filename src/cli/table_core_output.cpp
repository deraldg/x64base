// @dottalk.file v1
// subsystem: cli
// layer: core
// owns: where the shell-free commit and rollback bodies print their catalogue lines
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
//
// WM-3e-2b (AIF-177). See include/cli/table_core_output.hpp.

#include "cli/table_core_output.hpp"

#include <iostream>

namespace cli { namespace coreout {

namespace {
// Set once, by a static registrar in the CLI, before main.
Host g_host{};
} // namespace

void set_host(const Host& host) { g_host = host; }

std::string message_text(dottalk::helpdata::MessageId id, const Vars& vars)
{
    if (g_host.message_text) return g_host.message_text(id, vars);
    return dottalk::helpdata::format_message(id, vars);
}

void prefixed_message(std::ostream* sink, const char* cmd,
                      dottalk::helpdata::MessageId id, const Vars& vars)
{
    if (!sink && g_host.print_prefixed) {
        g_host.print_prefixed(cmd, id, vars);
        return;
    }
    std::ostream& os = sink ? *sink : std::cout;
    if (cmd && *cmd) os << cmd << ": ";
    os << message_text(id, vars) << '\n';
}

}} // namespace cli::coreout
