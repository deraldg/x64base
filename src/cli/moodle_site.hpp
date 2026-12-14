#pragma once
// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: moodle_command
// owner: member.derald
// status: experimental

// moodle_site.hpp -- the one MOODLE helper another file needs (AIF-197).
// Defined in cmd_moodle.cpp, which is built only when DOTTALK_COMPONENT_EXTERNAL
// is on; callers must sit behind the same guard.

#include <filesystem>
#include <string>

namespace cli::moodle {

// Where MOODLE lands its MDL* tables for a site URL: DATA/lms/moodle/<slug>.
// Applies the same URL rules as MOODLE SITE (https, or http on loopback only).
bool table_dir_for_site(const std::string& url, std::filesystem::path& dir, std::string& err);

} // namespace cli::moodle
