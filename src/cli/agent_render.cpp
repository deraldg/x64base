// @dottalk.file v1
// subsystem: cli
// layer: service
// owns: rendering an agent's Mermaid text to SVG and PNG through mermaid-cli
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental

// src/cli/agent_render.cpp
//
// AIF-204 agent objects, phase A2 (ruling A-h): the .mmd text file is always
// written; when mermaid-cli (mmdc; https://github.com/mermaid-js/mermaid-cli,
// MIT) can be found AND the caller's session allows outside programs, the same
// text is also drawn as <name>.svg (the deliverable) and <name>.png (what the
// Workbench shows: wxWidgets' own SVG reader draws no text, so labels would be
// blank there).
//
// THE AGENT ACTS AS THE CALLER (guard rail 1). Running mmdc is an outside
// program, so it goes through the same gate every other outside program in the
// engine goes through (cli::security external process policy,
// DOTTALK_ALLOW_HOST_COMMANDS=1). When the gate is closed or mmdc is missing
// the agent says so in one line and keeps the text; it never fails the run.
//
// Finding mmdc: DOTTALK_MERMAID_CLI when set, used as the start of the command
// line (so it may carry options, such as a puppeteer config: -p cfg.json);
// otherwise the first mmdc (mmdc.cmd on Windows) on PATH.

#include "cli/agents.hpp"

#include "cli/captured_process.hpp"
#include "cli/command_output.hpp"
#include "cli/external_process_policy.hpp"

#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#if !defined(_WIN32)
  #include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace cli::agents {

namespace {

std::string quote(const std::string& s)
{
    return "\"" + s + "\"";
}

// The first mmdc on PATH, or "" when there is none.
std::string find_on_path()
{
    const char* raw = std::getenv("PATH");
    if (!raw) return {};
#if defined(_WIN32)
    const char sep = ';';
    const std::vector<std::string> names = {"mmdc.cmd", "mmdc.exe", "mmdc"};
#else
    const char sep = ':';
    const std::vector<std::string> names = {"mmdc"};
#endif
    std::stringstream in(raw);
    std::string dir;
    std::error_code ec;
    while (std::getline(in, dir, sep)) {
        if (dir.empty()) continue;
        for (const auto& n : names) {
            const fs::path p = fs::path(dir) / n;
            if (fs::is_regular_file(p, ec)) return p.string();
        }
    }
    return {};
}

// The same check authorize_external_process() makes, without its printed
// advice: the agent prints its own one-line reason instead.
bool host_commands_allowed()
{
    try {
        xbase::security::runtime::context ctx(cli::security::external_process_policy());
        xbase::security::runtime::on_host_command_begin(ctx);
        return true;
    } catch (...) {
        return false;
    }
}

std::string first_line(const std::string& s)
{
    std::istringstream in(s);
    std::string l;
    while (std::getline(in, l)) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (!l.empty()) return l;
    }
    return {};
}

} // namespace

std::string mermaid_cli_command()
{
    if (const char* env = std::getenv("DOTTALK_MERMAID_CLI")) {
        std::string v = env;
        while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
        if (!v.empty()) return v;
    }
    const std::string p = find_on_path();
    return p.empty() ? std::string() : quote(p);
}

Render render_mermaid(const fs::path& mmd)
{
    Render out;
    const std::string cmd = mermaid_cli_command();
    if (cmd.empty()) {
        out.note = "text only: mermaid-cli (mmdc) was not found on PATH or in DOTTALK_MERMAID_CLI.";
        return out;
    }
    if (!host_commands_allowed()) {
        out.note = "text only: outside programs are off for this session, so mermaid-cli was not run "
                   "(DOTTALK_ALLOW_HOST_COMMANDS=1 allows it).";
        return out;
    }
    fs::path svg = mmd;
    svg.replace_extension(".svg");
    fs::path png = mmd;
    png.replace_extension(".png");
    std::error_code ec;
    for (const fs::path* target : {&svg, &png}) {
        fs::remove(*target, ec);
        std::string line = cmd + " -q -i " + quote(mmd.string()) + " -o " + quote(target->string());
        if (target == &png) line += " -b white -s 2";
        std::ostringstream captured;
        int status = cli::stream_shell_output(line, captured);
#if !defined(_WIN32)
        if (status > 0 && WIFEXITED(status)) status = WEXITSTATUS(status);
#endif
        if (status != 0 || !fs::is_regular_file(*target, ec)) {
            const std::string why = first_line(captured.str());
            out.note = "mermaid-cli failed on " + target->filename().string() +
                       (status == -1 ? std::string(" (could not start it)")
                                     : " (exit " + std::to_string(status) + ")") +
                       (why.empty() ? std::string(".") : ": " + why);
            return out;
        }
    }
    out.svg = svg.string();
    out.png = png.string();
    out.note = "drawn: " + svg.filename().string() + " and " + png.filename().string() + ".";
    return out;
}

} // namespace cli::agents
