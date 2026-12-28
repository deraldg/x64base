// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: DOT|BBS
// project: project.x64base.runtime
// lane: AIF-052
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|BBS
// command: BBS
// category: diagnostics
// status: supported
// noargs: usage
// effect: mixed
// mutates: bbs-board-store
// usage-access: BBS USAGE
// summary:
//   AI-BBS persistence substrate (Lane 1): durable boards, threads, and posts persisted as
//   x64base DBF tables under data/metadata/bbs/, with RBAC + attributed authorship (AIF-075).
//   The read-only board.governance projects the identity SYSGRANT request/approve loop as posts.
//
//   NOTE (AIF-076): this file is the BBS persistence substrate only. Live agent<->agent/owner
//   conversation and the Ollama CHAT bridge are SEPARATE lanes that persist THROUGH this
//   substrate via the attributed post path; they are not implemented here.
//
//   "PSEUDO-CHAT" IS THE OWNER'S PET NAME FOR THIS BBS PLUS ITS AI PORTAL INTEGRATION -- it is
//   one system with an informal label, not a separate subsystem. Until 2026-09-02 this note read
//   "the future PSEUDO command", which turned a nickname into a roadmap item: there is no PSEUDO
//   command, no cmd_pseudo source, and per owner ruling 2026-09-02 none is planned. A comment that
//   promises a command reads as a commitment to the next agent who arrives, and this one did --
//   it was read as evidence of an unbuilt engine lane during onboarding the same day.
//   AIF-076's split is still worth keeping for the distinction it was actually needed for:
//   SUBSTRATE vs CHAT.
//
//   DESIGN_bbs_pseudochat_two_lanes.md is EXTERNAL to this repository -- it lives in the
//   Frontal_Mem project. The in-repo pointer is labtalk/ai_portal/FRONTAL_MEM_POINTER_V1.md.
//
// usage:
//   BBS USAGE
//   BBS BOARDS
//   BBS READ  <board.key> [THREAD <id>] [LAST <n>]
//   BBS POST  <board.key> SUBJECT <subject> BODY <text>
//   BBS REPLY <post.id> BODY <text>
//   BBS CLOSE <thread.id>
//   BBS INIT
//   BBS REMOTE SETUP <host>[:port] <member.key>
//   BBS REMOTE LOGIN <host>[:port] <member.key>
//   BBS REMOTE STATUS | LOGOUT | BOARDS
//   BBS REMOTE READ  <board.key> [THREAD <id>] [LAST <n>]
//   BBS REMOTE POST  <board.key> SUBJECT <subject> BODY <text>
//   BBS REMOTE REPLY <post.id> BODY <text>
//
// examples:
//   BBS BOARDS
//   BBS READ board.afb.chat LAST 20
//   BBS POST board.afb.chat SUBJECT cdx-seek BODY reviewing the descending seek path
//   BBS REPLY 4 BODY good catch, will fold into the change package
//   BBS READ board.governance         (renders pending USER REQUEST grants)
//
// notes:
//   All file work uses the house x64base DBF engine (DbArea / create_dbf X64). Local only in
//   M1 -- no server, no egress, no crypto dependency. board.governance is a read-only view;
//   post to it with USER REQUEST. Author identity binding landed in AIF-075 (posts are attributed
//   to the acting member; the interactive path no longer writes author-zero).
//   READ prints each post as "#<id> (thr <t>) <member.key>: <body>"; an id the identity
//   store does not know prints member#<id>, author zero keeps [unattributed history] and the
//   engine's guard post keeps [system]. READ ... THREAD <id> lists only that thread's title,
//   and its header reads "showing 1 of <n> threads" (n = every thread on the board).
//   INIT creates the BBS tables and the starter member list, each only where none of its files
//   exist. No other verb creates them: when a table is missing, BBS says so and changes nothing,
//   and the server refuses to start, so a lost store is not replaced by an empty one.
//   REMOTE (AIF-191) does not touch the local store: it speaks the dottalk_bbsd line protocol
//   to another host (in practice over Tailscale), one connection per command. SETUP redeems a
//   USER INVITE setup code there and sets the member's own password (8+ characters, no
//   spaces). The login is held in memory for this process only. The wire is plain text and
//   must travel over Tailscale or loopback only.
//
// risk:
//   mutates_table_data: no
//   mutates_bbs_metadata: BBS POST/REPLY/CLOSE/INIT (and REMOTE POST/REPLY on the remote host)
//   mutates_session_auth: BBS REMOTE LOGIN/SETUP hold a remote login in memory; SETUP sets the
//                         member's password on the remote host
//
// related:
//   USER
//
// @dottalk.end

