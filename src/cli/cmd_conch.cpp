// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: DOT|CONCH
// project: project.bbs.cooperation
// lane: AIF-195
// owner: member.derald
// status: experimental

// src/cli/cmd_conch.cpp
// @dottalk.usage v1
// owner: DOT|CONCH
// command: CONCH
// category: integration
// status: experimental
// noargs: execute
// effect: mixed
// mutates: none
// usage-access: CONCH USAGE
// summary:
//   Talk to the conch, the lease lock the BBS daemon (dottalk_bbsd) keeps for
//   each shared git repository. Taking the conch is like checking out a library
//   book: one holder at a time, a due time (TTL), renew before it runs out,
//   give it back when done, and a queue of people waiting. CONCH with no
//   arguments shows every key.
//
// usage:
//   CONCH                              same as CONCH STATUS
//   CONCH STATUS [<key>]               every key (or one): FREE, or HELD by whom
//   CONCH QUEUE <key>                  who is waiting, in order
//   CONCH TAKE <key> [TTL <s>] [AS <session>] [WAIT <s>] [:: <reason>]
//                                      check it out; WAIT keeps a queued ticket
//                                      alive for up to <s> seconds
//   CONCH RENEW <key> [<lease>]        extend your lease (default: the one you took here)
//   CONCH RELEASE <key> [<lease>]      give it back
//   CONCH WAIT <key> <ticket>          keep your place in the queue (every 60 s)
//   CONCH LEAVE <key> <ticket>         leave the queue
//   CONCH BREAK <key> :: <reason>      owner only: take it back from the holder
//   CONCH LOG [<key>] [LAST <n>] [MEMBER <m>] [EVENT <e>] [ALL]
//                                      the history: who took, renewed, released,
//                                      queued, expired or broke it, newest last
//   CONCH NOTE <key> FALLBACK :: <detail>
//                                      record a landing that ran on the local rule
//                                      while the daemon was down (scripts do this)
//   CONCH MEMBER [<member.key>]        show or set the member this session uses
//   CONCH WHO                          member, token source and daemon address
//   CONCH USAGE                        this text (also CONCH HELP, CONCH ?)
//
// examples:
//   CONCH STATUS
//   CONCH TAKE git:ccode TTL 600 :: landing the TPC-H round
//   CONCH TAKE git:ccode WAIT 300
//   CONCH RENEW git:ccode
//   CONCH RELEASE git:ccode
//   CONCH LOG git:ccode LAST 50
//   CONCH LOG EVENT BREAK
//
// notes:
//   AIF-195 slice C2. The daemon is the only librarian (ruling C-g): this
//   command is a socket client and never writes the conch tables, even though
//   the CLI could open them. Each call connects to 127.0.0.1 (port 8765, or
//   DOTTALK_BBS_PORT), sends AUTH, one CONCH line and QUIT, so it never holds
//   the daemon's one-at-a-time gate between commands.
//   Credentials: the member is X64BASE_CONCH_MEMBER, else CONCH MEMBER, else
//   the CLI's logged-in member. The secret is X64BASE_CONCH_TOKEN, else the
//   member's token file (X64BASE_BBS_STATE/tokens, else
//   %LOCALAPPDATA%\x64base\bbs\tokens, else ~/.local/share/x64base/bbs/tokens;
//   the owner writes it with USER TOKEN <member>), else, for the member this
//   CLI is logged in as (USER LOGIN), that member's password, asked once with
//   no echo and kept in memory for this session only. Never run USER TOKEN on
//   the owner: it replaces the owner's password. Secrets are never printed.
//   STATUS, QUEUE and LOG need no daemon credential: without one (or with the
//   daemon down) they read the conch tables directly, read only, under this
//   session's bbs.read, and say so.
//   The daemon checks permissions: conch.take for TAKE/RENEW/RELEASE/WAIT/LEAVE/
//   NOTE, bbs.read for STATUS/QUEUE/LOG, conch.break plus the owner for BREAK.
//   LOG (AIF-195 C4) reads the daemon's SYSCONLOG audit table: default the newest
//   20 rows, at most 200; RENEW rows (one every TTL/3) only with ALL or EVENT
//   RENEW. Times are shown in this computer's local time; the table keeps UTC.
//   A lease taken here is not renewed in the background: RENEW it, or it
//   expires at its due time and the next in line gets it. Scripts use
//   tools/git/Assert-GitReady.ps1 -Conch, which keeps a renew loop running.
//   Daemon down: CONCH says so and changes nothing; the git landing gate falls
//   back to its local lock checks with a warning (ruling C-j).
//   Credit: "the conch" is from William Golding, Lord of the Flies (1954).
//
// risk:
//   mutates_table_data: no
//   network: loopback only
//   executes_model_output: no
//
// related:
//   BBS
//   USER TOKEN
//
// @dottalk.end

