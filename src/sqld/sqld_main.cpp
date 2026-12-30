// @dottalk.file v1
// subsystem: sqld
// layer: source
// owns: x64base_sqld entry point: the listener and the worker hand-off (process per connection)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// Contract S section 2.3 (ruling S-a). The listener accepts, enforces max_connections and
// the failed-AUTH rate limit, and hands each socket to a fresh worker process. It never
// parses the protocol: a worker started with --at-capacity answers 53300 itself.
//
//   x64base_sqld --config <sqld.json> [--log-sql]          listener
//   x64base_sqld --version                                 prints the version and exits
//   x64base_sqld --worker --config <...> --fd 3 ...        worker (Linux, started by the listener)
//   x64base_sqld --worker --config <...> --pipe <h> ...    worker (Windows, started by the listener)
#include "sqld_config.hpp"
#include "xwp/xwp_net.hpp"
#include "sqld_worker.hpp"
#include "sqld_version.hpp"
#include "cli/run_profile.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <map>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <fcntl.h>
#  include <sys/types.h>
#  include <sys/wait.h>
#  include <unistd.h>
#  ifdef __APPLE__
#    include <mach-o/dyld.h>
#  endif
#endif

namespace {

using namespace sqld;
using Clock = std::chrono::steady_clock;

std::atomic<bool> g_stop{false};

struct Args {
    bool worker = false;
    bool log_sql = false;
    bool at_capacity = false;
    std::string config;
    int fd = -1;
    std::string pipe;
    std::uint32_t session = 0;
    std::string peer;
};

bool parse_args(int argc, char** argv, Args& a, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (k == "--worker") a.worker = true;
        else if (k == "--log-sql") a.log_sql = true;
        else if (k == "--at-capacity") a.at_capacity = true;
        else if (k == "--config") a.config = next();
        else if (k == "--fd") a.fd = std::atoi(next().c_str());
        else if (k == "--pipe") a.pipe = next();
        else if (k == "--session") a.session = static_cast<std::uint32_t>(std::strtoul(next().c_str(), nullptr, 10));
        else if (k == "--peer") a.peer = next();
        else { error = "unknown argument " + k; return false; }
    }
    if (a.config.empty()) { error = "--config <sqld.json> is required"; return false; }
    return true;
}

// The listener's failed-AUTH limit (contract 4.2): 5 failures a minute from one address,
// then that address is refused for 60 s.
struct RateLimit {
    std::map<std::string, std::deque<Clock::time_point>> fails;
    std::map<std::string, Clock::time_point> blocked_until;
    void failed(const std::string& peer) {
        auto& q = fails[peer];
        const auto now = Clock::now();
        q.push_back(now);
        while (!q.empty() && now - q.front() > std::chrono::seconds(60)) q.pop_front();
        if (q.size() >= 5) { blocked_until[peer] = now + std::chrono::seconds(60); q.clear(); }
    }
    bool blocked(const std::string& peer) {
        const auto it = blocked_until.find(peer);
        if (it == blocked_until.end()) return false;
        if (Clock::now() >= it->second) { blocked_until.erase(it); return false; }
        return true;
    }
};

std::uint64_t random_key() {
    std::random_device rd;
    return (static_cast<std::uint64_t>(rd()) << 32) ^ rd();
}

std::string peer_of(const sockaddr_in& a) {
    char buf[INET_ADDRSTRLEN] = {};
    ::inet_ntop(AF_INET, &a.sin_addr, buf, sizeof buf);
    return buf;
}

net::Socket open_listener(const Config& cfg, std::string& error) {
    net::Socket l = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (l == net::kInvalid) { error = "socket() failed"; return l; }
    int one = 1;
#ifdef _WIN32
    // As dottalk_bbsd: SO_REUSEADDR on Windows lets a second process co-bind the port;
    // SO_EXCLUSIVEADDRUSE makes a second instance fail loudly instead.
    ::setsockopt(l, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&one), sizeof one);
    ::SetHandleInformation(reinterpret_cast<HANDLE>(l), HANDLE_FLAG_INHERIT, 0);
