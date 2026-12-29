// @dottalk.file v1
// subsystem: sqld
// layer: header
// owns: one x64base_sqld connection: the XWP 1.0 conversation over one x64odbc::Session
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
#pragma once

#include "sqld_config.hpp"
#include "xwp/xwp_net.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace sqld {
namespace net = xwp::net;

struct WorkerOptions {
    std::uint32_t session_id = 0;
    std::uint64_t cancel_key = 0;
    bool at_capacity = false;   // the listener is full: answer 53300 after HELLO
    bool log_sql = false;       // --log-sql: statement text in the log (off by default)
    std::string peer;           // client address, for the log
    std::function<bool()> stopping;   // true once the listener asked workers to stop
};

// Exit codes the listener reads (it never parses the protocol itself).
inline constexpr int kExitOk = 0;
inline constexpr int kExitAuthFailed = 28;   // counted by the listener's rate limit
inline constexpr int kExitProtocol = 8;
inline constexpr int kExitError = 1;
inline constexpr int kExitHardStop = 57;      // a statement ran on past its time limit (9m)

// Serves one connection to its end. The caller owns `s` and closes it after.
int run_worker(net::Socket s, const Config& cfg, const WorkerOptions& opt);

// One log line (contract section 7): time, pid, then the caller's fields. Appends to
// cfg.log, or stderr when no log is configured. Never row data or tokens.
void log_line(const Config& cfg, const std::string& fields);

}  // namespace sqld