// Sockets first: winsock2.h must come before anything that pulls in windows.h.
// This is a small local line-protocol client. When the shared BBS client from
// the BBS REMOTE lane (bbs_client) lands on development, switch to it.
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

#include "bbs/bbs_store.hpp"           // default_bbs_dir (read-only view)
#include "bbs/conch_lease.hpp"          // read_view (read-only view)
#include "cli/command_output.hpp"
#include "cli/console_secret.hpp"       // read_secret_no_echo (logged-in member's password)
#include "identity/identity_admin.hpp"   // acting_member_key, principal_key, agent_permitted
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

using cli::cmdout::print_line;

#if defined(_WIN32)
using conch_sock = SOCKET;
const conch_sock kBadSock = INVALID_SOCKET;
void sock_close(conch_sock s) { ::closesocket(s); }
#else
using conch_sock = int;
const conch_sock kBadSock = -1;
void sock_close(conch_sock s) { ::close(s); }
#endif
#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;
#endif

constexpr const char* kLoopback = "127.0.0.1";
constexpr int kDefaultPort = 8765;
constexpr int kReplyTimeoutSec = 30;     // a CHAT on the daemon's serialized loop can delay us
constexpr int kWaitPollSec = 30;         // well inside the daemon's 60 s keep-alive

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string trim(const std::string& s) {
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

int bbs_port() {
    if (const char* e = std::getenv("DOTTALK_BBS_PORT")) {
        char* end = nullptr;
        long v = std::strtol(e, &end, 10);
        if (end != e && v > 0 && v < 65536) return static_cast<int>(v);
    }
    return kDefaultPort;
}
std::string endpoint_text() { return std::string(kLoopback) + ":" + std::to_string(bbs_port()); }

// Same order as bbs_token_dir() in cmd_user.cpp (USER TOKEN writes there).
std::filesystem::path token_dir() {
    namespace fs = std::filesystem;
    if (const char* s = std::getenv("X64BASE_BBS_STATE"); s && *s) return fs::path(s) / "tokens";
    if (const char* l = std::getenv("LOCALAPPDATA"); l && *l) return fs::path(l) / "x64base" / "bbs" / "tokens";
    const char* h = std::getenv("HOME");
    return fs::path(h ? h : ".") / ".local" / "share" / "x64base" / "bbs" / "tokens";
}

struct ConchSession {
    std::string member;                                  // CONCH MEMBER
    std::map<std::string, std::uint64_t> leases;         // key -> lease taken in this session
    std::map<std::string, std::uint64_t> tickets;        // key -> queue ticket from this session
    std::map<std::string, std::string> secrets;          // member -> password typed in this session (memory only)
};
ConchSession& session() { static ConchSession s; return s; }

std::string resolve_member() {
    if (const char* e = std::getenv("X64BASE_CONCH_MEMBER"); e && *e) return e;
    if (!session().member.empty()) return session().member;
    return dottalk::identity::acting_member_key();
}

// Returns the token, or "" with `source` saying where it looked.
std::string resolve_token(const std::string& member, std::string& source) {
    if (const char* e = std::getenv("X64BASE_CONCH_TOKEN"); e && *e) { source = "X64BASE_CONCH_TOKEN"; return trim(e); }
    const std::filesystem::path p = token_dir() / (member + ".token");
    source = p.string();
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    std::string tok((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return trim(tok);
}

bool field_ok(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (std::isspace(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) < 0x20) return false;
    return true;
}

struct NetUp {
    bool ok = true;
#if defined(_WIN32)
    NetUp()  { WSADATA w{}; ok = (::WSAStartup(MAKEWORD(2, 2), &w) == 0); }
    ~NetUp() { if (ok) ::WSACleanup(); }
#endif
};

void set_timeout(conch_sock s, int seconds) {
#if defined(_WIN32)
    DWORD ms = static_cast<DWORD>(seconds) * 1000u;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
    timeval tv{}; tv.tv_sec = seconds;
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof tv);
#endif
}

bool send_all(conch_sock s, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int n = ::send(s, data.data() + sent, static_cast<int>(data.size() - sent), kSendFlags);
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

// Reads one framed response (lines up to a lone "."). Un-stuffs " ." lines.
bool read_block(conch_sock s, std::string& buf, std::vector<std::string>& lines) {
    lines.clear();
    char tmp[4096];
    for (;;) {
        std::size_t nl;
        while ((nl = buf.find('\n')) != std::string::npos) {
            std::string ln = buf.substr(0, nl);
            buf.erase(0, nl + 1);
            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
            if (ln == ".") return true;
            if (ln == " .") ln = ".";
            lines.push_back(ln);
        }
        const int n = ::recv(s, tmp, sizeof tmp, 0);
        if (n <= 0) return false;
        buf.append(tmp, static_cast<std::size_t>(n));
        if (buf.size() > 1024 * 1024) return false;
    }
}

struct Reply {
    bool reached = false;          // the daemon answered at all
    std::string error;             // transport / auth problem, already worded for the user
    std::vector<std::string> lines;
};

bool is_read_op(const std::string& rest) {
    std::istringstream ls(rest);
    std::string op; ls >> op; op = upper(op);
    return op.empty() || op == "STATUS" || op == "QUEUE" || op == "LOG";
}

// STATUS / QUEUE / LOG straight from the conch tables this CLI shares with the daemon, read only
// (ruling C-g: only the daemon writes them). Used when there is no daemon credential, or the
// daemon does not answer. Gated by this CLI session's own bbs.read.
Reply local_view(const std::string& rest, const std::string& why) {
    Reply r;
    const dottalk::identity::Decision d = dottalk::identity::agent_permitted("bbs.read");
    if (!d.allowed()) { r.error = "bbs.read denied for " + dottalk::identity::acting_member_key() + ": " + d.reason; return r; }
    r.reached = true;
    r.lines = dottalk::bbs::conch::read_view(dottalk::bbs::default_bbs_dir(), rest,
                                             static_cast<std::uint64_t>(std::time(nullptr)));
    if (!why.empty()) r.lines.insert(r.lines.begin() + (r.lines.empty() ? 0 : 1), "(" + why + ")");
    return r;
}

// The secret to AUTH with: a token (env or file), or, for the member this CLI is logged in as,
// that member's password, asked once with no echo and kept in memory for this session only.
// Read verbs pass may_prompt=false: STATUS / QUEUE / LOG never ask for a password; with no
// token and no password given yet this session they read the tables instead.
// Never USER TOKEN on the owner: it would replace the owner's password.
std::string resolve_secret(const std::string& member, std::string& why_not, bool may_prompt = true) {
    std::string source;
    std::string tok = resolve_token(member, source);
    if (!tok.empty()) return tok;
    const bool logged_in_as = dottalk::identity::session_authenticated() &&
                              dottalk::identity::principal_key() == member;
    if (logged_in_as) {
        auto it = session().secrets.find(member);
        if (it != session().secrets.end()) return it->second;
        if (!may_prompt) { why_not = "no token file for " + member + " and no password given yet this session"; return {}; }
        if (!cli::console::can_prompt_for_secret()) {
            why_not = "no token file for " + member + " and no console to ask for its password (looked in " + source + ")";
            return {};
        }
        std::string pw;
        const std::string prompt = "Password for " + member + " (sent only to the local BBS daemon): ";
        if (!cli::console::read_secret_no_echo(prompt.c_str(), pw) || pw.empty()) { why_not = "no password given"; return {}; }
        session().secrets[member] = pw;
        return pw;
    }
    if (dottalk::identity::is_owner_member(member))
        why_not = "no token file for " + member + " (looked in " + source + "). Log in first (USER LOGIN " + member +
                  ") and CONCH asks for your password, or set X64BASE_CONCH_MEMBER to a service member. Do not run "
                  "USER TOKEN on the owner: it replaces the owner's password.";
    else
        why_not = "no token for " + member + " (looked in " + source + "); the owner writes one with USER TOKEN " +
                  member + ", or set X64BASE_CONCH_TOKEN";
    return {};
}

Reply request_daemon(const std::string& rest);

Reply request(const std::string& rest) {
    const bool read_op = is_read_op(rest);
    const std::string member = resolve_member();
    std::string why_not;
    const std::string secret = field_ok(member) ? resolve_secret(member, why_not, !read_op) : std::string();
    if (secret.empty() && read_op && field_ok(member) && why_not != "no password given")
        return local_view(rest, "read from the tables: no daemon credential for " + member);
    if (secret.empty()) {
        Reply r;
        r.error = field_ok(member) ? why_not : "no member to authenticate as (CONCH MEMBER <member.key>, or X64BASE_CONCH_MEMBER)";
        return r;
    }
    Reply r = request_daemon(rest);
    if (!r.reached && read_op) {
        std::string why = r.error;
        if (const std::size_t p = why.find("; nothing was changed"); p != std::string::npos) why.erase(p);
        return local_view(rest, "read from the tables: " + why);
    }
    if (r.error.rfind("AUTH as", 0) == 0) session().secrets.erase(member);   // a wrong password is asked again
    return r;
}

// One round trip: connect, AUTH, CONCH <rest>, QUIT.
Reply request_daemon(const std::string& rest) {
    Reply r;
    const std::string member = resolve_member();
    std::string why_not;
    const std::string token = resolve_secret(member, why_not);
    if (token.empty()) { r.error = why_not; return r; }
    if (!field_ok(token)) {
        r.error = "the secret for " + member + " has spaces or control characters, which the daemon's line protocol "
                  "cannot carry; use a token (USER TOKEN, never on the owner) or X64BASE_CONCH_MEMBER";
        session().secrets.erase(member);
        return r;
    }

    NetUp net;
    if (!net.ok) { r.error = "network stack did not start"; return r; }
    conch_sock s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kBadSock) { r.error = "socket() failed"; return r; }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<std::uint16_t>(bbs_port()));
    ::inet_pton(AF_INET, kLoopback, &addr.sin_addr);
    if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        sock_close(s);
        r.error = "the BBS daemon is not reachable on " + endpoint_text() +
                  " (dottalk_bbsd down?); nothing was changed";
        return r;
    }
    set_timeout(s, kReplyTimeoutSec);
    std::string buf;
    std::vector<std::string> lines;
    if (!send_all(s, "AUTH " + member + " " + token + "\n") || !read_block(s, buf, lines)) {
        sock_close(s); r.error = "the daemon on " + endpoint_text() + " did not answer AUTH"; return r;
    }
    r.reached = true;
    if (lines.empty() || lines[0].rfind("OK", 0) != 0) {
        sock_close(s);
        r.error = "AUTH as " + member + " refused by the daemon (" + (lines.empty() ? std::string("no reply") : lines[0]) + ")";
        return r;
    }
    if (!send_all(s, "CONCH " + rest + "\n") || !read_block(s, buf, r.lines)) {
        sock_close(s); r.error = "the daemon dropped the connection during CONCH"; return r;
    }
    send_all(s, "QUIT\n");
    sock_close(s);
    return r;
}