#else
    ::setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    ::fcntl(l, F_SETFD, FD_CLOEXEC);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(cfg.port);
    const std::string host = cfg.host == "localhost" ? "127.0.0.1" : cfg.host;
    if (::inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) {
        error = "listen.host " + cfg.host + " is not an IPv4 loopback address (J1 binds IPv4 only)";
        net::close_socket(l);
        return net::kInvalid;
    }
    if (::bind(l, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(l, 64) != 0) {
        error = "cannot listen on " + host + ":" + std::to_string(cfg.port) + " (in use?)";
        net::close_socket(l);
        return net::kInvalid;
    }
    return l;
}

#ifdef _WIN32
// ------------------------------------------------------------------ Windows

BOOL WINAPI on_console(DWORD) { g_stop = true; return TRUE; }

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::wstring quote(const std::wstring& s) { return L"\"" + s + L"\""; }

// Named event the workers watch to see a shutdown (a worker has no console signal).
std::wstring stop_event_name(DWORD listener_pid) {
    return L"Local\\x64base_sqld_stop_" + std::to_wstring(listener_pid);
}

// Named event that asks the LISTENER to stop (contract 7, start_sqld.ps1 stop). A
// detached listener has no console, so Ctrl-C cannot reach it; setting this event is
// the graceful stop, and Stop-Process stays the fallback.
std::wstring quit_event_name(DWORD listener_pid) {
    return L"Local\\x64base_sqld_quit_" + std::to_wstring(listener_pid);
}

struct Child { HANDLE process; std::string peer; std::uint32_t session; };

// Contract 2.3: create the worker suspended, duplicate the socket into it with
// WSADuplicateSocketW, pass the protocol info over an anonymous pipe, resume it.
bool spawn_worker(net::Socket conn, const Args& a, const std::string& peer, std::uint32_t session,
                  std::uint64_t key, bool at_capacity, Child& out) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!::CreatePipe(&rd, &wr, &sa, 0)) return false;
    ::SetHandleInformation(wr, HANDLE_FLAG_INHERIT, 0);

    wchar_t self[MAX_PATH];
    ::GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring cmd = quote(self) + L" --worker --config " + quote(widen(a.config)) +
                       L" --pipe " + std::to_wstring(reinterpret_cast<std::uintptr_t>(rd)) +
                       L" --session " + std::to_wstring(session) + L" --peer " + widen(peer);
    if (at_capacity) cmd += L" --at-capacity";
    if (a.log_sql) cmd += L" --log-sql";

    // Only the pipe's read end is inherited (never the listening socket).
    SIZE_T size = 0;
    ::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<unsigned char> buf(size);
    auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buf.data());
    ::InitializeProcThreadAttributeList(list, 1, 0, &size);
    ::UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &rd, sizeof rd, nullptr, nullptr);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    si.lpAttributeList = list;
    PROCESS_INFORMATION pi{};
    // The cancel key goes by environment, not the command line (process lists show it).
    const std::wstring keyvar = std::to_wstring(key);
    ::SetEnvironmentVariableW(L"X64BASE_SQLD_CANCEL_KEY", keyvar.c_str());
    const BOOL ok = ::CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                                     CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                                     &si.StartupInfo, &pi);
    ::SetEnvironmentVariableW(L"X64BASE_SQLD_CANCEL_KEY", nullptr);
    ::DeleteProcThreadAttributeList(list);
    ::CloseHandle(rd);
    if (!ok) { ::CloseHandle(wr); return false; }

    WSAPROTOCOL_INFOW info{};
    bool handed = ::WSADuplicateSocketW(conn, pi.dwProcessId, &info) == 0;
    DWORD written = 0;
    handed = handed && ::WriteFile(wr, &info, sizeof info, &written, nullptr) && written == sizeof info;
    ::CloseHandle(wr);
    if (!handed) {
        ::TerminateProcess(pi.hProcess, 1);
        ::CloseHandle(pi.hThread);
        ::CloseHandle(pi.hProcess);
        return false;
    }
    ::ResumeThread(pi.hThread);
    ::CloseHandle(pi.hThread);
    out = Child{pi.hProcess, peer, session};
    return true;
}

