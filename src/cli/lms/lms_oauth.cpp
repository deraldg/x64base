// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: cli::lms::oauth
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental
//
// AIF-198 C4: RFC 8252 loopback listener + RFC 7636 PKCE. See lms_oauth.hpp.
// The socket code follows src/bbs/bbs_server.cpp (Winsock / POSIX split).

#include "cli/lms/lms_oauth.hpp"

#include "security/sha256.hpp"
#include "security/token_crypto.hpp"

#include <chrono>
#include <cstring>
#include <sstream>
#include <vector>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  pragma comment(lib, "ws2_32.lib")
using socket_t = SOCKET;
static const socket_t kBadSock = INVALID_SOCKET;
static int sock_close(socket_t s) { return ::closesocket(s); }
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
using socket_t = int;
static const socket_t kBadSock = -1;
static int sock_close(socket_t s) { return ::close(s); }
#endif

namespace cli::lms::oauth {

namespace {

socket_t as_sock(long long v) { return static_cast<socket_t>(v); }

constexpr std::size_t kMaxRequest = 16 * 1024;

int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool send_all(socket_t s, const std::string& data)
{
    std::size_t off = 0;
    while (off < data.size()) {
#ifdef _WIN32
        const int n = ::send(s, data.data() + off, static_cast<int>(data.size() - off), 0);
#else
        const auto n = ::send(s, data.data() + off, data.size() - off, MSG_NOSIGNAL);
#endif
        if (n <= 0) return false;
        off += static_cast<std::size_t>(n);
    }
    return true;
}

// Waits until `s` is readable or `ms` passes. 1 ready, 0 timeout, -1 error.
int wait_readable(socket_t s, int ms)
{
    fd_set rd;
    FD_ZERO(&rd);
    FD_SET(s, &rd);
    timeval tv{ms / 1000, (ms % 1000) * 1000};
#ifdef _WIN32
    return ::select(0, &rd, nullptr, nullptr, &tv);
#else
    return ::select(s + 1, &rd, nullptr, nullptr, &tv);
#endif
}

void answer(socket_t c, int status, const char* reason, const std::string& html)
{
    std::ostringstream h;
    h << "HTTP/1.1 " << status << " " << reason << "\r\n"
      << "Content-Type: text/html; charset=utf-8\r\n"
      << "Cache-Control: no-store\r\n"
      << "Referrer-Policy: no-referrer\r\n"
      << "X-Content-Type-Options: nosniff\r\n"
      << "Content-Security-Policy: default-src 'none'\r\n"
      << "Connection: close\r\n"
      << "Content-Length: " << html.size() << "\r\n\r\n"
      << html;
    send_all(c, h.str());
}

} // namespace

std::string b64url(const unsigned char* data, std::size_t n)
{
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    out.reserve((n * 4 + 2) / 3);
    std::size_t i = 0;
    for (; i + 2 < n; i += 3) {
        const unsigned v = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
        out += k[(v >> 18) & 63]; out += k[(v >> 12) & 63]; out += k[(v >> 6) & 63]; out += k[v & 63];
    }
    if (n - i == 1) {
        const unsigned v = data[i] << 16;
        out += k[(v >> 18) & 63]; out += k[(v >> 12) & 63];
    } else if (n - i == 2) {
        const unsigned v = (data[i] << 16) | (data[i + 1] << 8);
        out += k[(v >> 18) & 63]; out += k[(v >> 12) & 63]; out += k[(v >> 6) & 63];
    }
    return out;
}

std::string random_b64url(std::size_t nbytes)
{
    std::vector<std::uint8_t> r = dottalk::security::secure_random_bytes(nbytes);
    std::string out = b64url(r.data(), r.size());
    std::fill(r.begin(), r.end(), 0);
    return out;
}

std::string pkce_verifier() { return random_b64url(32); }

std::string pkce_challenge_s256(const std::string& verifier)
{
    dottalk::security::Sha256 h;
    h.update(verifier);
    const auto d = h.digest();
    return b64url(d.data(), d.size());
}

bool same_secret(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

std::string percent_decode(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') { out += ' '; continue; }
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
            out += static_cast<char>(hex(s[i + 1]) * 16 + hex(s[i + 2]));
            i += 2;
            continue;
        }
        out += s[i];
    }
    return out;
}

