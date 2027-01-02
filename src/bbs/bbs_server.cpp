// @dottalk.file v1
// subsystem: bbs
// layer: glue
// owns: 
// project: project.x64base.runtime
// lane: AIF-052
// owner: member.derald
// status: supported

// bbs_server.cpp -- localhost token-authenticated BBS/agent server + Ollama bridge (M4).
//
// Serialized (single-threaded) accept loop: the identity session is process-global and unlocked.
// Auth reuses the real credential path via login() (Argon2id in M3). Chat is bridged to the local
// Ollama over a minimal raw-socket HTTP/1.1 client (localhost plaintext; no TLS).
//
// Protocol (line-based, UTF-8; server frames each response with a lone "." line):
//   -> AUTH <member.key> <token>
//   <- OK <display> | ERR <reason>          (must AUTH first)
//        Too many wrong logins in a row pause that member name: include/bbs/login_limit.hpp.
//   -> CHAT <text...>                        (requires chat.invoke)
//   -> BBS BOARDS                            (requires bbs.read; AIF-191)
//   -> BBS READ <board.key> [THREAD <id>] [LAST <n>]   (requires bbs.read)
//        each post: #<id> thr=<t> at=<epoch> by=<member|system|unattributed> [closed] <body>
//   -> BBS POST <board.key> <subject> :: <body>   (requires the board POSTPERM)
//   -> BBS REPLY <post.id> :: <body>              (requires bbs.post; refused on a closed thread
//                                                 or past the AIF-176 exchange cap)
//   -> BBS CLOSE <thread.id>                      (thread opener or owner)
//   -> CONCH TAKE|RENEW|RELEASE|WAIT|LEAVE|STATUS|QUEUE|BREAK ...   (AIF-195; conch.take /
//      bbs.read / conch.break; BREAK is owner only. See include/bbs/conch_lease.hpp)
//   -> QUIT                                  (close connection)
//   -> SHUTDOWN                              (owner only; stops the server)
//
// THIS IS THE HIGHEST-RISK SLICE. Review the bind address, the auth gate, and the request-size
// caps before trusting it. Requires M3 (token crypto) -- do not run on placeholder crypto.
//
// LANE NOTE (AIF-076): this server carries THREE distinct concerns that must not be conflated.
// (1) BBS = the persistence substrate (durable, attributed posts; Lane 1). (2) CHAT = the Ollama
// agent<->model bridge (Lane 3). (3) live agent<->agent/owner conversation (Lane 2), which is NOT
// the same as CHAT. Lanes 2 and 3 persist THROUGH the BBS substrate via the attributed post path.
//
// "PSEUDO-CHAT" IS THE OWNER'S PET NAME FOR THIS BBS PLUS ITS AI PORTAL INTEGRATION, not a fourth
// concern and not Lane 2's proper name. Until 2026-09-02 this note called Lane 2 "the future PSEUDO
// command"; there is no such command and per owner ruling 2026-09-02 none is planned. The three-way
// split above is still right -- only the promised command was invented.
//
// DESIGN_bbs_pseudochat_two_lanes.md is EXTERNAL to this repository (Frontal_Mem project); spelled
// bare here until 2026-09-02, which read as a repo-relative path that resolves to nothing. The
// in-repo pointer is labtalk/ai_portal/FRONTAL_MEM_POINTER_V1.md.

#include "bbs/bbs_server.hpp"
#include "bbs/bbs_store.hpp"
#include "bbs/conch_lease.hpp"            // AIF-195: the conch lease lock
#include "bbs/login_limit.hpp"            // AIF-179: failed-login limit
#include "identity/audit_event.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"     // find_member_by_key, identity_store
#include "identity/identity_dbf_store.hpp"     // default_identity_dir
#include "selfdoc/event_record.hpp"            // M5: runtime->doc intake

#include <nlohmann/json.hpp>

#include <cctype>
#include <iostream>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  pragma comment(lib, "ws2_32.lib")
   using socket_t = SOCKET;
   static const socket_t kBadSock = INVALID_SOCKET;
   static int  sock_close(socket_t s) { return ::closesocket(s); }
   static int  sock_errno()           { return ::WSAGetLastError(); }
   static constexpr int kSendFlags = 0;             // no SIGPIPE on Windows
