// @dottalk.file v1
// subsystem: bbs
// layer: library
// owns:
// project: project.x64base.runtime
// lane: AIF-191
// owner: member.derald
// status: candidate

// src/bbs/bbs_client.cpp -- the dottalk_bbsd line-protocol client behind BBS REMOTE.
// Contract in include/bbs/bbs_client.hpp.

#include "bbs/bbs_client.hpp"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  pragma comment(lib, "ws2_32.lib")
   using client_socket_t = SOCKET;
   static const client_socket_t kNoSock = INVALID_SOCKET;
   static void client_close(client_socket_t s) { ::closesocket(s); }
   static constexpr int kClientSendFlags = 0;
#else
#  include <sys/socket.h>
#  include <sys/time.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <unistd.h>
   using client_socket_t = int;
   static const client_socket_t kNoSock = -1;
   static void client_close(client_socket_t s) { ::close(s); }
#  if defined(MSG_NOSIGNAL)
   static constexpr int kClientSendFlags = MSG_NOSIGNAL;
#  else
   static constexpr int kClientSendFlags = 0;
#  endif
#endif

namespace dottalk::bbs {
namespace {

constexpr std::size_t kMaxReplyLine = 64 * 1024;

struct ClientNet {
    bool ok = true;
#if defined(_WIN32)
    ClientNet()  { WSADATA w{}; ok = (WSAStartup(MAKEWORD(2, 2), &w) == 0); }
    ~ClientNet() { if (ok) WSACleanup(); }
#endif
};

void set_timeouts(client_socket_t s, int seconds) {
    if (seconds <= 0) return;
#if defined(_WIN32)
    DWORD ms = static_cast<DWORD>(seconds) * 1000u;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
    timeval tv{}; tv.tv_sec = seconds;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof tv);
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof tv);
#endif
}

bool send_text(client_socket_t s, const std::string& line) {
    const std::string out = line + "\n";
    const char* p = out.data(); std::size_t n = out.size();
    while (n) {
        const int m = ::send(s, p, static_cast<int>(n), kClientSendFlags);
        if (m <= 0) return false;
        p += m; n -= static_cast<std::size_t>(m);
    }
    return true;
}

// Buffered line reader over one socket.
struct LineReader {
    client_socket_t s;
    std::string buf;
    bool next(std::string& line) {
        for (;;) {
            const std::size_t nl = buf.find('\n');
            if (nl != std::string::npos) {
                line = buf.substr(0, nl);
                buf.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                return true;
            }
            if (buf.size() > kMaxReplyLine) return false;
            char chunk[4096];
            const int m = ::recv(s, chunk, sizeof chunk, 0);
            if (m <= 0) return false;
            buf.append(chunk, static_cast<std::size_t>(m));
        }
    }
};

bool read_reply(LineReader& r, WireReply& out) {
    out = WireReply{};
    std::string line;
    for (;;) {
        if (!r.next(line)) return false;
        if (line == ".") break;
        if (line == " .") line = ".";             // the server dot-stuffs a lone "." in CHAT text
        out.lines.push_back(line);
    }
    out.ok = !out.lines.empty() && out.lines.front().rfind("OK", 0) == 0;
    return true;
}

client_socket_t connect_to(const std::string& host, std::uint16_t port, std::string& err) {
    addrinfo hints{}; hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM; hints.ai_protocol = IPPROTO_TCP;
    addrinfo* res = nullptr;
    const std::string svc = std::to_string(port);
    if (::getaddrinfo(host.c_str(), svc.c_str(), &hints, &res) != 0 || !res) {
        err = "cannot resolve '" + host + "' (is Tailscale running and connected?)";
        return kNoSock;
    }
    client_socket_t s = kNoSock;
    for (addrinfo* a = res; a; a = a->ai_next) {
        s = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == kNoSock) continue;
        if (::connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen)) == 0) break;
        client_close(s); s = kNoSock;
    }
    ::freeaddrinfo(res);
    if (s == kNoSock)
        err = "cannot connect to " + host + ":" + svc + " (is the BBS up, and is this machine allowed to reach it?)";
    return s;
}

} // namespace

bool wire_token_ok(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s) if (std::isspace(c) || std::iscntrl(c)) return false;
    return true;
}

bool parse_host_port(const std::string& in, std::string& host, std::uint16_t& port, std::string& err) {
    host.clear(); port = kDefaultBbsPort;
    std::string rest;
    if (!in.empty() && in.front() == '[') {
        const std::size_t close = in.find(']');
        if (close == std::string::npos) { err = "unclosed [ in '" + in + "'"; return false; }
        host = in.substr(1, close - 1);
        rest = in.substr(close + 1);
        if (!rest.empty() && rest.front() != ':') { err = "expected :port after ] in '" + in + "'"; return false; }
        if (!rest.empty()) rest.erase(0, 1);
    } else {
        const std::size_t colon = in.find(':');
        // More than one colon and no brackets: a bare IPv6 address, no port.
        if (colon != std::string::npos && in.find(':', colon + 1) == std::string::npos) {
            host = in.substr(0, colon);
            rest = in.substr(colon + 1);
        } else {
            host = in;
        }
    }
    if (host.empty()) { err = "no host given"; return false; }
    if (!rest.empty()) {
        char* end = nullptr;
        const long p = std::strtol(rest.c_str(), &end, 10);
        if (!end || *end != '\0' || p <= 0 || p > 65535) { err = "bad port '" + rest + "'"; return false; }
        port = static_cast<std::uint16_t>(p);
    }
    return true;
}

bool wire_exchange(const std::string& host, std::uint16_t port, const std::string& first,
                   const std::vector<std::string>& commands, std::vector<WireReply>& replies,
                   std::string& err, int timeout_sec) {
    replies.clear();
    ClientNet net;
    if (!net.ok) { err = "network startup failed"; return false; }
    const client_socket_t s = connect_to(host, port, err);
    if (s == kNoSock) return false;
    set_timeouts(s, timeout_sec);
    LineReader reader{s, {}};

    bool good = send_text(s, first);
    WireReply r;
    if (good) good = read_reply(reader, r);
    if (!good) { err = "the BBS closed the connection before answering"; client_close(s); return false; }
    replies.push_back(r);
    if (r.ok) {
        for (const auto& c : commands) {
            if (!send_text(s, c) || !read_reply(reader, r)) {
                err = "the BBS closed the connection mid-exchange (idle timeout, or it went down)";
                client_close(s); return false;
            }
            replies.push_back(r);
        }
        (void)send_text(s, "QUIT");
    }
    client_close(s);
    return true;
}

} // namespace dottalk::bbs
