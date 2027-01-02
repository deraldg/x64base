// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: memo objects of a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Rules DL113 to DL115 of the Dot language reference. The kinds of memos and what
// each can do are those of memo/memo_object.hpp.
#pragma once

#include "dot/dot_value.hpp"

#include <string>
#include <vector>

namespace dottalk::dot {

// What r.Memo("NOTES") gives: `bytes` is the value of the field, and `type` the
// letter of the field. NULL stays NULL.
Value memo_object(const std::string& field, char type, const Value& bytes);

// The name of the field in Memo("NOTES"), in upper case.
std::string memo_field(const std::vector<Value>& args);

} // namespace dottalk::dot
