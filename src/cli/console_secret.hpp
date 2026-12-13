// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: cli::console::read_secret_no_echo
// project: project.x64base.runtime
// lane: moodle_command
// owner: member.derald
// status: experimental
//
// AIF-197: a no-echo line reader for secrets (tokens, passwords). Same
// behaviour as the one USER PASSWD/LOGIN uses in cmd_user.cpp: echo is turned
// off for the one read and restored on every exit path, and if echo cannot be
// turned off the read is REFUSED rather than done with echo on. cmd_user.cpp
// keeps its own copy for now (another lane's file); moving it onto this one is
// a follow-up.

#pragma once

#include <string>

namespace cli::console {

// True when stdin is an interactive console that can take a no-echo prompt.
bool can_prompt_for_secret();

// Reads one line with echo off. False when echo could not be disabled or
// input ended. The trailing CR of a Windows line is dropped.
bool read_secret_no_echo(const char* prompt, std::string& out);

} // namespace cli::console
