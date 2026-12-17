// @dottalk.file v1
// subsystem: sqld
// layer: header
// owns: the x64base_sqld version as shown (--version, the listener's first log line, WELCOME)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
#pragma once

// Owner 2026-12-17: "we version it starting alpha". The server carries its own
// version, as the ODBC driver does; the pair is set ONCE in the root
// CMakeLists.txt (x64base_sqld target) and arrives here as two defines. The
// fallbacks below cannot pass for a version, as in dottalk/version.hpp.
#include <string>

#include "dottalk/version.hpp"

#ifndef X64BASE_SQLD_VERSION
#define X64BASE_SQLD_VERSION "0.0-unconfigured"
#endif
#ifndef X64BASE_SQLD_MATURITY
#define X64BASE_SQLD_MATURITY "unconfigured"
#endif

namespace sqld {

// "alpha 1.a": the engine's rendering rule applied to the server's own pair.
inline std::string version_label() {
    return dottalk::version::release_label_of(X64BASE_SQLD_VERSION, X64BASE_SQLD_MATURITY);
}

// What WELCOME carries and the log shows: "alpha 1.a (1.0.0)".
inline std::string version_text() {
    return version_label() + " (" + X64BASE_SQLD_VERSION + ")";
}

// --version: the server, then the engine compiled into it and its commit.
inline std::string version_banner() {
    return "x64base_sqld " + version_text() + "; engine " + dottalk::version::display_version();
}

}  // namespace sqld