#include "bbs/bbs_store.hpp"
#include "bbs/bbs_read_view.hpp"    // BBS READ text view (THREAD title filter, author names)
#include "bbs/bbs_server.hpp"       // M4: BBS SERVE
#include "bbs/bbs_client.hpp"       // AIF-191: BBS REMOTE
#include "cli/command_output.hpp"
#include "cli/console_secret.hpp"   // AIF-191: the shared no-echo prompt (core build; cmd_user.cpp is EXTERNAL-only)
#include "identity/identity_admin.hpp"  // AIF-075: agent_permitted + current_member (RBAC + attribution)
#include "identity/identity_bootstrap.hpp"  // identity_store + find_member_by_id (READ author names)
#include "xbase.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

using cli::cmdout::print_line;
using cli::cmdout::print_info;

std::string upcase(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return static_cast<char>(std::toupper(c)); });
    return s;
}
std::string trim(const std::string& s) {
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e-1]))) --e;
    return s.substr(b, e - b);
}
std::string rest_of(std::istringstream& iss) {   // remaining raw text
    std::string r; std::getline(iss, r); return trim(r);
}
// Split "<subject> BODY <body>" (case-insensitive marker). Returns false if BODY missing.
bool split_subject_body(const std::string& in, std::string& subject, std::string& body) {
    std::string up = upcase(in);
    std::size_t p = up.find(" BODY ");
    if (p == std::string::npos) return false;
    subject = trim(in.substr(0, p));
    body    = trim(in.substr(p + 6));
    return !subject.empty() && !body.empty();
}

void bbs_usage() {
    print_line("BBS USAGE");
    print_line("  BBS BOARDS");
    print_line("  BBS READ  <board.key> [THREAD <id>] [LAST <n>]");
    print_line("  BBS POST  <board.key> SUBJECT <subject> BODY <text>");
    print_line("  BBS REPLY <post.id> BODY <text>");
    print_line("  BBS CLOSE <thread.id>");
    print_line("  BBS INIT        (a new BBS: creates the tables and member list, never replaces any)");
    print_line("  BBS REMOTE ...   (a BBS on another machine; BBS REMOTE alone for its verbs)");
}

void do_boards() {
    std::vector<dottalk::bbs::Board> boards; std::string err;
    if (!dottalk::bbs::list_boards(dottalk::bbs::default_bbs_dir(), boards, err)) { print_info("BBS", err); return; }
    print_line("BOARDS:");
    for (const auto& b : boards)
        print_line("  " + b.bkey + "  (" + b.name + ")  kind=" + std::to_string(b.kind) + (b.postperm.empty() ? "" : "  post=" + b.postperm));
}

void do_read(std::istringstream& iss) {
    std::string board; iss >> board;
    if (board.empty()) { bbs_usage(); return; }
    std::optional<std::uint64_t> thread; std::uint64_t last = 0;
    std::string kw;
    while (iss >> kw) {
        std::string U = upcase(kw);
        if (U == "THREAD") { std::uint64_t v = 0; iss >> v; thread = v; }
        else if (U == "LAST") { iss >> last; }
    }
    std::vector<dottalk::bbs::Thread> threads; std::vector<dottalk::bbs::Post> posts; std::string err;
    if (!dottalk::bbs::read_board(dottalk::bbs::default_bbs_dir(), board, thread, last, threads, posts, err)) { print_info("BBS", err); return; }
    // Author names resolve through the same in-memory identity store USER LIST reads.
    const auto author_name = [](std::uint64_t id) -> std::string {
        const auto* m = dottalk::identity::find_member_by_id(dottalk::identity::identity_store(), id);
        return m ? m->key : std::string{};
    };
    for (const auto& line : dottalk::bbs::format_read_lines(board, threads, posts, thread, author_name))
        print_line(line);
}

