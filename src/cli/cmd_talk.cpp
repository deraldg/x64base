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
//   TALK SOURCES [ON|OFF]    answer from the documents and built-in help (default ON)
//   TALK LOOKUP <name>       show the built-in help entry TALK hands the model
//   TALK SUGGEST <line>      act on an AGENT line as if the model had suggested it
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
//   Nothing the model says is executed, with one exception (AIF-204 A4, owner
//   card 2026-12-23 PT "Show it, ask y/N each time"): when tables are open,
//   the model is told the read-only (PRODUCE) agents and the open tables'
//   fields, and may end its answer with one AGENT line. TALK prints the line
//   and runs it only after the person answers y; never a CHANGE agent, never
//   APPLY, never in a script, no AUTO mode. The run log row has CLASS TALK.
//   Requires talk.local (owner ruling
//   2026-12-11): every human role holds it, the boot identity member.public
//   included; guests and AI partners do not (agents use daemon CHAT and
//   chat.invoke). A catalog written before talk.local existed gets it from the
//   owner's USER PERMS BACKFILL.
//   Inside talk mode the same keywords work without TALK (STATUS, MODEL
//   [<name>], CLEAR, SOURCES [ON|OFF], LOOKUP <name>, USAGE/HELP/?); a line
//   that is exactly one of them is handled as the keyword, not sent to the
//   model.
//   In a script, the lines after a bare TALK are read by talk mode until QUIT
//   or EXIT, as BROWSE does; then the script resumes.
//   Transcripts (.talk files) wait for the AIF-188 T rulings.
//   Manual sources (AIF-187 item 2b, owner 2026-12-11: on by default): each
//   question is embedded with the store's embedding model on the same loopback
//   server, the 5 closest chunks of the x64 table SYSRAGCHUNK (built by
//   tools/ollama/house_rag.py and SYSRAGCHUNK_LOAD_v1.dts under <TMP>/rag) are
//   given to the model as numbered sources, and the reply is followed by their
//   file#anchor. Only the current question carries sources; the kept history
//   holds questions and answers alone. With no store, or no embedding model,
//   TALK says so once and answers without sources. The store holds the manuals,
//   the AI portal and skills, the BBS runbook and the website FAQ (AIF-192 rung
//   R1; the tool copies them in, the engine reads only the table).
//   Exact reference (AIF-192 rung R2): commands named in the question (capitals,
//   NAME( ) for functions, or a non-prose lower-case word) are looked up in the
//   built-in help HELP reads, at most 3, and handed to the model verbatim with
//   the rule to copy their syntax; the reply ends with a Reference: line.
//
// risk:
//   mutates_table_data: no
//   network: loopback only
//   executes_model_output: no
//
// related:
//   SET TALK
//   BBS
//   tools/ollama/house_rag.py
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

#include "cli/command_catalog.hpp"       // dottalk::doc::get: catalog command docs (R2)
#include "cli/agents.hpp"                // AIF-204 A4: TALK runs PRODUCE agents, y/N each time
#include "cli/ask.hpp"                   // the y/N question
#include "cli/command_output.hpp"
#include "cli/field_display.hpp"         // describe_fields: open tables for the agent rule
#include "cli/prompt_policy.hpp"
#include "workareas.hpp"
#include "cli/expr/function_catalog.hpp"  // get_function_doc (R2)
#include "cli/memo_display.hpp"          // resolve_display_value: x64 memo text
#include "common/path_state.hpp"         // Slot::TMP, where the RAG store lives
#include "dotref.hpp"                    // native reference rows (R2)
#include "foxref.hpp"                    // compatibility reference rows (R2)
#include "help/reference_collection.hpp" // reflected command help, as HELP reads it (R2)
#include "identity/identity_admin.hpp"   // agent_permitted (talk.local)
#include "memo/memo_auto.hpp"            // bind the store's memo sidecar
#include "xbase.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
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