net::Socket worker_socket(const Args& a) {
    HANDLE rd = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(std::strtoull(a.pipe.c_str(), nullptr, 10)));
    WSAPROTOCOL_INFOW info{};
    DWORD got = 0;
    const bool ok = ::ReadFile(rd, &info, sizeof info, &got, nullptr) && got == sizeof info;
    ::CloseHandle(rd);
    if (!ok) return net::kInvalid;
    return ::WSASocketW(FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, &info, 0, 0);
}

int run_listener(const Config& cfg, const Args& a) {
    net::Startup wsa;
    ::SetConsoleCtrlHandler(on_console, TRUE);
    HANDLE stop_event = ::CreateEventW(nullptr, TRUE, FALSE, stop_event_name(::GetCurrentProcessId()).c_str());
    HANDLE quit_event = ::CreateEventW(nullptr, TRUE, FALSE, quit_event_name(::GetCurrentProcessId()).c_str());
    std::string error;
    const net::Socket l = open_listener(cfg, error);
    if (l == net::kInvalid) { std::cerr << "x64base_sqld: " << error << "\n"; return 1; }
    log_line(cfg, "event=listen version=" X64BASE_SQLD_VERSION " maturity=" X64BASE_SQLD_MATURITY " addr=" + cfg.host + ":" + std::to_string(cfg.port) +
                      " max_connections=" + std::to_string(cfg.max_connections) + " config=" + cfg.source.string());
    std::vector<Child> children;
    RateLimit limit;
    std::uint32_t next_session = 1;
    auto reap = [&] {
        for (auto it = children.begin(); it != children.end();) {
            if (::WaitForSingleObject(it->process, 0) == WAIT_OBJECT_0) {
                DWORD code = 0;
                ::GetExitCodeProcess(it->process, &code);
                if (code == static_cast<DWORD>(kExitAuthFailed)) limit.failed(it->peer);
                log_line(cfg, "session=" + std::to_string(it->session) + " event=worker_exit code=" + std::to_string(code));
                ::CloseHandle(it->process);
                it = children.erase(it);
            } else ++it;
        }
    };
    while (!g_stop) {
        reap();
        if (quit_event && ::WaitForSingleObject(quit_event, 0) == WAIT_OBJECT_0) {
            log_line(cfg, "event=quit_requested");
            break;
        }
        if (!net::wait_readable(l, 500)) continue;
        sockaddr_in from{}; int len = sizeof from;
        const net::Socket c = ::accept(l, reinterpret_cast<sockaddr*>(&from), &len);
        if (c == net::kInvalid) continue;
        const std::string peer = peer_of(from);
        if (limit.blocked(peer)) {
            log_line(cfg, "peer=" + peer + " event=refused reason=auth_rate_limit");
            net::close_socket(c);
            continue;
        }
        const bool full = static_cast<int>(children.size()) >= cfg.max_connections;
        Child child{};
        const std::uint32_t session = next_session++;
        if (spawn_worker(c, a, peer, session, random_key(), full, child)) {
            log_line(cfg, "session=" + std::to_string(session) + " peer=" + peer + " event=connect");
            children.push_back(child);
        } else {
            log_line(cfg, "peer=" + peer + " event=spawn_failed");
        }
        net::close_socket(c);
    }
    net::close_socket(l);
    ::SetEvent(stop_event);
    log_line(cfg, "event=stopping workers=" + std::to_string(children.size()));
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    while (!children.empty() && Clock::now() < deadline) { reap(); ::Sleep(100); }
    for (auto& ch : children) { ::TerminateProcess(ch.process, 1); ::CloseHandle(ch.process); }
    ::CloseHandle(stop_event);
    if (quit_event) ::CloseHandle(quit_event);
    log_line(cfg, "event=stopped");
    return 0;
}