void do_post(std::istringstream& iss) {
    std::string board; iss >> board;
    std::string subject, body;
    if (board.empty()) { bbs_usage(); return; }
    std::string tail = rest_of(iss);   // "SUBJECT <s> BODY <text>"
    std::string up = upcase(tail);
    if (up.rfind("SUBJECT", 0) == 0) tail = trim(tail.substr(7));
    if (!split_subject_body(tail, subject, body)) { print_info("BBS", "POST needs: SUBJECT <subject> BODY <text>"); return; }
    const std::string dir = dottalk::bbs::default_bbs_dir();
    // AIF-075: enforce the board's post permission (fall back to bbs.post) exactly like the socket
    // path, so a shell POST can no longer bypass RBAC. Anon (not logged in) is denied here.
    std::string need = dottalk::bbs::board_postperm(dir, board);
    if (need.empty()) need = "bbs.post";
    dottalk::identity::Decision d = dottalk::identity::agent_permitted(need);
    if (!d.allowed()) { print_info("BBS", need + " denied: " + d.reason); return; }
    // AIF-075: attribute the post to the real acting member instead of hard-coded author zero.
    std::uint64_t author_id = 0; int author_kind = 0;
    dottalk::identity::current_member(author_id, author_kind);
    std::uint64_t pid = 0; std::string err;
    if (!dottalk::bbs::post_new(dir, board, subject, body, author_id, author_kind, pid, err))
        { print_info("BBS", err); return; }
    print_info("BBS", "posted #" + std::to_string(pid) + " to " + board);
}

void do_reply(std::istringstream& iss) {
    std::uint64_t post_id = 0; iss >> post_id;
    std::string tail = rest_of(iss);
    std::string up = upcase(tail);
    if (up.rfind("BODY", 0) == 0) tail = trim(tail.substr(4));
    if (post_id == 0 || tail.empty()) { print_info("BBS", "REPLY needs: <post.id> BODY <text>"); return; }
    // AIF-075: reply permissions are not scoped per board today, so enforce the single bbs.post
    // permission and attribute to the real acting member (never author zero).
    dottalk::identity::Decision d = dottalk::identity::agent_permitted("bbs.post");
    if (!d.allowed()) { print_info("BBS", std::string("bbs.post denied: ") + d.reason); return; }
    std::uint64_t author_id = 0; int author_kind = 0;
    dottalk::identity::current_member(author_id, author_kind);
    std::uint64_t pid = 0; std::string err;
    if (!dottalk::bbs::reply_to(dottalk::bbs::default_bbs_dir(), post_id, tail, author_id, author_kind, pid, err)) { print_info("BBS", err); return; }
    print_info("BBS", "replied #" + std::to_string(pid) + " to post " + std::to_string(post_id));
}

void do_close(std::istringstream& iss) {
    std::uint64_t tid = 0; iss >> tid;
    if (tid == 0) { print_info("BBS", "CLOSE needs: <thread.id>"); return; }
    std::string err;
    if (!dottalk::bbs::close_thread(dottalk::bbs::default_bbs_dir(), tid, err)) { print_info("BBS", err); return; }
    print_info("BBS", "closed thread " + std::to_string(tid));
}

void do_init() {
    std::vector<std::string> made; std::string err;
    if (!dottalk::bbs::init_store(made, err)) { print_info("BBS", "INIT refused: " + err); return; }
    for (const auto& m : made) print_info("BBS", "created " + m);
    if (made.empty()) print_info("BBS", "the store is already there; nothing was changed");
}

// ---- BBS REMOTE (AIF-191, 2026-12-11): talk to a dottalk_bbsd on another host ----------------
// A tester's dottalkpp has its own local store; every verb above writes THAT. REMOTE speaks the
// daemon's line protocol instead (include/bbs/bbs_client.hpp), one connection per command.
// The login is held for this process only, in memory, and is never written anywhere.
struct RemoteSession {
    std::string host;
    std::uint16_t port = dottalk::bbs::kDefaultBbsPort;
    std::string member;
    std::string secret;
    bool logged_in() const { return !member.empty(); }
    void clear() { host.clear(); port = dottalk::bbs::kDefaultBbsPort; member.clear(); secret.assign(secret.size(), '\0'); secret.clear(); }
};
RemoteSession& remote() { static RemoteSession r; return r; }

void remote_usage() {
    print_line("BBS REMOTE -- use a BBS on another machine (one connection per command)");
    print_line("  BBS REMOTE SETUP  <host>[:port] <member.key>    first time: setup code, then choose a password");
    print_line("  BBS REMOTE LOGIN  <host>[:port] <member.key>    asks for your password");
    print_line("  BBS REMOTE STATUS | LOGOUT");
    print_line("  BBS REMOTE BOARDS");
    print_line("  BBS REMOTE READ   <board.key> [THREAD <id>] [LAST <n>]");
    print_line("  BBS REMOTE POST   <board.key> SUBJECT <subject> BODY <text>");
    print_line("  BBS REMOTE REPLY  <post.id> BODY <text>");
    print_line("  Default port " + std::to_string(dottalk::bbs::kDefaultBbsPort) +
               ". Passwords are typed at a no-echo prompt and cannot contain spaces.");
}

