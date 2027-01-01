// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: running a Dot program from a file
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#pragma once

#include <filesystem>

namespace dottalk::dot {

// Checks the whole file and then runs it. Errors are printed as
// `DOT: <file>:<line>: error <id>: <message>` and recorded, so STOP_ON_ERROR in
// a calling script sees them. False when the file was refused or ended in an
// error.
bool run_file(const std::filesystem::path& file);

} // namespace dottalk::dot