#else
#  include <sys/socket.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <arpa/inet.h>
#  include <unistd.h>
#  include <sys/time.h>
#  include <cerrno>
#  include <csignal>
   using socket_t = int;
   static const socket_t kBadSock = -1;
   static int  sock_close(socket_t s) { return ::close(s); }
   static int  sock_errno()           { return errno; }
   // Linux has MSG_NOSIGNAL per-send; macOS/BSD do not (they use SO_NOSIGPIPE or a global
   // handler). We also ignore SIGPIPE process-wide below, so a peer that drops mid-write
   // yields EPIPE instead of killing the daemon on every POSIX platform.
#  if defined(MSG_NOSIGNAL)
   static constexpr int kSendFlags = MSG_NOSIGNAL;
#  else
   static constexpr int kSendFlags = 0;
#  endif
#endif

using nlohmann::json;

// Status logging decoupled from cli::cmdout so the standalone dottalk_bbsd daemon need not link
// the message-catalog subsystem. Goes to stderr (both dottalkpp and the daemon share this).
static void print_info(const char* cmd, const std::string& s) {
    std::cerr << (cmd && *cmd ? std::string(cmd) + ": " : std::string()) << s << "\n";
}

namespace dottalk::bbs {
namespace {

constexpr std::size_t kMaxLine = 64 * 1024;   // per-request cap (defends against unbounded reads)

// Cascade guard for the simplex gate. The accept loop is serialized: one connection at a time. A
// client that connects and then waits for the next line (for example two agents each trying to hold
// a live chat through this one-at-a-time gate) would block recv_line forever and wedge the single
// slot, and every other client queues behind it indefinitely -- the "rabbit hole". A receive timeout
// makes an idle connection drop itself so the gate frees. Default ON; overridable via the
// DOTTALK_BBS_IDLE_TIMEOUT_SEC environment variable (0 disables). This does NOT bound a CHAT: the
// Ollama call happens server-side between reads, not while waiting on the client.
constexpr int kIdleTimeoutSec = 120;

int idle_timeout_sec() {
    if (const char* e = std::getenv("DOTTALK_BBS_IDLE_TIMEOUT_SEC")) {
        char* end = nullptr;
        long v = std::strtol(e, &end, 10);
        if (end != e && v >= 0 && v <= 86400) return static_cast<int>(v);
    }
    return kIdleTimeoutSec;
}

void set_recv_timeout(socket_t s, int seconds) {
    if (seconds <= 0) return;                  // 0 = disabled (blocking, legacy behavior)
#if defined(_WIN32)
    DWORD ms = static_cast<DWORD>(seconds) * 1000u;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
    timeval tv{}; tv.tv_sec = seconds; tv.tv_usec = 0;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof tv);
#endif
}

// ---- winsock lifecycle ----
struct NetInit {
    bool ok = true;
#if defined(_WIN32)
    NetInit()  { WSADATA w{}; ok = (WSAStartup(MAKEWORD(2,2), &w) == 0); }
    ~NetInit() { if (ok) WSACleanup(); }
#else
    // Ignore SIGPIPE so a client that disconnects mid-send does not terminate the daemon.
    // send() then returns -1/EPIPE, which send_all() already treats as a failed write.
    NetInit()  { ::signal(SIGPIPE, SIG_IGN); }
#endif
};

bool send_all(socket_t s, const char* p, std::size_t n) {
    while (n) {
        int m = ::send(s, p, static_cast<int>(n), kSendFlags);
        if (m <= 0) return false;
        p += m; n -= static_cast<std::size_t>(m);
    }
    return true;
}
bool send_line(socket_t s, const std::string& line) {
    std::string out = line; out += "\r\n";
    return send_all(s, out.data(), out.size());
}

// Read one line (up to kMaxLine), stripping trailing CR/LF. Returns false on close/error/overflow.
bool recv_line(socket_t s, std::string& out) {
    out.clear();
    char c;
    for (;;) {
        int m = ::recv(s, &c, 1, 0);
        if (m <= 0) return false;
        if (c == '\n') break;
        if (c != '\r') out.push_back(c);
        if (out.size() > kMaxLine) return false;
    }
    return true;
}

// ---- minimal HTTP/1.1 POST to a localhost plaintext endpoint (Ollama) ----
// Returns the response body; sets err and returns empty on failure.
std::string http_post_local(const char* host, std::uint16_t port,
                            const std::string& path, const std::string& body, std::string& err) {
    socket_t s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kBadSock) { err = "socket() failed"; return {}; }
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = htons(port);
    ::inet_pton(AF_INET, host, &addr.sin_addr);
    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        err = "connect to Ollama failed (is it running on 127.0.0.1:11434?)"; sock_close(s); return {};
    }
    std::string req =
        "POST " + path + " HTTP/1.1\r\n"
        "Host: " + std::string(host) + "\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: " + std::to_string(body.size()) + "\r\n"
        "Connection: close\r\n\r\n" + body;
    if (!send_all(s, req.data(), req.size())) { err = "send to Ollama failed"; sock_close(s); return {}; }

    std::string resp; char buf[4096];
    for (;;) {
        int m = ::recv(s, buf, sizeof buf, 0);
        if (m <= 0) break;                 // Connection: close -> read to EOF
        resp.append(buf, static_cast<std::size_t>(m));
    }
    sock_close(s);
    auto pos = resp.find("\r\n\r\n");
    if (pos == std::string::npos) { err = "malformed HTTP response from Ollama"; return {}; }
    return resp.substr(pos + 4);           // body (non-stream JSON)
}