const char* kSourcesRule =
    "Numbered sources from the x64base manuals, AI portal and website FAQ follow. Answer from "
    "these sources only. Name only DotTalk++ commands that appear in them or in the command "
    "reference, and cite the sources you used as [1], [2] and so on. If they do not answer the "
    "question, say that the manual does not cover it.";

// AIF-204 A4 step 2 (owner card 2026-12-23 PT, "Show it, ask y/N each time").
const char* kAgentRule =
    "The user can draw charts and diagrams of the tables open in this session with agents. When "
    "a chart or a diagram of those tables would answer the question, end your answer with ONE "
    "line that is exactly an agent command, for example: AGENT MERMAID STUDENTS BY MAJOR "
    "(a pie of the count of each MAJOR), AGENT MERMAID SALES BY REGION BAR SUM AMT, or "
    "AGENT MERMAID ALL (a diagram of the tables and their relations). Use only the agents, "
    "tables and fields listed below, and nothing else on that line. TALK shows the line to the "
    "user and runs it only if they answer yes. Suggest at most one, and none when no chart helps.";

const char* kReferenceRule =
    "Command reference entries from the DotTalk++ built-in help follow; they are exact. When you "
    "give the syntax of a command listed here, copy it from its entry character for character. "
    "Never present an entry marked NOT SUPPORTED as available. Ignore an entry that has nothing "
    "to do with the question.";

constexpr std::size_t kSourcesK = 5;
constexpr std::size_t kRefMax = 3;          // reference entries per question (R2)
constexpr std::size_t kRefLines = 6;        // syntax/example/note lines kept per list

struct TalkSession {
    std::string model;
    std::vector<json> turns;   // user/assistant messages, oldest first
    bool sources = true;       // owner 2026-12-11: manual sources on by default
};

// The house RAG store (AIF-187 item 2): one row per manual chunk, vector included.
struct RagChunk {
    std::string src, anchor, heading, text;
    std::vector<float> vec;
    float norm = 0.0f;
};
struct RagStore {
    bool tried = false;          // load attempted this session
    bool noted = false;          // the "answering without sources" line was printed
    std::string why_not;         // why there is no store, when there is none
    std::string model;           // embedding model the store was built with
    std::string built;           // BUILT column of the first row
    std::vector<RagChunk> chunks;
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

RagStore& rag() { static RagStore r; return r; }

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


// ---- manual sources (AIF-187 item 2b) ----------------------------------------

std::filesystem::path rag_dbf_path() {
    namespace paths = dottalk::paths;
    return paths::get_slot(paths::Slot::TMP) / "rag" / "SYSRAGCHUNK.dbf";
}

// Standard base64 (house_rag.py pack()); returns false on a bad character.
bool b64_decode(const std::string& in, std::string& out) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    out.clear();
    unsigned int acc = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=' || std::isspace(static_cast<unsigned char>(c))) continue;
        const int v = val(c);
        if (v < 0) return false;
        acc = (acc << 6) | static_cast<unsigned int>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((acc >> bits) & 0xFFu));
        }
    }
    return true;
}

// Vectors are stored as little-endian float32 (house_rag.py), whatever the host.
bool unpack_vec(const std::string& b64, std::vector<float>& v) {
    std::string bytes;
    if (!b64_decode(b64, bytes) || bytes.size() % 4 != 0) return false;
    v.resize(bytes.size() / 4);
    for (std::size_t i = 0; i < v.size(); ++i) {
        std::uint32_t u = 0;
        for (int b = 3; b >= 0; --b)
            u = (u << 8) | static_cast<unsigned char>(bytes[i * 4 + static_cast<std::size_t>(b)]);
        float f;
        std::memcpy(&f, &u, sizeof f);
        v[i] = f;
    }
    return true;
}

float l2(const std::vector<float>& v) {
    double n = 0.0;
    for (float x : v) n += static_cast<double>(x) * x;
    return static_cast<float>(std::sqrt(n));
}

