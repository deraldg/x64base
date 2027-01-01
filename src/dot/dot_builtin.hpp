// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: calling DotScript's built-in functions from Dot, with typed values
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#pragma once

#include "dot/dot_value.hpp"

#include <string>
#include <vector>

namespace dottalk::dot {

// `name` is callable and the count of `args` is right: the check has seen to it.
// A kind the function does not take is DOT_TYPE. NULL in gives NULL out, except
// for COALESCE, NVL, IFNULL and NULLIF.
Value call_builtin(const std::string& name, const std::vector<Value>& args);

} // namespace dottalk::dot
