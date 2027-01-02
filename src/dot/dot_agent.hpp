// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: agent objects of a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Rules DL116 to DL118 of the Dot language reference. The agents are those of
// cli/agents.hpp, and run there, with the same checks and the same log.
#pragma once

#include "dot/dot_value.hpp"

namespace dottalk::dot {

Value agent_object(const Value& name);   // Agent("MERMAID")

} // namespace dottalk::dot