// Read SYSRAGCHUNK once per session into memory (about 2,000 rows).
void load_rag() {
    RagStore& r = rag();
    if (r.tried) return;
    r.tried = true;
    const std::filesystem::path dbf = rag_dbf_path();
    std::error_code ec;
    if (!std::filesystem::exists(dbf, ec)) {
        r.why_not = "no store at " + dbf.string() +
                    " (build: python tools/ollama/house_rag.py build, then DOTSCRIPT "
                    "scripts/metadata/SYSRAGCHUNK_LOAD_v1.dts)";
        return;
    }
    xbase::DbArea area;
    try {
        area.open(dbf.string(), xbase::DbArea::OpenMode::ReadOnly);
    } catch (const std::exception& e) {
        r.why_not = std::string("cannot open the store: ") + e.what();
        return;
    }
    std::string merr;
    if (!cli_memo::memo_auto_on_use(area, dbf.string(), true, merr)) {
        cli_memo::memo_auto_on_close(area);
        area.close();
        r.why_not = "cannot open the store's memo file: " + merr;
        return;
    }
    int f_src = 0, f_anchor = 0, f_heading = 0, f_model = 0, f_built = 0, f_text = 0, f_vec = 0;
    const auto& fields = area.fields();
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const std::string n = upper(trim(fields[i].name));
        const int idx1 = static_cast<int>(i) + 1;
        if (n == "SRC") f_src = idx1;
        else if (n == "ANCHOR") f_anchor = idx1;
        else if (n == "HEADING") f_heading = idx1;
        else if (n == "MODEL") f_model = idx1;
        else if (n == "BUILT") f_built = idx1;
        else if (n == "TEXT") f_text = idx1;
        else if (n == "VEC") f_vec = idx1;
    }
    if (!f_src || !f_text || !f_vec || !f_model) {
        cli_memo::memo_auto_on_close(area);
        area.close();
        r.why_not = "the store lacks SRC, TEXT, VEC or MODEL";
        return;
    }
    const std::int32_t n = area.recCount();
    std::size_t dim = 0;
    for (std::int32_t recno = 1; recno <= n; ++recno) {
        if (!area.gotoRec(recno) || !area.readCurrent() || area.isDeleted()) continue;
        RagChunk c;
        c.src = trim(area.get(f_src));
        c.anchor = f_anchor ? trim(area.get(f_anchor)) : std::string();
        c.heading = f_heading ? trim(area.get(f_heading)) : std::string();
        c.text = cli_memo::resolve_display_value(area, f_text, area.get(f_text));
        const std::string vec = cli_memo::resolve_display_value(area, f_vec, area.get(f_vec));
        if (!unpack_vec(trim(vec), c.vec) || c.vec.empty()) continue;
        if (dim == 0) dim = c.vec.size();
        if (c.vec.size() != dim) continue;
        c.norm = l2(c.vec);
        if (r.model.empty()) r.model = trim(area.get(f_model));
        if (r.built.empty() && f_built) r.built = trim(area.get(f_built));
        r.chunks.push_back(std::move(c));
    }
    cli_memo::memo_auto_on_close(area);
    area.close();
    if (r.chunks.empty()) r.why_not = "the store has no readable rows";
}

// The k chunks closest to the question (cosine), best first.
std::vector<std::pair<float, const RagChunk*>> top_k(const std::vector<float>& q, std::size_t k) {
    std::vector<std::pair<float, const RagChunk*>> scored;
    const float qn = l2(q);
    if (qn <= 0.0f) return scored;
    scored.reserve(rag().chunks.size());
    for (const auto& c : rag().chunks) {
        if (c.vec.size() != q.size() || c.norm <= 0.0f) continue;
        double dot = 0.0;
        for (std::size_t i = 0; i < q.size(); ++i) dot += static_cast<double>(q[i]) * c.vec[i];
        scored.emplace_back(static_cast<float>(dot / (static_cast<double>(qn) * c.norm)), &c);
    }
    const std::size_t keep = std::min(k, scored.size());
    std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(keep), scored.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first; });
    scored.resize(keep);
    return scored;
}

