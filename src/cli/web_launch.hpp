#pragma once
// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental

// web_launch.hpp -- open a URL in the user's default browser, the same way
// WEB OPEN does (ShellExecuteW on Windows; open on macOS; xdg-open, then
// gio open, elsewhere). Defined in cmd_web.cpp, built only when
// DOTTALK_COMPONENT_EXTERNAL is on. First caller outside WEB: CANVAS LOGIN
// (AIF-198 C4), which always prints the address too, because a headless or
// remote session has no browser to open.

#include <string>

namespace cli::web {

// False with `err` set when no launcher worked. The caller gates it.
bool launch_url(const std::string& url, std::string& err);

} // namespace cli::web
