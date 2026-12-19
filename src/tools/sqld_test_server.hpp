// @dottalk.file v1
// subsystem: sqld
// layer: test
// owns: test support for programs that start a scratch x64base_sqld (free loopback port, the server process)
// project: project.x64base.odbc
// lane: AIF-196
// owner: member.derald
// status: experimental
//
// Moved out of sqld_smoke.cpp (metadata viewer M5b, DQ-0095) so the Workbench
// metadata server test starts the server the same way. Header-only.
#pragma once
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>

#include "xwp/xwp_net.hpp"

#ifdef _WIN32
#  include <windows.h>
#else
#  include <csignal>
#  include <sys/wait.h>
#  include <unistd.h>
#endif

namespace sqldtest {

namespace fs = std::filesystem;
using namespace std::chrono_literals;
using xwp::net::Socket;

inline std::uint16_t free_port() {
    xwp::net::Startup wsa;
    Socket s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = 0;
    ::inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    ::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
#ifdef _WIN32
    int len = sizeof a;
#else
    socklen_t len = sizeof a;
#endif
    ::getsockname(s, reinterpret_cast<sockaddr*>(&a), &len);
    const std::uint16_t port = ntohs(a.sin_port);
    xwp::net::close_socket(s);
    return port;
}

inline bool listening(std::uint16_t port, int tries = 100) {
    for (int i = 0; i < tries; ++i) {
        std::this_thread::sleep_for(100ms);
        const Socket s = xwp::net::connect_tcp("127.0.0.1", port);
        if (s != xwp::net::kInvalid) { xwp::net::close_socket(s); return true; }
    }
    return false;
}

struct Server {
#ifdef _WIN32
    PROCESS_INFORMATION pi{};
#else
    pid_t pid = -1;
#endif
    bool start(const std::string& exe, const fs::path& config, const fs::path& out) {
#ifdef _WIN32
        std::string cmd = "\"" + exe + "\" --config \"" + config.string() + "\"";
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE log = ::CreateFileA(out.string().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        STARTUPINFOA si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = log; si.hStdError = log; si.hStdInput = nullptr;
        const BOOL ok = ::CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NEW_PROCESS_GROUP,
                                         nullptr, nullptr, &si, &pi);
        ::CloseHandle(log);
        return ok != 0;
#else
        pid = ::fork();
        if (pid == 0) {
            FILE* f = std::freopen(out.string().c_str(), "w", stderr);
            (void)f;
            ::execl(exe.c_str(), "x64base_sqld", "--config", config.string().c_str(), static_cast<char*>(nullptr));
            ::_exit(127);
        }
        return pid > 0;
#endif
    }
    bool running() {
#ifdef _WIN32
        return ::WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT;
#else
        int st = 0;
        return ::waitpid(pid, &st, WNOHANG) == 0;
#endif
    }
    void stop() {
#ifdef _WIN32
        // CTRL_BREAK to its own process group: the listener's console handler stops it.
        ::GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, pi.dwProcessId);
        if (::WaitForSingleObject(pi.hProcess, 15000) != WAIT_OBJECT_0) ::TerminateProcess(pi.hProcess, 1);
        ::CloseHandle(pi.hThread); ::CloseHandle(pi.hProcess);
#else
        ::kill(pid, SIGTERM);
        for (int i = 0; i < 150; ++i) {
            int st = 0;
            if (::waitpid(pid, &st, WNOHANG) == pid) return;
            std::this_thread::sleep_for(100ms);
        }
        ::kill(pid, SIGKILL);
        int st = 0; ::waitpid(pid, &st, 0);
#endif
    }
};

}  // namespace sqldtest
