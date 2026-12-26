// @dottalk.file v1
// subsystem: sqld
// layer: header
// owns: XWP socket primitives shared by x64base_sqld, its clients and tests (Windows + POSIX)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// One socket handle type, blocking reads with a timeout, and whole-frame I/O on top of
// include/xwp/xwp.hpp. Header only, so the smoke client needs nothing but this and the
// codec.
#pragma once

#include "xwp/xwp.hpp"

#include <cstdint>
#include <optional>
#include <string>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <cerrno>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <poll.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

namespace xwp::net {

#ifdef _WIN32
using Socket = SOCKET;
inline constexpr Socket kInvalid = INVALID_SOCKET;
inline void close_socket(Socket s) { if (s != kInvalid) ::closesocket(s); }
struct Startup {
    Startup() { WSADATA d; ::WSAStartup(MAKEWORD(2, 2), &d); }
    ~Startup() { ::WSACleanup(); }
};
#else
using Socket = int;
inline constexpr Socket kInvalid = -1;
inline void close_socket(Socket s) { if (s != kInvalid) ::close(s); }
struct Startup {};
#endif

// Waits up to timeout_ms (negative = forever) for the socket to be readable.
// Returns false on timeout.
inline bool wait_readable(Socket s, int timeout_ms) {
#ifdef _WIN32
    WSAPOLLFD p{}; p.fd = s; p.events = POLLRDNORM;
    const int r = ::WSAPoll(&p, 1, timeout_ms);
#else
    pollfd p{}; p.fd = s; p.events = POLLIN;
    int r;
    do { r = ::poll(&p, 1, timeout_ms); } while (r < 0 && errno == EINTR);
#endif
    return r > 0;
}

enum class ReadStatus { Ok, Closed, Timeout };

// Reads exactly n bytes. The timeout applies to the wait for the FIRST byte only; once a
// frame has started, its bytes are read with a fixed 30 s limit, so a slow peer cannot
// hold a worker forever in the middle of a frame.
inline ReadStatus read_exact(Socket s, std::uint8_t* out, std::size_t n, int first_timeout_ms) {
    std::size_t got = 0;
    bool first = true;
    while (got < n) {
        if (!wait_readable(s, first ? first_timeout_ms : 30000)) return first ? ReadStatus::Timeout : ReadStatus::Closed;
        first = false;
#ifdef _WIN32
        const int r = ::recv(s, reinterpret_cast<char*>(out + got), static_cast<int>(n - got), 0);
#else
        ssize_t r;
        do { r = ::recv(s, out + got, n - got, 0); } while (r < 0 && errno == EINTR);
#endif
        if (r <= 0) return ReadStatus::Closed;
        got += static_cast<std::size_t>(r);
    }
    return ReadStatus::Ok;
}

inline bool write_all(Socket s, const std::uint8_t* p, std::size_t n) {
    std::size_t sent = 0;
    while (sent < n) {
#ifdef _WIN32
        const int r = ::send(s, reinterpret_cast<const char*>(p + sent), static_cast<int>(n - sent), 0);
#elif defined(MSG_NOSIGNAL)
        ssize_t r;
        do { r = ::send(s, p + sent, n - sent, MSG_NOSIGNAL); } while (r < 0 && errno == EINTR);
#else
        ssize_t r;
        do { r = ::send(s, p + sent, n - sent, 0); } while (r < 0 && errno == EINTR);
#endif
        if (r <= 0) return false;
        sent += static_cast<std::size_t>(r);
    }
    return true;
}

inline bool write_bytes(Socket s, const xwp::Bytes& b) { return write_all(s, b.data(), b.size()); }

template <class M>
bool send_message(Socket s, const M& m) {
    return write_bytes(s, xwp::encode_frame(M::type, m.encode()));
}

// Reads one whole frame. nullopt on close or timeout (status says which). Throws
// xwp::ProtocolError on a bad length.
inline std::optional<xwp::Frame> read_frame(Socket s, int first_timeout_ms, ReadStatus& status) {
    std::uint8_t header[5];
    status = read_exact(s, header, 5, first_timeout_ms);
    if (status != ReadStatus::Ok) return std::nullopt;
    const std::uint32_t plen = xwp::frame_payload_length(header);
    xwp::Frame f;
    f.type = static_cast<char>(header[0]);
    f.payload.resize(plen);
    if (plen) {
        status = read_exact(s, f.payload.data(), plen, 30000);
        if (status != ReadStatus::Ok) { status = ReadStatus::Closed; return std::nullopt; }
    }
    return f;
}

// Send each frame at once. An answer is several small frames, and without this the
// second waits for the other side to acknowledge the first, 40 ms or more a statement.
inline void no_delay(Socket s) {
    int one = 1;
    ::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof one);
}

// A loopback TCP client connection (the smoke test and future local tools).
inline Socket connect_tcp(const std::string& host, std::uint16_t port) {
    addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) return kInvalid;
    Socket s = ::socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s != kInvalid && ::connect(s, res->ai_addr, static_cast<int>(res->ai_addrlen)) != 0) {
        close_socket(s);
        s = kInvalid;
    }
    ::freeaddrinfo(res);
    if (s != kInvalid) no_delay(s);
    return s;
}

}  // namespace xwp::net