void print_reply(const Reply& r) {
    if (!r.error.empty()) { print_line("CONCH: " + r.error); return; }
    for (const auto& ln : r.lines) print_line(ln);
}

// "name=value" from a reply line.
bool field_u64(const std::string& line, const std::string& name, std::uint64_t& out) {
    const std::string pat = " " + name + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string::npos) return false;
    std::size_t i = p + pat.size(), j = i;
    while (j < line.size() && std::isdigit(static_cast<unsigned char>(line[j]))) ++j;
    if (j == i) return false;
    out = std::strtoull(line.substr(i, j - i).c_str(), nullptr, 10);
    return true;
}

// Remember what the daemon handed this session, so RENEW/RELEASE need no number.
void remember(const std::string& key, const Reply& r) {
    for (const auto& ln : r.lines) {
        std::uint64_t n = 0;
        if (ln.rfind("OK GRANTED ", 0) == 0 && field_u64(ln, "lease", n)) { session().leases[key] = n; session().tickets.erase(key); }
        else if (ln.rfind("OK QUEUED ", 0) == 0 && field_u64(ln, "ticket", n)) session().tickets[key] = n;
        else if (ln.rfind("OK RELEASED ", 0) == 0 || ln.rfind("ERR BROKEN ", 0) == 0 ||
                 ln.rfind("ERR EXPIRED ", 0) == 0 || ln.rfind("ERR RELEASED ", 0) == 0) session().leases.erase(key);
        else if (ln.rfind("OK LEFT ", 0) == 0 || ln.rfind("ERR NO TICKET ", 0) == 0) session().tickets.erase(key);
    }
}