int run_worker_main(const Config& cfg, const Args& a) {
    net::Startup wsa;
    const net::Socket s = worker_socket(a);
    if (s == net::kInvalid) return kExitError;
    WorkerOptions opt;
    opt.session_id = a.session;
    if (const char* k = std::getenv("X64BASE_SQLD_CANCEL_KEY")) opt.cancel_key = std::strtoull(k, nullptr, 10);
    opt.at_capacity = a.at_capacity;
    opt.log_sql = a.log_sql;
    opt.peer = a.peer;
    // The listener's stop event is named after its pid, which it puts in the
    // environment every worker inherits.
    DWORD parent = 0;
    HANDLE stop = nullptr;
    if (const char* p = std::getenv("X64BASE_SQLD_LISTENER_PID")) parent = static_cast<DWORD>(std::strtoul(p, nullptr, 10));
    if (parent) stop = ::OpenEventW(SYNCHRONIZE, FALSE, stop_event_name(parent).c_str());
    opt.stopping = [stop] { return stop && ::WaitForSingleObject(stop, 0) == WAIT_OBJECT_0; };
    const int code = run_worker(s, cfg, opt);
    ::shutdown(s, SD_BOTH);
    net::close_socket(s);
    if (stop) ::CloseHandle(stop);
    return code;
}

#else
// ------------------------------------------------------------------ POSIX

constexpr int kWorkerFd = 3;
std::atomic<bool> g_worker_stop{false};

void on_stop(int) { g_stop = true; }
void on_worker_stop(int) { g_worker_stop = true; }

std::string self_exe() {
    char buf[4096];
#ifdef __APPLE__
    std::uint32_t size = sizeof buf;
    return ::_NSGetExecutablePath(buf, &size) == 0 ? buf : std::string{};
#else
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return {};
    buf[n] = 0;
    return buf;
#endif
}

struct Child { std::string peer; std::uint32_t session; };

// Contract 2.3: fork, then exec the worker binary with the socket on a fixed descriptor
// (fork+exec, not bare fork, so the worker starts with clean engine state).
pid_t spawn_worker(int conn, const Args& a, const std::string& exe, const std::string& peer,
                   std::uint32_t session, std::uint64_t key, bool at_capacity) {
    const pid_t pid = ::fork();
    if (pid != 0) return pid;
    if (conn != kWorkerFd) { ::dup2(conn, kWorkerFd); ::close(conn); }
    else ::fcntl(kWorkerFd, F_SETFD, 0);
    ::signal(SIGTERM, SIG_DFL);
    ::signal(SIGINT, SIG_DFL);
    ::setenv("X64BASE_SQLD_CANCEL_KEY", std::to_string(key).c_str(), 1);
    std::vector<std::string> args = {"x64base_sqld", "--worker", "--config", a.config, "--fd", std::to_string(kWorkerFd),
                                     "--session", std::to_string(session), "--peer", peer};
    if (at_capacity) args.push_back("--at-capacity");
    if (a.log_sql) args.push_back("--log-sql");
    std::vector<char*> argv;
    for (auto& s : args) argv.push_back(s.data());
    argv.push_back(nullptr);
    ::execv(exe.c_str(), argv.data());
    ::_exit(127);
}