// ---- capability check for the currently-acting member ----
bool require(socket_t s, const char* perm) {
    dottalk::identity::Decision d = dottalk::identity::agent_permitted(perm);
    if (!d.allowed()) { send_line(s, std::string("ERR ") + perm + " denied: " + d.reason); send_line(s, "."); return false; }
    return true;
}

// ---- one CHAT request -> Ollama -> reply ----
void do_chat(socket_t s, const std::string& model, const std::string& text) {
    if (!require(s, "chat.invoke")) return;
    json reqj = { {"model", model}, {"prompt", text}, {"stream", false} };
    std::string err;
    std::string body = http_post_local("127.0.0.1", 11434, "/api/generate", reqj.dump(), err);
    if (!err.empty()) { send_line(s, "ERR " + err); send_line(s, "."); return; }
    std::string reply;
    try { json j = json::parse(body); reply = j.value("response", std::string()); }
    catch (const std::exception& e) { send_line(s, std::string("ERR bad JSON from Ollama: ") + e.what()); send_line(s, "."); return; }
    send_line(s, "OK");
    // send the reply as data lines, then a lone "." terminator
    std::size_t start = 0;
    while (start <= reply.size()) {
        std::size_t nl = reply.find('\n', start);
        std::string ln = (nl == std::string::npos) ? reply.substr(start) : reply.substr(start, nl - start);
        if (ln == ".") ln = " .";           // dot-stuffing so a lone '.' isn't a terminator
        send_line(s, ln);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    send_line(s, ".");
}

// ---- BBS READ / POST over the wire (identity-bound author) ----
std::uint64_t current_member_id(int& kind_out) {
    // Delegate to the shared identity helper so the socket and the interactive CLI attribute
    // authorship identically (AIF-075).
    std::uint64_t id = 0;
    dottalk::identity::current_member(id, kind_out);
    return id;
}

// Member key for a post's author id; the engine's own guard posts are "system".
std::string author_label(const Post& p) {
    if (p.kind == 4) return "system";
    if (p.author_id == 0) return "unattributed";
    for (const auto& m : dottalk::identity::identity_store().members)
        if (m.id.value() == p.author_id) return m.key;
    return "member#" + std::to_string(p.author_id);
}

std::uint64_t thread_opener(const std::string& dir, std::uint64_t tid) {
    // read_board needs a board key; walk the boards rather than add a store API for one lookup.
    std::vector<dottalk::bbs::Board> boards; std::string err;
    if (!dottalk::bbs::list_boards(dir, boards, err)) return 0;
    for (const auto& b : boards) {
        std::vector<Thread> th; std::vector<Post> po;
        if (!read_board(dir, b.bkey, tid, 0, th, po, err)) continue;
        for (const auto& t : th) if (t.id == tid) return t.opened_by;
    }
    return 0;
}

void do_bbs(socket_t s, std::istringstream& iss) {
    std::string op; iss >> op;
    for (auto& c : op) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const std::string dir = dottalk::bbs::default_bbs_dir();
    std::string err;
    if (op == "BOARDS") {
        // AIF-191: a remote client has no store of its own to list, so the board list crosses
        // the wire too.  <board.key> post=<perm> <name>
        if (!require(s, "bbs.read")) return;
        std::vector<Board> boards;
        if (!list_boards(dir, boards, err)) { send_line(s, "ERR " + err); send_line(s, "."); return; }
        send_line(s, "OK");
        for (const auto& b : boards)
            send_line(s, b.bkey + " post=" + (b.postperm.empty() ? std::string("bbs.post") : b.postperm) + " " + b.name);
        send_line(s, ".");
    } else if (op == "READ") {
        if (!require(s, "bbs.read")) return;
        // AIF-176: READ <board> [THREAD <id>] [LAST <n>], and every line now says which
        // thread, when and WHO -- a turn-based client cannot tell whose move it is otherwise,
        // and a body that claims an author proves nothing.
        //   #<id> thr=<thread> at=<epoch> by=<member.key|system|unattributed> [closed] <body>
        std::string board; iss >> board;
        std::optional<std::uint64_t> thread; std::uint64_t last = 0;
        std::string kw;
        while (iss >> kw) {
            for (auto& c : kw) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (kw == "THREAD") { std::uint64_t v = 0; iss >> v; thread = v; }
            else if (kw == "LAST") { iss >> last; }
        }
        std::vector<Thread> th; std::vector<Post> po;
        if (!read_board(dir, board, thread, last, th, po, err)) { send_line(s, "ERR " + err); send_line(s, "."); return; }
        send_line(s, "OK");
        for (const auto& p : po) {
            bool closed = false;
            for (const auto& t : th) if (t.id == p.thread_id) { closed = (t.state == 2); break; }
            send_line(s, "#" + std::to_string(p.id) + " thr=" + std::to_string(p.thread_id) +
                         " at=" + std::to_string(p.post_at) + " by=" + author_label(p) +
                         (closed ? " [closed]" : "") + " " + p.body);
        }
        send_line(s, ".");
    } else if (op == "REPLY") {
        // AIF-176: REPLY <post.id> :: <body>. Same permission as the CLI (bbs.post); the
        // store refuses a closed thread and enforces the exchange cap.
        std::uint64_t parent = 0; iss >> parent;
        std::string rest; std::getline(iss, rest);
        auto sep = rest.find(":: ");
        if (parent == 0 || sep == std::string::npos) { send_line(s, "ERR REPLY needs: <post.id> :: <body>"); send_line(s, "."); return; }
        if (!require(s, "bbs.post")) return;
        int kind = 0; std::uint64_t author = current_member_id(kind);
        std::uint64_t pid = 0;
        if (!reply_to(dir, parent, rest.substr(sep + 3), author, kind, pid, err)) { send_line(s, "ERR " + err); send_line(s, "."); return; }
        send_line(s, "OK replied #" + std::to_string(pid)); send_line(s, ".");
    } else if (op == "CLOSE") {
        // AIF-176: CLOSE <thread.id> -- the thread's opener or the owner may end it.
        std::uint64_t tid = 0; iss >> tid;
        if (tid == 0) { send_line(s, "ERR CLOSE needs: <thread.id>"); send_line(s, "."); return; }
        int kind = 0; const std::uint64_t me = current_member_id(kind);
        if (!dottalk::identity::is_owner_member(dottalk::identity::acting_member_key()) &&
            thread_opener(dir, tid) != me) { send_line(s, "ERR CLOSE is for the thread's opener or the owner"); send_line(s, "."); return; }
        if (!close_thread(dir, tid, err)) { send_line(s, "ERR " + err); send_line(s, "."); return; }
        send_line(s, "OK closed thread " + std::to_string(tid)); send_line(s, ".");
    } else if (op == "POST") {
        std::string board; iss >> board;
        std::string rest; std::getline(iss, rest);
        auto sep = rest.find(" :: ");
        if (board.empty() || sep == std::string::npos) { send_line(s, "ERR POST needs: <board> <subject> :: <body>"); send_line(s, "."); return; }
        // Honor the board's own POSTPERM (e.g. board.guestbook -> bbs.guest) instead of a single
        // global bbs.post. Unknown/legacy boards fall back to bbs.post; post_new rejects the
        // read-only board.governance regardless.
        std::string need = dottalk::bbs::board_postperm(dir, board);
        if (need.empty()) need = "bbs.post";
        if (!require(s, need.c_str())) return;
        std::string subject = rest.substr(0, sep);
        // trim leading space
        std::size_t b = subject.find_first_not_of(' '); if (b != std::string::npos) subject = subject.substr(b);
        std::string body = rest.substr(sep + 4);
        int kind = 0; std::uint64_t author = current_member_id(kind);
        std::uint64_t pid = 0;
        if (!post_new(dir, board, subject, body, author, kind, pid, err)) { send_line(s, "ERR " + err); send_line(s, "."); return; }
        send_line(s, "OK posted #" + std::to_string(pid)); send_line(s, ".");
    } else {
        send_line(s, "ERR BBS BOARDS|READ|POST|REPLY|CLOSE"); send_line(s, ".");
    }
}

// ---- CONCH: the lease lock (AIF-195, slice C1) ----
// The permission is checked HERE, before the board sees the line (ruling C-i): the address is
// never the gate, because tailscale serve forwards tailnet clients to 127.0.0.1. BREAK needs
// conch.break AND the owner member (ruling C-l). The board itself never blocks (C-f).
void do_conch(socket_t s, std::istringstream& iss) {
    std::string rest; std::getline(iss, rest);
    std::istringstream peek(rest); std::string op; peek >> op;
    for (auto& c : op) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const std::string perm = dottalk::bbs::conch::required_perm(op);
    if (!perm.empty() && !require(s, perm.c_str())) return;
    const std::string member = dottalk::identity::acting_member_key();
    if (op == "BREAK" && !dottalk::identity::is_owner_member(member)) {
        send_line(s, "ERR CONCH BREAK is owner-only"); send_line(s, "."); return;
    }
    for (std::string ln : dottalk::bbs::conch::daemon_board().handle(member, rest)) {
        if (ln == ".") ln = " .";
        send_line(s, ln);
    }
    send_line(s, ".");
}

// ---- the failed-login limit (AIF-179; include/bbs/login_limit.hpp) ----
// A name as the daemon log may show it: a caller chose it, so no control bytes and a bounded length.
std::string log_name(const std::string& n) {
    std::string out;
    for (unsigned char c : n.substr(0, 64)) out.push_back(c < 0x20 || c > 0x7e ? '?' : static_cast<char>(c));
    return out;
}

// True (and answered) when this name is paused. The credential is then not looked at.
bool refuse_paused(socket_t s, LoginLimiter& limiter, const LoginLimiter::Caller& who) {
    const std::uint64_t left = limiter.paused_for(who);
    if (left == 0) return false;
    const std::uint64_t minutes = (left + 59) / 60;
    send_line(s, "ERR too many failed logins; try again in " + std::to_string(minutes) +
                 (minutes == 1 ? " minute" : " minutes"));
    send_line(s, ".");
    return true;
}

void note_failed_login(LoginLimiter& limiter, const LoginLimiter::Caller& who) {
    const std::string name = log_name(who.name);
    if (limiter.failed(who)) {
        dottalk::identity::audit::record({"REFUSED", "REFUSED", "", "too many failed sign-ins: this name is paused", who.name, {}});
        print_info("BBS", "failed logins for " + name + " reached the limit of " +
                          std::to_string(limiter.limit_for(who)) + "; logins under that name are paused");
        dottalk::selfdoc::record_event("runtime", "bbs_login_paused", name, "failed-login limit reached", {});
    } else {
        print_info("BBS", "failed login for " + name + " (" + std::to_string(limiter.count(who)) + " of " +
                          std::to_string(limiter.limit_for(who)) + ")");
    }
}

// ---- where a connection came from, for the audit log ----
std::string peer_address(socket_t s) {
    sockaddr_storage a{};
    socklen_t n = sizeof a;
    char host[64] = {};
    if (::getpeername(s, reinterpret_cast<sockaddr*>(&a), &n) != 0) return {};
    if (::getnameinfo(reinterpret_cast<sockaddr*>(&a), n, host, sizeof host, nullptr, 0, NI_NUMERICHOST) != 0) return {};
    return host;
}

// ---- handle one authenticated connection; returns true if server should shut down ----
bool handle_conn(socket_t s, const std::string& model, const std::string& operator_key, LoginLimiter& limiter) {
    bool shutdown = false;
    struct Tell {     // a log that cannot be written stops nothing, and is not kept quiet either
        ~Tell() {
            if (const std::string why = dottalk::identity::audit::take_problem(); !why.empty())
                print_info("BBS", "the audit log could not be written: " + why);
            dottalk::identity::audit::set_address("");
        }
    } tell;
    dottalk::identity::audit::set_address(peer_address(s));
    // 0) See the catalog as it is on disk NOW (AIF-191). The CLI shares this store and writes
    //    it directly (USER INVITE / PASSWD / ADD); without this the daemon answers from the copy
    //    it booted with, and its own write (SETUP) would put that stale copy back on disk.
    //    A failed reload keeps the store we have; the reason goes to the daemon log.
    {
        std::string rerr;
        if (!dottalk::identity::reload_identity_store(rerr))
            print_info("BBS", "identity reload skipped: " + rerr);
    }
    // 1) AUTH gate -- must be first line. The one other first line is SETUP (AIF-191).
    std::string line;
    if (!recv_line(s, line)) return false;
    {
        std::istringstream iss(line); std::string cmd, member, token;
        iss >> cmd >> member >> token;
        for (auto& c : cmd) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (cmd == "SETUP") {
            // SETUP <member> <setup-code> <new-password>: redeem a USER INVITE code from a remote
            // client and store the member's own password in one step, then close. It never logs
            // in; the client reconnects with AUTH. Neither secret is logged.
            std::string pw, extra; iss >> pw;
            if (member.empty() || token.empty() || pw.empty() || (iss >> extra)) {
                send_line(s, "ERR SETUP <member> <setup-code> <new-password> (no spaces in the password)"); send_line(s, ".");
                return false;
            }
            // A setup code is a credential, so a wrong one counts like a wrong password. A refusal
            // of the NEW password (too short) does not.
            const LoginLimiter::Caller who = login_caller(member);
            if (refuse_paused(s, limiter, who)) return false;
            const dottalk::identity::AdminResult r = dottalk::identity::redeem_invite(member, token, pw);
            if (r.ok) limiter.succeeded(who);
            else if (r.credential_refused) note_failed_login(limiter, who);
            send_line(s, (r.ok ? "OK " : "ERR ") + r.message); send_line(s, ".");
            dottalk::selfdoc::record_event("runtime", "bbs_serve_setup", member,
                r.ok ? "setup code redeemed over the socket" : "setup refused over the socket", {});
            return false;
        }
        if (cmd != "AUTH" || member.empty() || token.empty()) { send_line(s, "ERR AUTH <member> <token> required first"); send_line(s, "."); return false; }
        const LoginLimiter::Caller who = login_caller(member);
        if (refuse_paused(s, limiter, who)) return false;
        dottalk::identity::AdminResult r = dottalk::identity::login(member, token,
            dottalk::identity::LoginChannel::Socket);   // Argon2id verify (M3); never bootstrap (AIF-179)
        if (!r.ok) {
            note_failed_login(limiter, who);
            send_line(s, "ERR auth failed"); send_line(s, ".");   // do not leak which of member/token was wrong
            return false;
        }
        limiter.succeeded(who);
        send_line(s, "OK " + dottalk::identity::acting_member_key()); send_line(s, ".");
    }
    // 2) command loop
    while (recv_line(s, line)) {
        std::istringstream iss(line); std::string cmd; iss >> cmd;
        std::string U = cmd; for (auto& c : U) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (U == "QUIT" || U.empty()) break;
        if (U == "CHAT")  { std::string text; std::getline(iss, text); if (!text.empty() && text[0]==' ') text.erase(0,1); do_chat(s, model, text); }
        else if (U == "BBS") { do_bbs(s, iss); }
        else if (U == "CONCH") { do_conch(s, iss); }
        else if (U == "SHUTDOWN") {
            if (dottalk::identity::is_owner_member(dottalk::identity::acting_member_key())) { send_line(s, "OK shutting down"); send_line(s, "."); shutdown = true; break; }
            send_line(s, "ERR SHUTDOWN is owner-only"); send_line(s, ".");
        }
        else { send_line(s, "ERR unknown command"); send_line(s, "."); }
    }
    // (M5) intake: write a proof/run transcript for this agent session.
    dottalk::selfdoc::record_event("runtime", "bbs_serve_session",
        dottalk::identity::acting_member_key(), "agent connection handled", {});
    // 3) drop this connection's session; restore the operator between connections
    dottalk::identity::logout();
    dottalk::identity::set_acting_member(operator_key);
    return shutdown;
}

} // namespace