std::string default_session_name() {
    std::string host;
    if (const char* h = std::getenv("COMPUTERNAME")) host = h;
    else if (const char* h2 = std::getenv("HOSTNAME")) host = h2;
#if defined(_WIN32)
    const unsigned long pid = static_cast<unsigned long>(::GetCurrentProcessId());
#else
    const unsigned long pid = static_cast<unsigned long>(::getpid());
#endif
    std::string s = "cli";
    if (!host.empty()) s += "-" + host;
    s += "-" + std::to_string(pid);
    for (char& c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '.' || c == '_' || c == '-' || c == ':' || c == '/')) c = '_';
    }
    if (s.size() > 64) s.resize(64);
    return s;
}

// One LOG row from the daemon ("id=.. ts=<epoch> key=.. event=.. member=.. lease=.. session=..
// [detail=...]") as a readable line in local time. detail is last and may hold spaces.
std::string field_text(const std::string& line, const std::string& name) {
    const std::string pat = name + "=";
    std::size_t p = std::string::npos;
    if (line.rfind(pat, 0) == 0) p = 0;
    else if (const std::size_t q = line.find(" " + pat); q != std::string::npos) p = q + 1;
    if (p == std::string::npos) return {};
    p += pat.size();
    if (name == "detail") return line.substr(p);
    const std::size_t e = line.find(' ', p);
    return line.substr(p, e == std::string::npos ? std::string::npos : e - p);
}

