// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.local_ai
// lane: AIF-204
// owner: member.derald
// status: experimental

// src/cli/house_ai.cpp -- see include/cli/house_ai.hpp. Moved out of
// cmd_talk.cpp (AIF-192) unchanged, so TALK and the agents share it.

// Sockets first: winsock2.h must come before anything that pulls in windows.h.
#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  pragma comment(lib, "ws2_32.lib")
#else
#  include <sys/socket.h>
#  include <sys/time.h>
#  include <netinet/in.h>
#  include <arpa/inet.h>
#  include <unistd.h>
#endif

#include "cli/house_ai.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

namespace cli::house_ai {

namespace {

constexpr const char* kLoopback = "127.0.0.1";
constexpr int kDefaultPort = 11434;
constexpr std::size_t kMaxResponse = 8u * 1024u * 1024u;

#if defined(_WIN32)
using sock_t = SOCKET;
const sock_t kBadSock = INVALID_SOCKET;
void sock_close(sock_t s) { ::closesocket(s); }
#else
using sock_t = int;
const sock_t kBadSock = -1;
void sock_close(sock_t s) { ::close(s); }
#endif
#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL;   // a dropped server must not kill the shell
#else
constexpr int kSendFlags = 0;
#endif

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct NetUp {
    bool ok = true;
#if defined(_WIN32)
    NetUp()  { WSADATA w{}; ok = (::WSAStartup(MAKEWORD(2, 2), &w) == 0); }
    ~NetUp() { if (ok) ::WSACleanup(); }
#endif
};

void set_timeout(sock_t s, int seconds) {
#if defined(_WIN32)
    DWORD ms = static_cast<DWORD>(seconds) * 1000u;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
    timeval tv{}; tv.tv_sec = seconds;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof tv);
#endif
}

std::string dechunk(const std::string& body) {
    std::string out;
    std::size_t pos = 0;
    while (pos < body.size()) {
        std::size_t eol = body.find("\r\n", pos);
        if (eol == std::string::npos) break;
        const std::size_t len = std::strtoul(body.substr(pos, eol - pos).c_str(), nullptr, 16);
        if (len == 0) break;
        pos = eol + 2;
        if (pos + len > body.size()) { out.append(body, pos, std::string::npos); break; }
        out.append(body, pos, len);
        pos += len + 2;
    }
    return out;
}

} // namespace

int port() {
    if (const char* e = std::getenv("DOTTALK_TALK_PORT")) {
        char* end = nullptr;
        long v = std::strtol(e, &end, 10);
        if (end != e && v > 0 && v < 65536) return static_cast<int>(v);
    }
    return kDefaultPort;
}

std::string endpoint() { return std::string(kLoopback) + ":" + std::to_string(port()); }

std::string default_model() {
    const char* m = std::getenv("DOTTALK_TALK_MODEL");
    return (m && *m) ? std::string(m) : std::string("qwen3:8b");
}

// AIF-187 ruling O-a: local only. Ollama names its hosted models with a cloud
// tag (name:cloud, name:<size>-cloud). Refuse them before any request is sent.
bool is_cloud_model(const std::string& name) {
    const std::string n = lower(name);
    if (n.find(":cloud") != std::string::npos) return true;
    return n.size() >= 6 && n.compare(n.size() - 6, 6, "-cloud") == 0;
}

int http(const std::string& method, const std::string& path, const std::string& payload,
         std::string& body, std::string& err, int timeout_sec) {
    NetUp net;
    if (!net.ok) { err = "network stack did not start"; return 0; }
    sock_t s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kBadSock) { err = "socket() failed"; return 0; }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<std::uint16_t>(port()));
    ::inet_pton(AF_INET, kLoopback, &addr.sin_addr);
    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        sock_close(s);
        err = "no local model server answers on " + endpoint();
        return 0;
    }
    set_timeout(s, timeout_sec);
    std::string req = method + " " + path + " HTTP/1.1\r\n"
                      "Host: " + endpoint() + "\r\n"
                      "Connection: close\r\n";
    if (!payload.empty())
        req += "Content-Type: application/json\r\nContent-Length: " + std::to_string(payload.size()) + "\r\n";
    req += "\r\n" + payload;
    std::size_t sent = 0;
    while (sent < req.size()) {
        const int n = ::send(s, req.data() + sent, static_cast<int>(req.size() - sent), kSendFlags);
        if (n <= 0) { sock_close(s); err = "send to the model server failed"; return 0; }
        sent += static_cast<std::size_t>(n);
    }
    std::string resp;
    char buf[8192];
    for (;;) {
        const int n = ::recv(s, buf, sizeof buf, 0);
        if (n <= 0) break;
        resp.append(buf, static_cast<std::size_t>(n));
        if (resp.size() > kMaxResponse) break;
    }
    sock_close(s);
    if (resp.empty()) { err = "the model server closed the connection without a reply (timeout?)"; return 0; }
    const std::size_t hdr_end = resp.find("\r\n\r\n");
    if (hdr_end == std::string::npos) { err = "malformed reply from the model server"; return 0; }
    const std::string head = resp.substr(0, hdr_end);
    int status = 0;
    {
        std::istringstream hs(head);
        std::string ver;
        hs >> ver >> status;
    }
    body = resp.substr(hdr_end + 4);
    if (lower(head).find("transfer-encoding: chunked") != std::string::npos) body = dechunk(body);
    return status;
}

std::string server_error_text(const std::string& body) {
    try {
        const nlohmann::json j = nlohmann::json::parse(body);
        if (j.contains("error") && j["error"].is_string()) return j["error"].get<std::string>();
    } catch (...) {}
    return body.substr(0, 200);
}

std::string version(int timeout_sec) {
    std::string body, err;
    if (http("GET", "/api/version", std::string(), body, err, timeout_sec) != 200) return std::string();
    try {
        return nlohmann::json::parse(body).value("version", std::string());
    } catch (...) {
        return std::string();
    }
}

} // namespace cli::house_ai