void note_no_sources(const std::string& why) {
    RagStore& r = rag();
    if (r.noted) return;
    r.noted = true;
    print_line("TALK: answering without manual sources: " + why + ".");
}

// Embeds the question and returns the sources block for the model, or "" when
// there are none. hits receives the chosen chunks for the citation list.
// A dead server returns "" quietly: the chat request that follows reports it.
std::string gather_sources(const std::string& question,
                           std::vector<std::pair<float, const RagChunk*>>& hits) {
    hits.clear();
    load_rag();
    RagStore& r = rag();
    if (r.chunks.empty()) { note_no_sources(r.why_not); return {}; }
    if (is_cloud_model(r.model)) { note_no_sources("the store names a cloud embedding model"); return {}; }
    const json req = {{"model", r.model}, {"input", "search_query: " + question}};
    std::string body, err;
    const int status = http_local("POST", "/api/embed", req.dump(), body, err);
    if (status == 0) return {};
    if (status != 200) {
        note_no_sources("the embedding model " + r.model + " is not available (" +
                        server_error_text(body) + ")");
        return {};
    }
    std::vector<float> q;
    try {
        const json j = json::parse(body);
        for (const auto& x : j.at("embeddings").at(0)) q.push_back(x.get<float>());
    } catch (...) {
        note_no_sources("unreadable reply from the embedding model");
        return {};
    }
    hits = top_k(q, kSourcesK);
    if (hits.empty()) return {};
    std::string out = kSourcesRule;
    for (std::size_t i = 0; i < hits.size(); ++i) {
        const RagChunk& c = *hits[i].second;
        out += "\n\n[" + std::to_string(i + 1) + "] " + c.src + "#" + c.anchor +
               (c.heading.empty() ? std::string() : " (" + c.heading + ")") + "\n" + c.text;
    }
    return out;
}

void print_sources(const std::vector<std::pair<float, const RagChunk*>>& hits) {
    if (hits.empty()) return;
    print_line("Sources:");
    for (std::size_t i = 0; i < hits.size(); ++i) {
        const RagChunk& c = *hits[i].second;
        print_line("  [" + std::to_string(i + 1) + "] " + c.src + (c.anchor.empty() ? "" : "#" + c.anchor));
    }
}

std::string sources_status() {
    TalkSession& ts = session();
    if (!ts.sources) return "off (TALK SOURCES ON to answer from the manual and the built-in help)";
    load_rag();
    const RagStore& r = rag();
    if (r.chunks.empty()) return "on, but " + r.why_not;
    return "on, " + std::to_string(r.chunks.size()) + " document chunks (" + r.model +
           (r.built.empty() ? "" : ", built " + r.built) + ")";
}

// ---- exact command reference (AIF-192 rung R2) -------------------------------
//
// Commands named in the question are looked up in the same built-in help that
// HELP <name> reads, in HELP's order: reflected commands and SET subcommands,
// the command doc catalog, the function catalog, dotref, then foxref. The entries
// go to the model verbatim, so a syntax line it repeats is the shell's own.

struct RefEntry {
    std::string name;
    std::string origin;                    // which help surface answered
    bool supported = true;
    std::string summary;
    std::vector<std::string> syntax, examples, notes;
};

const refsys::ReferenceCollection& reflected() {
    static const refsys::ReferenceCollection rc = refsys::build_reference_collection();
    return rc;
}

std::vector<std::string> first_n(const std::vector<std::string>& v) {
    return std::vector<std::string>(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(std::min(v.size(), kRefLines)));
}