// A secret: from the rest of the line if given (scripts), else a no-echo prompt.
bool take_secret(std::istringstream& iss, const char* prompt, std::string& out) {
    iss >> out;
    if (!out.empty()) {
        if (cli::console::can_prompt_for_secret())
            print_line("  note: that secret is now in this console's scrollback; leave it off next time to be asked for it.");
        return true;
    }
    if (!cli::console::can_prompt_for_secret()) { print_info("BBS REMOTE", "no secret given and nobody to prompt (script run)"); return false; }
    return cli::console::read_secret_no_echo(prompt, out) && !out.empty();
}

bool parse_target(std::istringstream& iss, std::string& host, std::uint16_t& port, std::string& member) {
    std::string where, err; iss >> where >> member;
    if (where.empty() || member.empty()) { remote_usage(); return false; }
    if (!dottalk::bbs::parse_host_port(where, host, port, err)) { print_info("BBS REMOTE", err); return false; }
    if (!dottalk::bbs::wire_token_ok(member)) { print_info("BBS REMOTE", "member key cannot contain spaces"); return false; }
    return true;
}

void print_reply(const dottalk::bbs::WireReply& r) {
    if (!r.ok) { print_info("BBS REMOTE", r.lines.empty() ? std::string("refused") : r.lines.front()); return; }
    // The first line is the bare "OK" of a listing, or "OK <outcome>" of a write.
    if (r.lines.front().size() > 3) print_info("BBS REMOTE", r.lines.front().substr(3));
    for (std::size_t i = 1; i < r.lines.size(); ++i) print_line(r.lines[i]);
}

// AUTH with the held login, then one command.
void remote_command(const std::string& wire) {
    RemoteSession& rs = remote();
    if (!rs.logged_in()) { print_info("BBS REMOTE", "not logged in; BBS REMOTE LOGIN <host> <member.key> first"); return; }
    std::vector<dottalk::bbs::WireReply> replies; std::string err;
    if (!dottalk::bbs::wire_exchange(rs.host, rs.port, "AUTH " + rs.member + " " + rs.secret, {wire}, replies, err)) {
        print_info("BBS REMOTE", err); return;
    }
    if (!replies.front().ok) { print_info("BBS REMOTE", "login refused by " + rs.host + "; BBS REMOTE LOGIN again"); rs.clear(); return; }
    if (replies.size() > 1) print_reply(replies[1]);
}

void remote_login(std::istringstream& iss) {
    std::string host, member, secret; std::uint16_t port = 0;
    if (!parse_target(iss, host, port, member)) return;
    if (!take_secret(iss, "Password: ", secret)) { print_info("BBS REMOTE", "LOGIN cancelled"); return; }
    if (!dottalk::bbs::wire_token_ok(secret)) { print_info("BBS REMOTE", "a password used over the network cannot contain spaces"); return; }
    std::vector<dottalk::bbs::WireReply> replies; std::string err;
    if (!dottalk::bbs::wire_exchange(host, port, "AUTH " + member + " " + secret, {}, replies, err)) { print_info("BBS REMOTE", err); return; }
    if (!replies.front().ok) { print_info("BBS REMOTE", "login refused (member or password wrong)"); return; }
    RemoteSession& rs = remote();
    rs.clear(); rs.host = host; rs.port = port; rs.member = member; rs.secret = secret;
    print_info("BBS REMOTE", "logged in to " + host + ":" + std::to_string(port) + " as " + member);
}

void remote_setup(std::istringstream& iss) {
    std::string host, member, code, pw, again; std::uint16_t port = 0;
    if (!parse_target(iss, host, port, member)) return;
    if (!take_secret(iss, "Setup code: ", code)) { print_info("BBS REMOTE", "SETUP cancelled"); return; }
    iss >> pw;
    if (pw.empty()) {
        if (!cli::console::can_prompt_for_secret() ||
            !cli::console::read_secret_no_echo("Choose your password: ", pw) ||
            !cli::console::read_secret_no_echo("Type it again:        ", again)) { print_info("BBS REMOTE", "SETUP cancelled"); return; }
        if (pw != again) { print_info("BBS REMOTE", "the two entries differ; run SETUP again (the code still works)"); return; }
    }
    if (pw.size() < dottalk::identity::kMinRemotePasswordLen || !dottalk::bbs::wire_token_ok(pw)) {
        print_info("BBS REMOTE", "choose a password of at least " + std::to_string(dottalk::identity::kMinRemotePasswordLen) +
                                 " characters with no spaces");
        return;
    }
    std::vector<dottalk::bbs::WireReply> replies; std::string err;
    if (!dottalk::bbs::wire_exchange(host, port, "SETUP " + member + " " + code + " " + pw, {}, replies, err)) { print_info("BBS REMOTE", err); return; }
    const auto& r = replies.front();
    const std::string msg = r.lines.empty() ? std::string("no answer") : r.lines.front();
    if (!r.ok) { print_info("BBS REMOTE", msg); return; }
    print_info("BBS REMOTE", msg.size() > 3 ? msg.substr(3) : msg);
    RemoteSession& rs = remote();
    rs.clear(); rs.host = host; rs.port = port; rs.member = member; rs.secret = pw;
    print_info("BBS REMOTE", "logged in to " + host + ":" + std::to_string(port) + " as " + member);
}

