// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-191
// owner: member.derald
// status: candidate

#pragma once
// include/cli/secret_prompt.hpp
// The USER LOGIN no-echo prompt, shared so BBS REMOTE asks for a password the same way.
// Defined in src/cli/cmd_user.cpp, where the three-test "is there a person to ask" rule
// (OI-050: --script, NUL stdin, running DOTSCRIPT) is documented.

#include <string>

namespace cli::secret {
// True only when a person is at an interactive console to answer a prompt.
bool can_prompt();
// One line read with echo off; false when echo could not be disabled or input ended.
bool read_no_echo(const char* prompt, std::string& out);
} // namespace cli::secret