std::string local_time(std::uint64_t epoch) {
    const std::time_t tt = static_cast<std::time_t>(epoch);
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s(&tmv, &tt);
#else
    localtime_r(&tt, &tmv);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tmv);
    return buf;
}

void print_log(const Reply& r) {
    if (!r.error.empty() || r.lines.empty() || r.lines[0].rfind("OK LOG", 0) != 0) { print_reply(r); return; }
    print_line(r.lines[0] + "  (local time)");
    for (std::size_t i = 1; i < r.lines.size(); ++i) {
        const std::string& ln = r.lines[i];
        if (ln.rfind("id=", 0) != 0) { print_line(ln); continue; }
        const std::uint64_t ts = std::strtoull(field_text(ln, "ts").c_str(), nullptr, 10);
        std::ostringstream os;
        os << "  #" << std::left << std::setw(5) << field_text(ln, "id") << " " << local_time(ts) << "  "
           << std::setw(20) << field_text(ln, "key") << " " << std::setw(8) << field_text(ln, "event") << " "
           << field_text(ln, "member");
        const std::string lease = field_text(ln, "lease");
        if (!lease.empty() && lease != "0") os << " lease " << lease;
        const std::string ses = field_text(ln, "session");
        if (!ses.empty() && ses != "-") os << " [" << ses << "]";
        const std::string det = field_text(ln, "detail");
        if (!det.empty()) os << "  " << det;
        print_line(os.str());
    }
}