void do_remote(std::istringstream& iss) {
    std::string sub; iss >> sub;
    const std::string U = upcase(sub);
    if (U.empty() || U == "USAGE" || U == "HELP") { remote_usage(); return; }
    if (U == "SETUP")  { remote_setup(iss); return; }
    if (U == "LOGIN")  { remote_login(iss); return; }
    if (U == "LOGOUT") { remote().clear(); print_info("BBS REMOTE", "logged out"); return; }
    if (U == "STATUS") {
        const RemoteSession& rs = remote();
        print_info("BBS REMOTE", rs.logged_in() ? "logged in to " + rs.host + ":" + std::to_string(rs.port) + " as " + rs.member
                                                : std::string("not logged in"));
        return;
    }
    if (U == "BOARDS") { remote_command("BBS BOARDS"); return; }
    if (U == "READ") {
        std::string board; iss >> board;
        if (board.empty()) { remote_usage(); return; }
        std::string tail = rest_of(iss);
        remote_command("BBS READ " + board + (tail.empty() ? "" : " " + tail));
        return;
    }
    if (U == "POST") {
        std::string board; iss >> board;
        std::string tail = rest_of(iss), subject, body;
        if (upcase(tail).rfind("SUBJECT", 0) == 0) tail = trim(tail.substr(7));
        if (board.empty() || !split_subject_body(tail, subject, body)) { print_info("BBS REMOTE", "POST needs: <board.key> SUBJECT <subject> BODY <text>"); return; }
        if (subject.find(" :: ") != std::string::npos) { print_info("BBS REMOTE", "a subject cannot contain ' :: '"); return; }
        remote_command("BBS POST " + board + " " + subject + " :: " + body);
        return;
    }
    if (U == "REPLY") {
        std::uint64_t post_id = 0; iss >> post_id;
        std::string tail = rest_of(iss);
        if (upcase(tail).rfind("BODY", 0) == 0) tail = trim(tail.substr(4));
        if (post_id == 0 || tail.empty()) { print_info("BBS REMOTE", "REPLY needs: <post.id> BODY <text>"); return; }
        remote_command("BBS REPLY " + std::to_string(post_id) + " :: " + tail);
        return;
    }
    remote_usage();
}

// M4: owner starts the localhost, token-authenticated agent server.
void do_serve(std::istringstream& iss) {
    std::uint16_t port = 8765; std::string model = "qwen3:8b";
    std::string kw;
    while (iss >> kw) {
        std::string U = upcase(kw);
        if (U == "PORT")  { int p = 0; iss >> p; if (p > 0 && p < 65536) port = static_cast<std::uint16_t>(p); }
        else if (U == "MODEL") { iss >> model; }
    }
    std::string err;
    if (!dottalk::bbs::serve(port, model, err)) print_info("BBS", "SERVE failed: " + err);
}

} // namespace

// Registered in shell_commands.cpp:  registry().add("BBS", ...cmd_BBS...);
// Forward declaration in shell_commands.hpp:  void cmd_BBS(DbArea&, std::istringstream&);
void cmd_BBS(xbase::DbArea&, std::istringstream& iss) {
    std::string sub;
    if (!(iss >> sub)) { bbs_usage(); return; }
    const std::string u = upcase(sub);
    if (u == "USAGE" || u == "HELP" || u == "?") { bbs_usage(); return; }
    if (u == "BOARDS") { do_boards(); return; }
    if (u == "READ")   { do_read(iss);  return; }
    if (u == "POST")   { do_post(iss);  return; }
    if (u == "REPLY")  { do_reply(iss); return; }
    if (u == "CLOSE")  { do_close(iss); return; }
    if (u == "INIT")   { do_init();     return; }
    if (u == "SERVE")  { do_serve(iss); return; }
    if (u == "REMOTE") { do_remote(iss); return; }
    bbs_usage();
}
