// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: DOT|TALK
// project: project.x64base.local_ai
// lane: AIF-192
// owner: member.derald
// status: experimental

// src/cli/cmd_talk.cpp
// @dottalk.usage v1
// owner: DOT|TALK
// command: TALK
// category: integration
// status: experimental
// noargs: execute
// effect: mixed
// mutates: none
// usage-access: TALK USAGE
// summary:
//   House AI talk mode at the dot prompt. TALK with no arguments enters a
//   multi-turn conversation with the local model server on this machine and
//   stays there until QUIT or EXIT. TALK <text> asks one question and returns.
//
// usage:
//   TALK                     enter talk mode (prompt talk>); QUIT or EXIT leaves
//   TALK <text>              ask one question, stay at the dot prompt
//   TALK STATUS              model, endpoint, server version, loaded models
//   TALK MODEL               show the model this session uses
//   TALK MODEL <name>        switch the local model for this session
//   TALK CLEAR               forget the conversation so far
//   TALK USAGE               this text (also TALK HELP, TALK ?)
//
// examples:
//   TALK
//   TALK what does SET DELETED ON do?
//   TALK MODEL qwen3:14b
//   TALK STATUS
//
// notes:
//   Owner ruling 2026-12-10 (AIF-192): SET TALK keeps its xBase meaning (command
//   result echo, ON/OFF) and is untouched; TALK is a separate top-level verb.
//   Overloaded words are normal in this house (server, workspace, table).
//   TALK is not CHAT. CHAT is a line of the BBS daemon protocol (Lane 3):
//   single-turn, through the daemon, Ollama generate. TALK runs in the CLI
//   itself with no daemon, keeps the conversation (Ollama chat), and is for the
//   person at the keyboard.
//   Local only: the endpoint is always 127.0.0.1 (port 11434, or
//   DOTTALK_TALK_PORT); a model name that names an Ollama cloud model is
//   refused (AIF-187 ruling O-a, local-only hard rule). Default model
//   qwen3:8b (the GPU-resident tier of the SYSMODEL roster), or
//   DOTTALK_TALK_MODEL; context 8192.
//   AI is optional: with no server running TALK prints one line and returns.
//   Nothing the model says is ever executed. Requires talk.local (owner ruling
//   2026-12-11): every human role holds it, the boot identity member.public
//   included; guests and AI partners do not (agents use daemon CHAT and
//   chat.invoke). A catalog written before talk.local existed gets it from the
//   owner's USER PERMS BACKFILL.
//   Inside talk mode the same keywords work without TALK (STATUS, MODEL
//   [<name>], CLEAR, USAGE/HELP/?); a line that is exactly one of them is
//   handled as the keyword, not sent to the model.
//   In a script, the lines after a bare TALK are read by talk mode until QUIT
//   or EXIT, as BROWSE does; then the script resumes.
//   Transcripts (.talk files) wait for the AIF-188 T rulings.
//
// risk:
//   mutates_table_data: no
//   network: loopback only
//   executes_model_output: no
//
// related:
//   SET TALK
//   BBS
//
// @dottalk.end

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

#include "cli/command_output.hpp"
#include "identity/identity_admin.hpp"   // agent_permitted (chat.invoke)
#include "xbase.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using nlohmann::json;
using cli::cmdout::print_line;

#if defined(_WIN32)
using talk_sock = SOCKET;
const talk_sock kTalkBadSock = INVALID_SOCKET;
void talk_close(talk_sock s) { ::closesocket(s); }
#else
using talk_sock = int;
const talk_sock kTalkBadSock = -1;
void talk_close(talk_sock s) { ::close(s); }
#endif
#if defined(MSG_NOSIGNAL)
constexpr int kTalkSendFlags = MSG_NOSIGNAL;   // a dropped server must not kill the shell
#else
constexpr int kTalkSendFlags = 0;
#endif