void show_usage() {
    print_line("Usage:");
    print_line("  CONCH [STATUS [<key>]]           every key (or one): FREE, or HELD by whom");
    print_line("  CONCH QUEUE <key>                who is waiting, in order");
    print_line("  CONCH TAKE <key> [TTL <s>] [AS <session>] [WAIT <s>] [:: <reason>]");
    print_line("  CONCH RENEW <key> [<lease>]      extend your lease (default: the one taken here)");
    print_line("  CONCH RELEASE <key> [<lease>]    give it back");
    print_line("  CONCH WAIT <key> [<ticket>]      keep your place in the queue (every 60 s)");
    print_line("  CONCH LEAVE <key> [<ticket>]     leave the queue");
    print_line("  CONCH BREAK <key> :: <reason>    owner only: take it back from the holder");
    print_line("  CONCH LOG [<key>] [LAST <n>] [MEMBER <m>] [EVENT <e>] [ALL]   history, newest last");
    print_line("  CONCH NOTE <key> FALLBACK :: <detail>   record a local-rule landing (scripts do this)");
    print_line("  CONCH MEMBER [<member.key>]      show or set the member this session uses");
    print_line("  CONCH WHO                        member, token source, daemon address");
    print_line("Notes:");
    print_line("  - The BBS daemon (dottalk_bbsd) is the only keeper; this is a client. Default TTL 900 s.");
    print_line("  - A lease taken here is not renewed for you: RENEW it, or it expires and passes on.");
    print_line("  - Token: X64BASE_CONCH_TOKEN, else the member's token file from USER TOKEN, else (logged in)");
    print_line("    your password, asked once. Never printed. STATUS/QUEUE/LOG read the tables without one.");
}

void show_who() {
    const std::string member = resolve_member();
    std::string source;
    const std::string tok = resolve_token(member, source);
    print_line("CONCH member : " + member + (std::getenv("X64BASE_CONCH_MEMBER") ? "  (X64BASE_CONCH_MEMBER)" :
                                             !session().member.empty() ? "  (CONCH MEMBER)" : "  (logged-in member)"));
    const bool pw = tok.empty() && dottalk::identity::session_authenticated() && dottalk::identity::principal_key() == member;
    print_line("CONCH token  : " + std::string(tok.empty() ? "NOT FOUND in " : "found in ") + source +
               (pw ? (session().secrets.count(member) ? "  (using the password typed this session)"
                                                       : "  (TAKE etc. will ask for your password)") : ""));
    print_line("CONCH daemon : " + endpoint_text());
    for (const auto& [k, n] : session().leases)  print_line("CONCH holding: " + k + " lease=" + std::to_string(n) + " (taken in this session)");
    for (const auto& [k, n] : session().tickets) print_line("CONCH queued : " + k + " ticket=" + std::to_string(n));
}

// Splits "<words> [:: reason]" into tokens and the reason (with its "::").
void split_reason(const std::string& rest, std::vector<std::string>& tok, std::string& reason_tail) {
    const std::size_t sep = rest.find("::");
    const std::string head = sep == std::string::npos ? rest : rest.substr(0, sep);
    reason_tail = sep == std::string::npos ? std::string() : " " + trim(rest.substr(sep));
    std::istringstream ls(head);
    for (std::string w; ls >> w;) tok.push_back(w);
}

