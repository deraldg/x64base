// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: running a Dot program from a file
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#pragma once

#include "dot/dot_value.hpp"
#include "xexpr/array_value.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace dottalk::dot {

// Checks the whole file and then runs it. Errors are printed as
// `DOT: <file>:<line>: error <id>: <message>` and recorded, so STOP_ON_ERROR in
// a calling script sees them. False when the file was refused or ended in an
// error.
//
// `values` comes from DO ... WITH in DotScript, and arrays in it are copied.
bool run_file(const std::filesystem::path& file, const std::vector<dottalk::array::Value>& values = {});

// The same for a file that a Dot program runs: an error is thrown to the caller.
// Of several errors in the file, that is the first.
void run_called_file(const std::filesystem::path& file, std::vector<Value> values);

// The file of a REQUIRE line in `from`, found as DO finds one. Empty: there is none.
// It is in cmd_dotscript.cpp too.
std::filesystem::path find_required(const std::string& spec, const std::filesystem::path& from);

// DO in a Dot program. It is in cmd_dotscript.cpp, with the DO of DotScript.
void run_do(const std::string& spec, bool with, std::vector<Value> values);

} // namespace dottalk::dot