bool store_ready(std::string& err) {
    std::string detail;
    bool absent = false;
    err.clear();
    const auto note = [&](const std::string& what) { err += (err.empty() ? "" : "; ") + what; };
    if (bbs_store_state(default_bbs_dir(), detail) != StoreState::Ready) note(detail);
    if (!dottalk::identity::identity_catalog_ready(dottalk::identity::default_identity_dir(), absent, detail)) note(detail);
    return err.empty();
}

bool init_store(std::vector<std::string>& made, std::string& err) {
    std::string detail;
    bool absent = false;
    // Look at both before writing either, so half a loss is never topped up with new tables.
    const StoreState boards = bbs_store_state(default_bbs_dir(), detail);
    if (boards == StoreState::Partial) { err = detail + ". Restore from a backup; nothing was changed"; return false; }
    const bool members = dottalk::identity::identity_catalog_ready(dottalk::identity::default_identity_dir(), absent, detail);
    if (!members && !absent) { err = detail + ". Restore from a backup; nothing was changed"; return false; }
    if (!members) {
        if (!dottalk::identity::init_identity_store(err)) return false;
        made.push_back("a starter member list with no passwords in " + dottalk::identity::default_identity_dir());
    }
    if (boards == StoreState::Absent) {
        if (!ensure_bbs_tables(default_bbs_dir(), err)) return false;
        made.push_back("empty BBS tables in " + default_bbs_dir());
    }
    return true;
}