void do_take(const std::vector<std::string>& tok, const std::string& reason_tail) {
    if (tok.size() < 2) { print_line("CONCH TAKE <key> [TTL <s>] [AS <session>] [WAIT <s>] [:: <reason>]"); return; }
    const std::string key = tok[1];
    std::string line = "TAKE " + key;
    bool has_as = false;
    long wait_s = 0;
    for (std::size_t i = 2; i < tok.size(); ++i) {
        const std::string w = upper(tok[i]);
        if (w == "WAIT" && i + 1 < tok.size()) { wait_s = std::strtol(tok[++i].c_str(), nullptr, 10); continue; }
        if (w == "AS") has_as = true;
        line += " " + tok[i];
    }
    if (!has_as) line += " AS " + default_session_name();
    line += reason_tail;

    Reply r = request(line);
    print_reply(r);
    remember(key, r);
    if (!r.error.empty() || wait_s <= 0 || !session().tickets.count(key)) return;

    // Client-side wait: keep the ticket alive until granted or out of time.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(wait_s);
    while (session().tickets.count(key)) {
        const auto left = std::chrono::duration_cast<std::chrono::seconds>(deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) {
            Reply lv = request("LEAVE " + key + " " + std::to_string(session().tickets[key]));
            print_line("CONCH: gave up waiting after " + std::to_string(wait_s) + " s.");
            print_reply(lv);
            remember(key, lv);
            return;
        }
        std::this_thread::sleep_for(std::chrono::seconds(std::min<long long>(left, kWaitPollSec)));
        Reply w = request("WAIT " + key + " " + std::to_string(session().tickets[key]));
        print_reply(w);
        remember(key, w);
        if (!w.error.empty()) return;
        if (session().leases.count(key)) return;
        bool still_queued = false;
        for (const auto& ln : w.lines) if (ln.rfind("OK QUEUED ", 0) == 0) still_queued = true;
        if (!still_queued) return;
    }
}

// RENEW/RELEASE take a lease number, WAIT/LEAVE a ticket; default to this session's.
void do_numbered(const std::string& op, const std::vector<std::string>& tok) {
    const bool lease_op = (op == "RENEW" || op == "RELEASE");
    if (tok.size() < 2) { print_line("CONCH " + op + " <key> [<" + std::string(lease_op ? "lease" : "ticket") + ">]"); return; }
    const std::string key = tok[1];
    std::string num = tok.size() > 2 ? tok[2] : std::string();
    if (num.empty()) {
        auto& m = lease_op ? session().leases : session().tickets;
        auto it = m.find(key);
        if (it == m.end()) {
            print_line("CONCH: no " + std::string(lease_op ? "lease" : "ticket") + " for " + key +
                       " was taken in this session; give the number: CONCH " + op + " " + key + " <n>");
            return;
        }
        num = std::to_string(it->second);
    }
    Reply r = request(op + " " + key + " " + num);
    print_reply(r);
    remember(key, r);
}

} // namespace

// Shell entry point: CONCH (AIF-195 C2). Registered in shell_commands.cpp.
void cmd_CONCH(xbase::DbArea& /*area*/, std::istringstream& is) {
    std::string rest;
    std::getline(is, rest);
    rest = trim(rest);
    std::vector<std::string> tok;
    std::string reason_tail;
    split_reason(rest, tok, reason_tail);
    const std::string op = tok.empty() ? std::string("STATUS") : upper(tok[0]);

    if (op == "USAGE" || op == "HELP" || op == "?") { show_usage(); return; }
    if (op == "WHO") { show_who(); return; }
    if (op == "MEMBER") {
        if (tok.size() > 1) {
            if (!field_ok(tok[1])) { print_line("CONCH MEMBER <member.key>"); return; }
            session().member = tok[1];
        }
        print_line("CONCH: member is " + resolve_member());
        return;
    }
    if (op == "TAKE") { do_take(tok, reason_tail); return; }
    if (op == "RENEW" || op == "RELEASE" || op == "WAIT" || op == "LEAVE") { do_numbered(op, tok); return; }
    if (op == "LOG") {
        std::string line = "LOG";
        for (std::size_t i = 1; i < tok.size(); ++i) line += " " + tok[i];
        print_log(request(line));
        return;
    }
    if (op == "STATUS" || op == "QUEUE" || op == "BREAK" || op == "NOTE") {
        std::string line = op;
        for (std::size_t i = 1; i < tok.size(); ++i) line += " " + tok[i];
        line += reason_tail;
        Reply r = request(line);
        print_reply(r);
        return;
    }
    print_line("CONCH: unknown verb " + op + " (CONCH USAGE)");
}
