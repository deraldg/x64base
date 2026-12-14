#pragma once
// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental

// canvas_site.hpp -- the one CANVAS helper another file needs (AIF-198).
// Defined in cmd_canvas.cpp, which is built only when DOTTALK_COMPONENT_EXTERNAL
// is on; callers must sit behind the same guard.

#include <filesystem>
#include <string>

namespace cli::canvas {

// Where CANVAS lands its CNV* tables for a site URL: DATA/lms/canvas/<slug>.
// Applies the same URL rules as CANVAS SITE (https, or http on loopback only).
bool table_dir_for_site(const std::string& url, std::filesystem::path& dir, std::string& err);

} // namespace cli::canvas