// up: an upper-case command, "SET <option>" or function name. as_function: the
// question wrote it as NAME( ).
bool resolve_ref(const std::string& up, bool as_function, RefEntry& e) {
    const refsys::ReferenceCollection& rc = reflected();
    auto from_info = [&](const auto& info, const std::string& name, const char* origin) {
        e.name = name; e.origin = origin; e.summary = info.summary;
        e.syntax = first_n(info.syntax); e.examples = first_n(info.examples); e.notes = first_n(info.notes);
        // the reflected rows' implemented flag is a documentation state, not
        // absence; only dotref/foxref's supported flag marks a missing command
        e.supported = true;
    };
    if (as_function) {
        for (const auto& f : rc.functions) {
            bool hit = upper(f.canonical_name) == up;
            for (const auto& a : f.aliases) hit = hit || upper(a) == up;
            if (hit) { from_info(f, f.canonical_name + "()", "HELP (reflected functions)"); return true; }
        }
        if (const auto* d = dottalk::expr::get_function_doc(up)) {
            e.name = d->name + "()"; e.origin = "HELP (function catalog)"; e.summary = d->summary;
            e.syntax = first_n(d->syntax); e.examples = first_n(d->examples); e.notes = first_n(d->notes);
            return true;
        }
        return false;
    }
    for (const auto& sc : rc.subcommands) {
        if (upper(sc.qualified_name) != up) continue;
        from_info(sc, sc.qualified_name, "HELP (reflected SET options)");
        return true;
    }
    for (const auto& c : rc.commands) {
        bool hit = upper(c.canonical_name) == up;
        for (const auto& a : c.aliases) hit = hit || upper(a) == up;
        for (const auto& a : c.shortcuts) hit = hit || upper(a) == up;
        if (!hit) continue;
        from_info(c, c.canonical_name, "HELP (reflected commands)");
        return true;
    }
    if (const auto* d = dottalk::doc::get(up)) {
        e.name = d->name; e.origin = "HELP (command catalog)"; e.summary = d->summary;
        e.syntax = first_n(d->syntax); e.examples = first_n(d->samples); e.notes = first_n(d->notes);
        return true;
    }
    if (const auto* it = dotref::find(up)) {
        e.name = it->name; e.origin = "HELP (dotref)"; e.summary = it->summary;
        e.syntax = {it->syntax}; e.supported = it->supported;
        return true;
    }
    if (const auto* it = foxref::find(up)) {
        e.name = it->name; e.origin = "HELP (foxref, FoxPro compatibility)"; e.summary = it->summary;
        e.syntax = {it->syntax}; e.supported = it->supported;
        return true;
    }
    return false;
}

// Common English words that are also command names. Written in lower case they
// are prose, not a command; written in capitals (as the manuals do) they count.
bool prose_word(const std::string& low) {
    static const char* const kWords[] = {
        "a", "about", "all", "an", "and", "any", "are", "as", "at", "be", "but", "by", "can",
        "clear", "close", "continue", "data", "date", "do", "does", "each", "else", "end", "exit",
        "file", "files", "for", "from", "get", "go", "help", "how", "i", "if", "in", "is", "it",
        "let", "me", "more", "my", "name", "next", "no", "not", "of", "off", "on", "open", "or",
        "print", "quit", "read", "rest", "return", "run", "save", "see", "set", "show", "so",
        "store", "table", "talk", "text", "the", "then", "this", "time", "to", "top", "type",
        "use", "user", "using", "wait", "want", "what", "when", "where", "which", "while", "who",
        "why", "will", "with", "work", "you", "your"};
    for (const char* w : kWords) if (low == w) return true;
    return false;
}

struct Token { std::string text; bool caps; bool call; };

std::vector<Token> tokens_of(const std::string& q) {
    std::vector<Token> out;
    std::size_t i = 0;
    while (i < q.size()) {
        const unsigned char c = static_cast<unsigned char>(q[i]);
        if (!(std::isalpha(c) || c == '_')) { ++i; continue; }
        std::size_t j = i;
        while (j < q.size() && (std::isalnum(static_cast<unsigned char>(q[j])) || q[j] == '_')) ++j;
        Token t;
        t.text = q.substr(i, j - i);
        t.caps = t.text.size() >= 2 && t.text == upper(t.text);
        std::size_t k = j;
        while (k < q.size() && q[k] == ' ') ++k;
        t.call = k < q.size() && q[k] == '(';
        out.push_back(std::move(t));
        i = j;
    }
    return out;
}