constexpr const char* kLoopback = "127.0.0.1";
constexpr int kDefaultPort = 11434;
constexpr const char* kDefaultModel = "qwen3:8b";
constexpr int kNumCtx = 8192;
constexpr int kReplyTimeoutSec = 300;           // a cold model load can take a while
constexpr std::size_t kHistoryBudget = 20000;   // chars of past turns kept (~5k tokens)
constexpr std::size_t kMaxResponse = 8u * 1024u * 1024u;

const char* kSystemPrompt =
    "You are the local assistant inside DotTalk++, the xBase-style command shell of x64base. "
    "You run entirely on this machine. Answer plainly and briefly. You cannot run commands or "
    "see the user's tables or files; when a question needs that, name the DotTalk++ command the "
    "user could run. If you are not sure, say so.";

struct TalkSession {
    std::string model;
    std::vector<json> turns;   // user/assistant messages, oldest first
};

TalkSession& session() {
    static TalkSession s = [] {
        TalkSession t;
        const char* m = std::getenv("DOTTALK_TALK_MODEL");
        t.model = (m && *m) ? std::string(m) : std::string(kDefaultModel);
        return t;
    }();
    return s;
}

int talk_port() {
    if (const char* e = std::getenv("DOTTALK_TALK_PORT")) {
        char* end = nullptr;
        long v = std::strtol(e, &end, 10);
        if (end != e && v > 0 && v < 65536) return static_cast<int>(v);
    }
    return kDefaultPort;
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string trim(const std::string& s) {
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string endpoint_text() { return std::string(kLoopback) + ":" + std::to_string(talk_port()); }

// AIF-187 ruling O-a: local only. Ollama names its hosted models with a cloud
// tag (name:cloud, name:<size>-cloud). Refuse them before any request is sent.
bool is_cloud_model(const std::string& name) {
    const std::string n = lower(name);
    if (n.find(":cloud") != std::string::npos) return true;
    return n.size() >= 6 && n.compare(n.size() - 6, 6, "-cloud") == 0;
}

struct NetUp {
    bool ok = true;
#if defined(_WIN32)
    NetUp()  { WSADATA w{}; ok = (::WSAStartup(MAKEWORD(2, 2), &w) == 0); }
    ~NetUp() { if (ok) ::WSACleanup(); }
#endif
};

void set_timeout(talk_sock s, int seconds) {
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

// One HTTP/1.1 request to the loopback model server. Returns the status code
// (0 when no server answered) and fills body; err says what went wrong.
int http_local(const std::string& method, const std::string& path, const std::string& payload,
               std::string& body, std::string& err) {
    NetUp net;
    if (!net.ok) { err = "network stack did not start"; return 0; }
    talk_sock s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kTalkBadSock) { err = "socket() failed"; return 0; }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<std::uint16_t>(talk_port()));
    ::inet_pton(AF_INET, kLoopback, &addr.sin_addr);
    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        talk_close(s);
        err = "no local model server answers on " + endpoint_text();
        return 0;
    }
    set_timeout(s, kReplyTimeoutSec);
    std::string req = method + " " + path + " HTTP/1.1\r\n"
                      "Host: " + endpoint_text() + "\r\n"
                      "Connection: close\r\n";
    if (!payload.empty())
        req += "Content-Type: application/json\r\nContent-Length: " + std::to_string(payload.size()) + "\r\n";
    req += "\r\n" + payload;
    std::size_t sent = 0;
    while (sent < req.size()) {
        const int n = ::send(s, req.data() + sent, static_cast<int>(req.size() - sent), kTalkSendFlags);
        if (n <= 0) { talk_close(s); err = "send to the model server failed"; return 0; }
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
    talk_close(s);
    if (resp.empty()) { err = "the model server closed the connection without a reply (timeout?)"; return 0; }
    const std::size_t hdr_end = resp.find("\r\n\r\n");
    if (hdr_end == std::string::npos) { err = "malformed reply from the model server"; return 0; }
    const std::string head = resp.substr(0, hdr_end);
    int status = 0;
    {
        std::istringstream hs(head);
        std::string version;
        hs >> version >> status;
    }
    body = resp.substr(hdr_end + 4);
    if (lower(head).find("transfer-encoding: chunked") != std::string::npos) body = dechunk(body);
    return status;
}

std::string server_error_text(const std::string& body) {
    try {
        const json j = json::parse(body);
        if (j.contains("error") && j["error"].is_string()) return j["error"].get<std::string>();
    } catch (...) {}
    return body.substr(0, 200);
}

void print_block(const std::string& text) {
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t nl = text.find('\n', start);
        std::string ln = (nl == std::string::npos) ? text.substr(start) : text.substr(start, nl - start);
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        print_line(ln);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
}

std::string strip_think(std::string s) {
    for (;;) {
        const std::size_t a = s.find("<think>");
        if (a == std::string::npos) break;
        const std::size_t b = s.find("</think>", a);
        s.erase(a, b == std::string::npos ? std::string::npos : b + 8 - a);
    }
    return trim(s);
}

void trim_history(std::vector<json>& turns) {
    auto total = [&] {
        std::size_t n = 0;
        for (const auto& t : turns) n += t.value("content", std::string()).size();
        return n;
    };
    while (turns.size() > 2 && total() > kHistoryBudget)
        turns.erase(turns.begin(), turns.begin() + 2);   // drop the oldest question+answer
}

bool permitted() {
    const dottalk::identity::Decision d = dottalk::identity::agent_permitted("talk.local");
    if (d.allowed()) return true;
    print_line("TALK: talk.local denied: " + d.reason);
    if (d.reason.find("unknown permission") != std::string::npos)
        print_line("TALK: this identity catalog predates talk.local; the owner runs USER PERMS BACKFILL once.");
    return false;
}

void ask(const std::string& question) {
    if (!permitted()) return;
    TalkSession& ts = session();
    if (is_cloud_model(ts.model)) {
        print_line("TALK: refused: '" + ts.model + "' is a cloud model; TALK is local only.");
        return;
    }
    json messages = json::array();
    messages.push_back({{"role", "system"}, {"content", kSystemPrompt}});
    for (const auto& t : ts.turns) messages.push_back(t);
    messages.push_back({{"role", "user"}, {"content", question}});

    json req = {{"model", ts.model}, {"messages", messages}, {"stream", false},
                {"think", false}, {"options", {{"num_ctx", kNumCtx}}}};
    std::string body, err;
    int status = http_local("POST", "/api/chat", req.dump(), body, err);
    if (status == 400 && lower(server_error_text(body)).find("think") != std::string::npos) {
        req.erase("think");   // a model without a thinking switch refuses the field
        body.clear();
        status = http_local("POST", "/api/chat", req.dump(), body, err);
    }
    if (status == 0) {
        print_line("TALK: " + err + ".");
        print_line("TALK: AI is optional and nothing else is affected. To start the house server: "
                   "pwsh -NoProfile -File tools/ollama/start_house_ollama.ps1 -Action Start -Target wsl");
        return;
    }
    if (status != 200) {
        print_line("TALK: the model server said (" + std::to_string(status) + "): " + server_error_text(body));
        if (status == 404) print_line("TALK: pull the model first, or pick another with TALK MODEL <name>.");
        return;
    }
    std::string reply;
    try {
        const json j = json::parse(body);
        reply = j.at("message").value("content", std::string());
    } catch (const std::exception& e) {
        print_line(std::string("TALK: unreadable reply from the model server: ") + e.what());
        return;
    }
    reply = strip_think(reply);
    print_block(reply.empty() ? std::string("(no answer)") : reply);
    ts.turns.push_back({{"role", "user"}, {"content", question}});
    ts.turns.push_back({{"role", "assistant"}, {"content", reply}});
    trim_history(ts.turns);
}

void show_status() {
    TalkSession& ts = session();
    print_line("Model       : " + ts.model + (is_cloud_model(ts.model) ? "  (cloud: refused)" : ""));
    print_line("Endpoint    : " + endpoint_text() + "  (loopback only)");
    print_line("Context     : " + std::to_string(kNumCtx));
    print_line("Turns kept  : " + std::to_string(ts.turns.size() / 2));
    std::string body, err;
    const int st = http_local("GET", "/api/version", "", body, err);
    if (st == 0) { print_line("Server      : not running (" + err + ")"); return; }
    std::string version = "?";
    try { version = json::parse(body).value("version", std::string("?")); } catch (...) {}
    print_line("Server      : running, version " + version);
    body.clear();
    if (http_local("GET", "/api/ps", "", body, err) == 200) {
        try {
            const json j = json::parse(body);
            const json models = j.value("models", json::array());
            if (models.empty()) print_line("Loaded      : none");
            for (const auto& m : models) {
                const double size = m.value("size", 0.0);
                const double vram = m.value("size_vram", 0.0);
                const int gpu = size > 0 ? static_cast<int>(vram * 100.0 / size + 0.5) : 0;
                print_line("Loaded      : " + m.value("name", std::string("?")) + "  " +
                           std::to_string(gpu) + "% GPU");
            }
        } catch (...) {}
    }
    print_line("Cloud       : TALK refuses cloud model names; the server's own cloud switch is shown by");
    print_line("              pwsh -NoProfile -File tools/ollama/start_house_ollama.ps1 -Action Status");
}

void show_usage() {
    print_line("Usage:");
    print_line("  TALK                 enter talk mode (prompt talk>); QUIT or EXIT returns to the dot prompt");
    print_line("  TALK <text>          ask one question and stay at the dot prompt");
    print_line("  TALK STATUS          model, endpoint, server version, loaded models");
    print_line("  TALK MODEL <name>    switch the local model for this session");
    print_line("  TALK CLEAR           forget the conversation so far");
    print_line("  TALK USAGE           this text");
    print_line("Notes:");
    print_line("  - Local only (127.0.0.1); cloud models are refused. AI is optional.");
    print_line("  - Inside talk mode the same words work without TALK: STATUS, MODEL <name>, CLEAR, USAGE.");
    print_line("  - Nothing the model says is run. SET TALK ON|OFF is a different, unrelated setting.");
    print_line("  - In a script, the lines after a bare TALK go to talk mode until QUIT or EXIT.");
}

// Returns true when the line was a talk keyword (and handled it).
bool keyword(const std::string& line) {
    std::istringstream ls(line);
    std::vector<std::string> tok;
    for (std::string w; ls >> w;) tok.push_back(w);
    if (tok.empty()) return false;
    const std::string k = upper(tok[0]);
    if (tok.size() == 1) {
        if (k == "STATUS") { show_status(); return true; }
        if (k == "CLEAR")  { session().turns.clear(); print_line("TALK: conversation cleared."); return true; }
        if (k == "USAGE" || k == "HELP" || k == "?") { show_usage(); return true; }
        if (k == "MODEL")  { print_line("TALK: model is " + session().model); return true; }
    }
    if (tok.size() == 2 && k == "MODEL") {
        if (is_cloud_model(tok[1])) {
            print_line("TALK: refused: '" + tok[1] + "' is a cloud model; TALK is local only.");
        } else {
            session().model = tok[1];
            print_line("TALK: model is now " + tok[1]);
        }
        return true;
    }
    return false;
}

void talk_mode() {
    print_line("Entered TALK mode: " + session().model + " on " + endpoint_text() +
               ". Type QUIT or EXIT to return to the dot prompt.");
    for (;;) {
        std::cout << "talk> " << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) { print_line(""); break; }
        line = trim(line);
        if (line.empty()) continue;
        const std::string u = upper(line);
        if (u == "QUIT" || u == "EXIT") break;
        if (keyword(line)) continue;
        ask(line);
    }
    print_line("Leaving TALK.");
}

} // namespace

// Shell entry point: TALK (AIF-192). Registered in shell_commands.cpp.
void cmd_TALK(xbase::DbArea& /*area*/, std::istringstream& is) {
    std::string rest;
    std::getline(is, rest);
    rest = trim(rest);
    if (rest.empty()) { talk_mode(); return; }
    if (keyword(rest)) return;
    ask(rest);
}
