// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the run profile: which settings a process starts with (DOTTALK_RUN_PROFILE)
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: supported

#pragma once

// DOTTALK_RUN_PROFILE = test | server gives a process fixed starting settings: English
// messages, the standard color, no init_interactive.ini, no init_local.ini, and no saved
// member preferences at login. Unset means a person's session. It fixes where the process
// STARTS: a SET typed or scripted later still works, so a test can test SET LANGUAGE.
//
// (DOTTALK_PROFILE is a CMake build option and has nothing to do with this.)

#include <cstdlib>
#include <string>

namespace cli::run_profile {

inline constexpr const char* kVariable = "DOTTALK_RUN_PROFILE";

enum class Profile { Person, Test, Server, Unknown };

inline std::string text() {
    const char* v = std::getenv(kVariable);
    return v ? v : "";
}

inline Profile current() {
    std::string v = text();
    for (char& c : v)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (v.empty()) return Profile::Person;
    if (v == "test") return Profile::Test;
    if (v == "server") return Profile::Server;
    return Profile::Unknown;
}

// A mistyped value was still meant to fix the settings, so it does (INIT names it).
inline bool fixed_settings() { return current() != Profile::Person; }

// A server program calls this first in main(), so anything it starts inherits the profile.
inline void declare_server() {
#ifdef _WIN32
    ::_putenv_s(kVariable, "server");
#else
    ::setenv(kVariable, "server", 1);
#endif
}

} // namespace cli::run_profile