// The commands a question names, capitals first, at most kRefMax.
std::vector<RefEntry> lookup_refs(const std::string& question) {
    const std::vector<Token> toks = tokens_of(question);
    std::vector<std::pair<int, RefEntry>> found;   // rank (lower first), entry
    auto seen = [&](const std::string& n) {
        for (const auto& f : found) if (f.second.name == n) return true;
        return false;
    };
    for (std::size_t i = 0; i < toks.size(); ++i) {
        const Token& t = toks[i];
        if (!t.caps && prose_word(lower(t.text)) && !t.call) continue;
        if (t.text.size() < 2) continue;
        RefEntry e;
        // two words first: SET ORDER, BUILD INFO
        if (i + 1 < toks.size() && (t.caps || toks[i + 1].caps || upper(t.text) == "SET")) {
            const std::string pair = upper(t.text) + " " + upper(toks[i + 1].text);
            if (resolve_ref(pair, false, e)) {
                if (!seen(e.name)) found.push_back({t.caps ? 0 : 2, e});
                ++i;
                continue;
            }
        }
        if (t.caps && t.text.size() <= 2 && !t.call) continue;   // IF, DO, ON, GO in capitals
        if (resolve_ref(upper(t.text), t.call, e) && !seen(e.name))
            found.push_back({t.caps || t.call ? 1 : 3, e});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<RefEntry> out;
    for (auto& f : found) {
        if (out.size() == kRefMax) break;
        out.push_back(std::move(f.second));
    }
    return out;
}

std::string ref_text(const RefEntry& e) {
    std::string s = e.name + (e.supported ? std::string() : "  (NOT SUPPORTED in DotTalk++)") +
                    "  [" + e.origin + "]";
    if (!e.summary.empty()) s += "\n  " + e.summary;
    auto list = [&](const char* title, const std::vector<std::string>& v) {
        if (v.empty()) return;
        s += std::string("\n  ") + title + ":";
        for (const auto& l : v) s += "\n    " + l;
    };
    list("Syntax", e.syntax);
    list("Examples", e.examples);
    list("Notes", e.notes);
    return s;
}

std::string reference_block(const std::vector<RefEntry>& refs) {
    if (refs.empty()) return {};
    std::string out = kReferenceRule;
    for (const auto& e : refs) out += "\n\n" + ref_text(e);
    return out;
}

void print_reference(const std::vector<RefEntry>& refs) {
    if (refs.empty()) return;
    std::string names;
    for (const auto& e : refs) names += (names.empty() ? "" : ", ") + e.name;
    print_line("Reference: " + names + " (built-in help; HELP <name> shows the full entry)");
}

// TALK LOOKUP <words>: what R2 would hand the model for these words, no model needed.
void show_lookup(const std::string& words) {
    std::vector<RefEntry> refs = lookup_refs(words);
    if (refs.empty()) {
        // a bare lower-case name typed on purpose still counts here
        RefEntry e;
        const std::string w = upper(trim(words));
        if (!w.empty() && resolve_ref(w, false, e)) refs.push_back(e);
    }
    if (refs.empty()) { print_line("TALK: no built-in help entry for: " + words); return; }
    for (const auto& e : refs) print_block(ref_text(e));
}

// ---- agents (AIF-204 A4 step 2) ------------------------------------------
// TALK may run an agent the model suggests: PRODUCE agents only, the exact
// line printed first, and only after the person answers y (owner card
// 2026-12-23 PT). A CHANGE agent is never run from here, and there is no
// AUTO mode. The model is told which agents, tables and fields exist.

std::string agent_block() {
    std::string agents;
    for (const auto& a : cli::agents::all()) {
        if (a.status != "active" || a.effect != cli::agents::Effect::Produce || !a.inline_ok) continue;
        agents += "- AGENT " + a.id + " " + a.inputs + ": " + a.summary + "\n";
    }
    if (agents.empty()) return std::string();
    std::string tables;
    std::size_t n = 0;
    for (std::size_t i = 0; i < workareas::count() && n < 10; ++i) {
        const xbase::DbArea* a = workareas::db_const(i);
        bool open = false;
        try { open = a && a->isOpen(); } catch (...) { open = false; }
        if (!open) continue;
        ++n;
        std::string line = "- " + upper(a->name()) + ":";
        std::size_t k = 0;
        for (const auto& d : cli::fielddisp::describe_fields(*a)) {
            if (++k > 30) { line += " ..."; break; }
            line += " " + upper(d.name) + " " + std::string(1, d.type);
        }
        tables += line + "\n";
    }
    if (tables.empty()) return std::string();   // nothing open, nothing to chart
    return std::string(kAgentRule) + "\nAgents:\n" + agents + "Open tables (field, type):\n" + tables;
}

// The last line of the reply that is an AGENT command, without quotes or
// backticks around it; empty when there is none.
std::string suggested_agent_line(const std::string& reply) {
    std::istringstream in(reply);
    std::string found;
    for (std::string line; std::getline(in, line);) {
        std::string t = trim(line);
        while (!t.empty() && (t.front() == '`' || t.front() == '"' || t.front() == '>')) t = trim(t.substr(1));
        while (!t.empty() && (t.back() == '`' || t.back() == '"' || t.back() == '.')) t = trim(t.substr(0, t.size() - 1));
        if (t.size() > 6 && upper(t.substr(0, 6)) == "AGENT ") found = t;
    }
    return found;
}

// Offer the line; run it only after a yes.
void offer_agent(const std::string& line) {
    std::vector<std::string> tok;
    {
        std::istringstream ls(line);
        for (std::string w; ls >> w;) tok.push_back(w);
    }
    if (tok.size() < 2 || upper(tok[0]) != "AGENT") {
        print_line("TALK: not an agent line: " + line);
        return;
    }
    const cli::agents::Agent* a = cli::agents::find(tok[1]);
    if (!a || a->status != "active" || !a->run) {
        print_line("TALK: the model suggested AGENT " + upper(tok[1]) + ", which is not an agent that runs; nothing was run.");
        return;
    }
    cli::agents::Args args;
    for (std::size_t i = 2; i < tok.size(); ++i) {
        if (upper(tok[i]) == "APPLY") { args.apply = true; continue; }
        args.tokens.push_back(tok[i]);
        args.raw += (args.raw.empty() ? "" : " ") + tok[i];
    }
    if (args.apply) {
        print_line("TALK: the line asks for APPLY, which TALK never passes; nothing was run.");
        return;
    }
    if (a->effect != cli::agents::Effect::Produce) {
        print_line("TALK: AGENT " + a->id + " changes files, and TALK runs only agents that read; "
                   "nothing was run. Type the command yourself if you want it.");
        return;
    }
    if (args.tokens.empty()) {
        print_line("TALK: the model suggested AGENT " + a->id + " without arguments; nothing was run.");
        return;
    }
    const std::string shown = "AGENT " + a->id + " " + args.raw;
    print_line("TALK suggests: " + shown);
    if (cli::prompt::suppressed() || !cli::ask::console_available()) {
        print_line("TALK: not run: it asks y/N at a console, and nobody can answer here.");
        return;
    }
    cli::ask::Ask q;
    q.prompt = "Run it?";
    q.options = {{"YES", 'Y', "Yes"}, {"NO", 'N', "No"}};
    q.on_empty = "NO";
    q.when_unattended = "NO";
    if (cli::ask::ask(q).token != "YES") {
        print_line("TALK: not run.");
        return;
    }
    xbase::DbArea* cur = workareas::current_db();
    if (!cur) { print_line("TALK: not run: no work area."); return; }
    cli::agents::run(a->id, "TALK", *cur, args);
}

void ask(const std::string& question) {
    if (!permitted()) return;
    TalkSession& ts = session();
    if (is_cloud_model(ts.model)) {
        print_line("TALK: refused: '" + ts.model + "' is a cloud model; TALK is local only.");
        return;
    }
    std::vector<std::pair<float, const RagChunk*>> hits;
    const std::string sources = ts.sources ? gather_sources(question, hits) : std::string();
    const std::vector<RefEntry> refs = ts.sources ? lookup_refs(question) : std::vector<RefEntry>();
    const std::string reference = reference_block(refs);
    json messages = json::array();
    messages.push_back({{"role", "system"}, {"content", kSystemPrompt}});
    for (const auto& t : ts.turns) messages.push_back(t);
    if (!reference.empty()) messages.push_back({{"role", "system"}, {"content", reference}});
    if (!sources.empty()) messages.push_back({{"role", "system"}, {"content", sources}});
    const std::string agents = agent_block();
    if (!agents.empty()) messages.push_back({{"role", "system"}, {"content", agents}});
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
    print_reference(refs);
    print_sources(hits);
    ts.turns.push_back({{"role", "user"}, {"content", question}});
    ts.turns.push_back({{"role", "assistant"}, {"content", reply}});
    trim_history(ts.turns);
    if (!agents.empty()) {
        const std::string line = suggested_agent_line(reply);
        if (!line.empty()) offer_agent(line);
    }
}

void show_status() {
    TalkSession& ts = session();
    print_line("Model       : " + ts.model + (is_cloud_model(ts.model) ? "  (cloud: refused)" : ""));
    print_line("Endpoint    : " + endpoint_text() + "  (loopback only)");
    print_line("Context     : " + std::to_string(kNumCtx));
    print_line("Turns kept  : " + std::to_string(ts.turns.size() / 2));
    print_line("Sources     : " + sources_status());
    print_line("Reference   : " + std::string(ts.sources ? "on" : "off") +
               ", built-in help for commands named in a question (TALK LOOKUP <name> to see one)");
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
    print_line("  TALK SOURCES ON|OFF  answer from the documents and the built-in help (default ON)");
    print_line("  TALK LOOKUP <name>   show the built-in help entry TALK gives the model for a command");
    print_line("  TALK SUGGEST <line>  act on an AGENT line as if the model had suggested it (y/N)");
    print_line("  TALK USAGE           this text");
    print_line("Notes:");
    print_line("  - Local only (127.0.0.1); cloud models are refused. AI is optional.");
    print_line("  - Inside talk mode the same words work without TALK: STATUS, MODEL <name>, CLEAR,");
    print_line("    SOURCES, LOOKUP, USAGE.");
    print_line("  - Sources come from the house RAG store SYSRAGCHUNK (tools/ollama/house_rag.py):");
    print_line("    the manuals, the AI portal and skills, the BBS runbook and the website FAQ.");
    print_line("  - Commands named in a question (best written in capitals, e.g. SEEK, SET ORDER)");
    print_line("    are looked up in the built-in help, and the model is told to copy their syntax.");
    print_line("  - Nothing the model says is run, except an AGENT line for an agent that only reads:");
    print_line("    TALK prints it and runs it only if you answer y. SET TALK is unrelated.");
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
        if (k == "SOURCES") { print_line("TALK: sources " + sources_status()); return true; }
    }
    if (tok.size() >= 2 && k == "SUGGEST") {
        // Act on an AGENT line as if the model had suggested it: the same
        // checks, the same y/N. Lets the path be tried without a model.
        if (permitted()) offer_agent(trim(line.substr(line.find_first_of(" \t"))));
        return true;
    }
    if (tok.size() >= 2 && k == "LOOKUP") {
        show_lookup(trim(line.substr(line.find_first_of(" \t"))));
        return true;
    }
    if (tok.size() == 2 && k == "SOURCES") {
        const std::string v = upper(tok[1]);
        if (v == "ON" || v == "OFF") {
            session().sources = (v == "ON");
            print_line("TALK: sources " + sources_status());
            return true;
        }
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