bool serve(std::uint16_t port, const std::string& model, std::string& err) {
    if (!store_ready(err)) {
        err = "REFUSED TO START: " + err + ". Restore the files from a backup. "
              "Only for a new BBS: BBS INIT, or dottalk_bbsd --init-store";
        return false;
    }
    NetInit net;
#if defined(_WIN32)
    if (!net.ok) { err = "WSAStartup failed"; return false; }
#endif
    const std::string operator_key = dottalk::identity::acting_member_key();   // saved; restored on exit

    socket_t srv = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (srv == kBadSock) { err = "socket() failed"; return false; }
    // Exclusive port ownership. On Windows, SO_REUSEADDR lets a SECOND process co-bind the same
    // addr:port and silently hijack/split connections -- that is what produced the double-daemon
    // instances. SO_EXCLUSIVEADDRUSE makes a second instance fail bind() loudly ("address in use")
    // instead. POSIX has no such hijack (SO_REUSEADDR there only rebinds a TIME_WAIT port and cannot
    // steal an active listener), so it stays the right choice for fast restart.
    int yes = 1;
#if defined(_WIN32)
    ::setsockopt(srv, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&yes), sizeof yes);
#else
    ::setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof yes);
#endif

    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = htons(port);
    // LOOPBACK ONLY. Never INADDR_ANY -- this is the network-exposure boundary.
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        err = "bind 127.0.0.1:" + std::to_string(port) + " failed (err " + std::to_string(sock_errno()) + ")";
        sock_close(srv); return false;
    }
    if (::listen(srv, 4) != 0) { err = "listen failed"; sock_close(srv); return false; }

    print_info("BBS SERVE", "listening on 127.0.0.1:" + std::to_string(port) + "  model=" + model +
                            "  (loopback only; Ctrl-C or owner SHUTDOWN to stop)");

    const int idle = idle_timeout_sec();
    if (idle > 0)
        print_info("BBS SERVE", "simplex cascade guard: idle connections drop after " +
                                std::to_string(idle) + "s (DOTTALK_BBS_IDLE_TIMEOUT_SEC to change; 0 = off)");

    std::string limit_warning;
    const LoginLimits limits = login_limits_from_env(limit_warning);
    LoginLimiter limiter(limits);
    if (!limit_warning.empty()) print_info("BBS SERVE", "WARNING: " + limit_warning);
    print_info("BBS SERVE", "failed logins in a row before a pause: people " + std::to_string(limits.human_max) +
                            " (DOTTALK_BBS_MAX_FAILED_LOGINS_HUMAN), AI and services " + std::to_string(limits.ai_max) +
                            " (DOTTALK_BBS_MAX_FAILED_LOGINS_AI); pause " + std::to_string(limits.pause_min) +
                            " min (DOTTALK_BBS_LOGIN_PAUSE_MINUTES)");

    bool stop = false;
    while (!stop) {
        socket_t c = ::accept(srv, nullptr, nullptr);
        if (c == kBadSock) { continue; }
        set_recv_timeout(c, idle);                     // cascade guard: no client may wedge the gate
        stop = handle_conn(c, model, operator_key, limiter);    // serialized: one connection at a time
        sock_close(c);
    }
    sock_close(srv);
    dottalk::identity::set_acting_member(operator_key);   // ensure operator restored
    print_info("BBS SERVE", "stopped");
    return true;
}

} // namespace dottalk::bbs