std::map<std::string, std::string> parse_query(const std::string& q)
{
    std::map<std::string, std::string> out;
    std::size_t start = 0;
    while (start <= q.size()) {
        std::size_t amp = q.find('&', start);
        if (amp == std::string::npos) amp = q.size();
        const std::string part = q.substr(start, amp - start);
        if (!part.empty()) {
            const auto eq = part.find('=');
            if (eq == std::string::npos) out[percent_decode(part)] = "";
            else out[percent_decode(part.substr(0, eq))] = percent_decode(part.substr(eq + 1));
        }
        start = amp + 1;
    }
    return out;
}

LoopbackListener::~LoopbackListener()
{
    if (sock_ != -1) sock_close(as_sock(sock_));
#ifdef _WIN32
    if (net_up_) WSACleanup();
#endif
}

bool LoopbackListener::open(unsigned port, std::string& err)
{
#ifdef _WIN32
    WSADATA w{};
    if (WSAStartup(MAKEWORD(2, 2), &w) != 0) { err = "WSAStartup failed"; return false; }
    net_up_ = true;
#endif
    socket_t s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kBadSock) { err = "cannot create a socket"; return false; }
#ifdef _WIN32
    // Without this another program could bind the same port and steal the code.
    BOOL excl = TRUE;
    ::setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof excl);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<unsigned short>(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(s, 4) != 0) {
        sock_close(s);
        err = "cannot listen on 127.0.0.1:" + std::to_string(port) +
              (port ? " (is another program using it?)" : "");
        return false;
    }
    socklen_t len = sizeof a;
    ::getsockname(s, reinterpret_cast<sockaddr*>(&a), &len);
    port_ = ntohs(a.sin_port);
    sock_ = static_cast<long long>(s);
    return true;
}

bool LoopbackListener::wait(const std::string& path, int timeout_s, std::map<std::string, std::string>& query,
                            const std::string& page, std::string& err)
{
    if (sock_ == -1) { err = "the listener is not open"; return false; }
    const socket_t ls = as_sock(sock_);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeout_s);
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                              deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) { err = "no answer from the browser within " + std::to_string(timeout_s) + " seconds"; return false; }
        const int r = wait_readable(ls, static_cast<int>(left < 1000 ? left : 1000));
        if (r < 0) { err = "the listener failed while waiting"; return false; }
        if (r == 0) continue;
        socket_t c = ::accept(ls, nullptr, nullptr);
        if (c == kBadSock) continue;

        // Read the request head (the browser sends no body on a GET).
        std::string req;
        char buf[2048];
        bool head_done = false;
        while (req.size() < kMaxRequest) {
            if (wait_readable(c, 5000) <= 0) break;
#ifdef _WIN32
            const int n = ::recv(c, buf, static_cast<int>(sizeof buf), 0);
#else
            const auto n = ::recv(c, buf, sizeof buf, 0);
#endif
            if (n <= 0) break;
            req.append(buf, static_cast<std::size_t>(n));
            if (req.find("\r\n\r\n") != std::string::npos) { head_done = true; break; }
        }
        std::string method, target;
        {
            std::istringstream line(req.substr(0, req.find("\r\n")));
            line >> method >> target;
        }
        const auto qpos = target.find('?');
        const std::string tpath = target.substr(0, qpos);
        if (!head_done || method != "GET" || tpath != path) {
            answer(c, 404, "Not Found", "<!doctype html><title>Not found</title><p>Not found.</p>");
            sock_close(c);
            continue;
        }
        query = parse_query(qpos == std::string::npos ? std::string() : target.substr(qpos + 1));
        answer(c, 200, "OK", page);
        sock_close(c);
        std::fill(req.begin(), req.end(), '\0');
        std::fill(target.begin(), target.end(), '\0');
        return true;
    }
}

} // namespace cli::lms::oauth
