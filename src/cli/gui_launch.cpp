// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: implementation of include/cli/gui_launch.hpp
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: candidate

#include "cli/gui_launch.hpp"

#include "common/path_state.hpp"

#include <cstdlib>
#include <fstream>
#include <system_error>

namespace cli::guilaunch {

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
constexpr const char* kExeSuffix = ".exe";
#else
constexpr const char* kExeSuffix = "";
#endif

std::string quote(const std::string& s)
{
#ifdef _WIN32
    // cmd.exe: a double-quoted word. Windows paths cannot contain '"'.
    return "\"" + s + "\"";
#else
    // POSIX sh: single quotes, with each embedded ' closed, escaped, reopened.
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out += c;
        }
    }
    return out + "'";
#endif
}

} // namespace

std::vector<Probe> candidates(const std::vector<std::string>& stems)
{
    std::vector<std::pair<std::string, fs::path>> roots;

    // The declared home first: <root>/bin, re-rooted by SETPATH with the rest.
    const fs::path gui = dottalk::paths::get_slot(dottalk::paths::Slot::GUI);
    if (!gui.empty()) {
        roots.emplace_back("Slot::GUI", gui);
    }
    // DATA is always populated; initialize_from_bin() defines bin/../data, so
    // data/../bin is the same fact read forwards (see app_gui.cpp, R89).
    const fs::path data = dottalk::paths::get_slot(dottalk::paths::Slot::DATA);
    if (!data.empty() && data.has_parent_path()) {
        roots.emplace_back("Slot::DATA/../bin", data.parent_path() / "bin");
    }
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    if (!ec && !cwd.empty()) {
        roots.emplace_back("current directory", cwd);
    }

    std::vector<Probe> out;
    for (const auto& [why, root] : roots) {
        for (const auto& stem : stems) {
            out.push_back({why, root / (stem + kExeSuffix)});
        }
    }
    return out;
}

fs::path first_existing(const std::vector<Probe>& probes)
{
    for (const auto& p : probes) {
        std::error_code ec;
        if (fs::is_regular_file(p.path, ec) && !ec) {
            return p.path;
        }
    }
    return {};
}

std::string stamp_identity(const fs::path& exe)
{
    fs::path stamp = exe;
    stamp.replace_extension(".stamp");
    std::ifstream in(stamp);
    std::string line;
    const std::string key = "identity=";
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.rfind(key, 0) == 0) {
            return line.substr(key.size());
        }
    }
    return {};
}

void launch_detached(const fs::path& exe, const std::vector<std::string>& args)
{
    std::string cmd;
#ifdef _WIN32
    cmd = "start \"\" " + quote(exe.string());
#else
    cmd = quote(exe.string());
#endif
    for (const auto& a : args) {
        cmd += " " + quote(a);
    }
#ifndef _WIN32
    cmd += " >/dev/null 2>&1 &";
#endif
    std::system(cmd.c_str());
}

} // namespace cli::guilaunch
