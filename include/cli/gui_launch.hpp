// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: finding, freshness-checking and launching a separate first-party GUI executable
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: candidate
//
// include/cli/gui_launch.hpp -- the shared half of WORKBENCH (and, frozen, APPGUI).
//
// Owner, 2026-12-15: the generated ArcticTalk Workbench (gui/uidef) is the
// house GUI; WORKBENCH launches it. A GUI is a SEPARATE EXECUTABLE that carries
// its own compiled copy of the engine, so "which file did we start, and was it
// built from the same commit as this CLI" are the two questions a launcher has
// to answer before it opens anything. Measured the same day: the dottalk_wb.exe
// that APPGUI launched was three months older than dottalkpp.exe, and nothing
// said so.
//
// THE STAMP. The build writes <exe-stem>.stamp beside the GUI (in its build
// directory and in dottalkpp/bin) holding one line
//     identity=<version label>|<git sha>|<dirty 0/1>
// in exactly the format of dottalk::build_identity(). Equal means same commit
// and same dirty flag. Missing or different is refused by the caller, by name.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace cli::guilaunch {

struct Probe {
    std::string why;              // where the idea for this path came from
    std::filesystem::path path;   // full path to the candidate executable
};

// Every place the named executables could be, in probe order, each tagged with
// its source: the GUI path slot (the declared home, <root>/bin), DATA/../bin,
// then the current directory. Names are stems; the platform suffix is added.
std::vector<Probe> candidates(const std::vector<std::string>& stems);

// The first candidate that is an existing regular file, or empty.
std::filesystem::path first_existing(const std::vector<Probe>& probes);

// The identity line from <exe-stem>.stamp beside exe, or empty when there is
// no stamp or it holds no identity line.
std::string stamp_identity(const std::filesystem::path& exe);

// Start exe with args and return at once (the shell stays usable). Each
// argument is passed as one quoted word; no user text reaches a shell string
// unquoted.
void launch_detached(const std::filesystem::path& exe,
                     const std::vector<std::string>& args);

} // namespace cli::guilaunch