int run_listener(const Config& cfg, const Args& a) {
    struct sigaction sa{};
    sa.sa_handler = on_stop;
    ::sigaction(SIGTERM, &sa, nullptr);
    ::sigaction(SIGINT, &sa, nullptr);
    ::signal(SIGPIPE, SIG_IGN);
    const std::string exe = self_exe();
    if (exe.empty()) { std::cerr << "x64base_sqld: cannot find its own executable\n"; return 1; }
    std::string error;
    const net::Socket l = open_listener(cfg, error);
    if (l == net::kInvalid) { std::cerr << "x64base_sqld: " << error << "\n"; return 1; }
    log_line(cfg, "event=listen version=" X64BASE_SQLD_VERSION " maturity=" X64BASE_SQLD_MATURITY " addr=" + cfg.host + ":" + std::to_string(cfg.port) +
                      " max_connections=" + std::to_string(cfg.max_connections) + " config=" + cfg.source.string());
    std::map<pid_t, Child> children;
    RateLimit limit;
    std::uint32_t next_session = 1;
    auto reap = [&] {
        int status = 0;
        pid_t p;
        while ((p = ::waitpid(-1, &status, WNOHANG)) > 0) {
            const auto it = children.find(p);
            if (it == children.end()) continue;
            const int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
            if (code == kExitAuthFailed) limit.failed(it->second.peer);
            log_line(cfg, "session=" + std::to_string(it->second.session) + " event=worker_exit code=" + std::to_string(code));
            children.erase(it);
        }
    };
    while (!g_stop) {
        reap();
        if (!net::wait_readable(l, 500)) continue;
        sockaddr_in from{}; socklen_t len = sizeof from;
        const int c = ::accept(l, reinterpret_cast<sockaddr*>(&from), &len);
        if (c < 0) continue;
        const std::string peer = peer_of(from);
        if (limit.blocked(peer)) {
            log_line(cfg, "peer=" + peer + " event=refused reason=auth_rate_limit");
            ::close(c);
            continue;
        }
        const bool full = static_cast<int>(children.size()) >= cfg.max_connections;
        const std::uint32_t session = next_session++;
        const pid_t pid = spawn_worker(c, a, exe, peer, session, random_key(), full);
        ::close(c);
        if (pid < 0) { log_line(cfg, "peer=" + peer + " event=spawn_failed"); continue; }
        log_line(cfg, "session=" + std::to_string(session) + " peer=" + peer + " event=connect worker=" + std::to_string(pid));
        children[pid] = Child{peer, session};
    }
    ::close(l);
    log_line(cfg, "event=stopping workers=" + std::to_string(children.size()));
    for (const auto& [pid, ch] : children) ::kill(pid, SIGTERM);
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    while (!children.empty() && Clock::now() < deadline) {
        reap();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    for (const auto& [pid, ch] : children) ::kill(pid, SIGKILL);
    reap();
    log_line(cfg, "event=stopped");
    return 0;
}

int run_worker_main(const Config& cfg, const Args& a) {
    struct sigaction sa{};
    sa.sa_handler = on_worker_stop;
    ::sigaction(SIGTERM, &sa, nullptr);
    ::signal(SIGPIPE, SIG_IGN);
    const int s = a.fd >= 0 ? a.fd : kWorkerFd;
    WorkerOptions opt;
    opt.session_id = a.session;
    if (const char* k = std::getenv("X64BASE_SQLD_CANCEL_KEY")) opt.cancel_key = std::strtoull(k, nullptr, 10);
    ::unsetenv("X64BASE_SQLD_CANCEL_KEY");
    opt.at_capacity = a.at_capacity;
    opt.log_sql = a.log_sql;
    opt.peer = a.peer;
    opt.stopping = [] { return g_worker_stop.load(); };
    // Engine chatter on stdout belongs to this worker (contract 3): keep it beside the log.
    if (!cfg.log.empty()) {
        const std::string engine = cfg.log.string() + ".engine";
        const int fd = ::open(engine.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0640);
        if (fd >= 0) { ::dup2(fd, 1); ::close(fd); }
    }
    const int code = run_worker(s, cfg, opt);
    ::shutdown(s, SHUT_RDWR);
    ::close(s);
    return code;
}
#endif

}  // namespace

int main(int argc, char** argv) {
    cli::run_profile::declare_server();
    if (argc == 2 && (std::string(argv[1]) == "--version" || std::string(argv[1]) == "-V")) {
        std::cout << sqld::version_banner() << "\n";
        return 0;
    }
    Args a;
    std::string error;
    if (!parse_args(argc, argv, a, error)) {
        std::cerr << "x64base_sqld: " << error << "\n"
                  << "usage: x64base_sqld --config <sqld.json> [--log-sql] | --version\n";
        return 2;
    }
    Config cfg;
    if (!load_config(a.config, cfg, error)) {
        std::cerr << "x64base_sqld: " << error << "\n";
        return 2;
    }
    if (a.worker) return run_worker_main(cfg, a);
#ifdef _WIN32
    ::SetEnvironmentVariableW(L"X64BASE_SQLD_LISTENER_PID", std::to_wstring(::GetCurrentProcessId()).c_str());
#endif
    return run_listener(cfg, a);
}
