// @dottalk.file v1
// subsystem: dottalk
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <string>

// WHICH BINARY IS THIS -- the question the version stamp structurally cannot
// answer, given its own home (2026-09-11).
//
// dottalk/version.hpp carries the COMMIT: a label and a SHA, captured by
// configure_file at CMake configure time. That is the right answer to "which
// code", and it is not an answer to "which build". `cmake --build` does not
// re-configure, so a rebuild of an unchanged commit -- a restored file, a
// touched header, a different generator, a second worktree -- produces a NEW
// executable wearing the OLD stamp, byte for byte identical in the banner.
//
// MEASURED, and it cost a day. On 2026-09-11 a REGRESSION suite went red, then
// green, then red again with no commit in between, and the question "was that
// the same binary" could not be answered from any line either run had printed.
// Both would have said `02337ee0`. The same gap is already recorded one layer
// up: tools/staging/check_soak_evidence.py proves two runs shared ONE build by
// comparing banners, so a restored-file rebuild is INVISIBLE to it and a soak
// taken either side of one reads as a single build when it was two.
//
// The answer is the running executable's own mtime, which no configure can
// stale because it is read from the file that is executing. GetModuleFileNameW
// / _NSGetExecutablePath / /proc/self/exe, then last_write_time.
//
// THIS EXISTS AS ONE FUNCTION BECAUSE IT HAD TWO CALLERS THE DAY IT WAS
// WRITTEN, and this tree has a long record of what the second copy does: six
// field-name matchers, two lock reclaimers wearing one name, two generators
// sharing one buffer. A build stamp that could disagree with itself between
// VERSION and a regression log would be worse than none -- the whole point is
// that a reader can compare two transcripts and trust the comparison.
namespace dottalk {

// The running executable's build time, formatted "%b %d %Y %H:%M:%S" to match
// what the VERSION banner has always printed.
//
// FALLS BACK TO THE TRANSLATION UNIT'S OWN COMPILE TIME when the executable
// path or its mtime cannot be read. That fallback is WEAKER and knowably so:
// __DATE__/__TIME__ freeze when THIS file last compiled, which an incremental
// build may skip entirely. It is preserved because it is what cmd_version.cpp
// has always done on this path, and losing a weak answer for no answer would
// be a regression in a banner nobody was complaining about.
std::string build_stamp();

// The running executable's path, empty if it cannot be determined. Exposed
// because "which binary" is more usefully answered by WHERE than by WHEN when
// two of them wear one name in different directories.
std::string executable_path();

// dottalk::version::display_version() -- the label and SHA -- re-exported here
// so a caller can have the run's identity WITHOUT including
// dottalk/version.hpp.
//
// That indirection is not tidiness, it is AIF-122's budget being kept. The
// version stamp arrives as a generated header whose mtime moves on every
// commit, so every TU that includes dottalk/version.hpp recompiles on every
// commit. AIF-122 took that cost from ~400 TUs down to two by moving the
// values off the command line, and the note in config/version_stamp.hpp.in
// records the two by name. cmd_regression.cpp is 5,500 lines and wanted the
// identity for its log header; including the stamp there would have quietly
// spent a large part of what AIF-122 bought. This file is a hundred lines and
// is already a stamp reader, so it absorbs the third include and the budget
// holds at two large TUs plus this one.
std::string version_identity();

// The COMMIT IDENTITY this executable was configured from, as one line:
// "<version label>|<git sha>|<dirty 0/1>". Same values as version.hpp, same
// reason to live here (no new includer of the stamp header).
//
// Written for WORKBENCH (2026-12-15, owner: "standardize and keep synched";
// the generated ArcticTalk Workbench is the house GUI). A GUI is a separate
// executable with its own copy of the engine compiled in, and on 2026-12-15 the
// GUI APPGUI launched was three months older than dottalkpp.exe. The build
// writes the GUI's identity beside it as <name>.stamp in exactly this format
// (gui/uidef/CMakeLists.txt), so the launcher (include/cli/gui_launch.hpp)
// compares the two before starting it instead of trusting a filename.
std::string build_identity();

// The version line an app shows (owner, 2026-12-15: "clear version numbers on
// the app"): release label, numeric version and commit. Example:
// "beta 1.e (1.4), commit 3470c2c5". Moved here from gui/uidef/wx_workbench.cpp
// when ArcticTalk needed the same line, so the two cannot word it differently.
// The dirty flag is left out, as in the CLI banner; build_identity() has it.
std::string app_version();

// The same facts for a narrow place, such as a window title in a terminal in
// portrait: "beta 1.e 3470c2c5, Dec 22 17:14". It keeps the build time (to the
// minute, no year) because two builds of one commit differ in nothing else.
std::string app_version_short();

} // namespace dottalk
