// @dottalk.file v1
// subsystem: tests
// layer: smoke
// owns: BBS failed-login limit smoke (rules with a fake clock, then the real server over a socket)
// project: project.x64base.runtime
// lane: AIF-179
// owner: member.derald
// status: experimental

// src/tools/bbs_login_limit_smoke.cpp
// AIF-179: the failed-login limit (include/bbs/login_limit.hpp). Throwaway DATA root under the
// system temp directory and its own port, so it is safe while the daemon serves.
//   L1  defaults 9 / 3 / 15; the environment overrides them; bad values are ignored and named
//   L2  the pause starts on wrong login 9 for a person and 3 for an AI, not before
//   L3  the pause ends by itself, further tries do not extend it, and the count starts over
//   L4  a good login clears the count; so does a new credential; so does a quiet spell
//   L5  one member's pause does not touch another's; made-up names are counted and capped
//   L6  over the socket: AI refused after 3 even with the right token, person after 9,
//       wrong setup codes count, the others and the owner still get in
// Build BY NAME; registered with ctest when BUILD_TESTING.

#include "bbs/bbs_client.hpp"
#include "bbs/bbs_server.hpp"
#include "bbs/login_limit.hpp"
#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <random>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace dottalk::bbs;
using namespace dottalk::identity;

namespace {

int g_fail = 0, g_checks = 0;
void check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) { ++g_fail; std::cout << "BBS-LOGIN-LIMIT FAIL: " << what << "\n"; }
}

void set_env(const char* name, const char* value) {
#if defined(_WIN32)
    ::_putenv_s(name, value);                       // "" removes it
#else
    if (*value) ::setenv(name, value, 1); else ::unsetenv(name);
#endif
}

LoginLimiter::Caller caller(const std::string& name, bool human, bool known = true) {
    LoginLimiter::Caller c; c.name = name; c.human = human; c.known = known; c.credential = "cred-1"; return c;
}

void rules() {
    const char* H = "DOTTALK_BBS_MAX_FAILED_LOGINS_HUMAN";
    const char* A = "DOTTALK_BBS_MAX_FAILED_LOGINS_AI";
    const char* P = "DOTTALK_BBS_LOGIN_PAUSE_MINUTES";
    for (const char* n : {H, A, P}) set_env(n, "");
    std::string warn;
    LoginLimits l = login_limits_from_env(warn);
    check(l.human_max == 9 && l.ai_max == 3 && l.pause_min == 15 && warn.empty(), "L1 defaults are not 9 / 3 / 15");
    set_env(H, "5"); set_env(A, "2"); set_env(P, "30");
    l = login_limits_from_env(warn);
    check(l.human_max == 5 && l.ai_max == 2 && l.pause_min == 30 && warn.empty(), "L1 the environment did not override");
    set_env(H, "0"); set_env(A, "3x"); set_env(P, "-1");
    l = login_limits_from_env(warn);
    check(l.human_max == 9 && l.ai_max == 3 && l.pause_min == 15, "L1 a bad value changed a limit");
    check(warn.find(H) != std::string::npos && warn.find(A) != std::string::npos && warn.find(P) != std::string::npos,
          "L1 the warning does not name every bad value: " + warn);
    for (const char* n : {H, A, P}) set_env(n, "");

    std::uint64_t T = 1000;
    LoginLimiter lim(LoginLimits{}, [&] { return T; });
    const auto person = caller("member.p", true), ai = caller("member.ai.a", false), other = caller("member.q", true);
    for (int i = 1; i <= 8; ++i) check(!lim.failed(person), "L2 a person was paused before try 9");
    check(lim.paused_for(person) == 0, "L2 a person is paused after 8 tries");
    check(lim.failed(person) && lim.paused_for(person) == 900, "L2 try 9 did not start a 15 min pause");
    check(!lim.failed(ai) && !lim.failed(ai) && lim.paused_for(ai) == 0, "L2 an AI was paused before try 3");
    check(lim.failed(ai) && lim.paused_for(ai) == 900, "L2 try 3 did not pause the AI");
    check(lim.paused_for(other) == 0, "L5 another member is paused too");

    T += 600; lim.failed(ai);
    check(lim.paused_for(ai) == 300, "L3 a try during the pause changed its length");
    T += 299; check(lim.paused_for(ai) == 1, "L3 the pause ended early");
    T += 1;   check(lim.paused_for(ai) == 0, "L3 the pause did not end");
    check(!lim.failed(ai) && lim.count(ai) == 1, "L3 the count did not start over after the pause");

    lim.failed(ai); lim.succeeded(ai);
    check(lim.count(ai) == 0, "L4 a good login did not clear the count");
    for (int i = 0; i < 3; ++i) lim.failed(ai);
    auto reissued = ai; reissued.credential = "cred-2";
    check(lim.paused_for(reissued) == 0, "L4 a new credential did not end the pause");
    lim.failed(ai); lim.failed(ai); T += 900;
    check(!lim.failed(ai) && lim.count(ai) == 1, "L4 old failures still count after a quiet spell");

    const auto ghost = caller("member.ghost", true, false);
    for (int i = 0; i < 9; ++i) lim.failed(ghost);
    check(lim.paused_for(ghost) > 0, "L5 a made-up name is not paused like a real one");
    for (int i = 0; i < 3000; ++i) { ++T; lim.failed(caller("x" + std::to_string(i), true, false)); }
    check(lim.unknown_names() <= LoginLimiter::kMaxUnknownNames, "L5 made-up names grow without bound");
}

std::string first_reply(std::uint16_t port, const std::string& line) {
    std::vector<WireReply> r; std::string err;
    if (!wire_exchange("127.0.0.1", port, line, {}, r, err, 30)) return "<" + err + ">";
    return r.empty() || r[0].lines.empty() ? std::string("<no reply>") : r[0].lines[0];
}
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

void over_the_socket(const fs::path& root) {
    dottalk::paths::set_slot(dottalk::paths::Slot::DATA, root / "data");
    const std::string owner = "member.derald", ai = "member.ai.claude.cowork";
    // The server refuses to start until the store is created on purpose.
    std::string why;
    check(!serve(0, "none", why) && has(why, "REFUSED TO START") && has(why, "BBS tables") && has(why, "member list"),
          "L6 serve() on an empty data root: " + why);
    std::vector<std::string> made;
    check(init_store(made, why) && made.size() == 2, "L6 init_store: " + why);
    made.clear();
    check(init_store(made, why) && made.empty(), "L6 a second init_store changed something: " + why);
    check(login(owner, "", LoginChannel::Console).ok, "L6 owner bootstrap login failed");
    check(set_password(owner, "owner-pass").ok, "L6 owner password not set");
    for (const char* m : {"member.p1", "member.p2", "member.p3"})
        check(admit_member(m, MemberKind::Human, RoleId{5}).ok, std::string("L6 not admitted: ") + m);
    check(set_password("member.p1", "p1-pass").ok && set_password("member.p2", "p2-pass").ok, "L6 passwords not set");
    std::string token, code;
    check(issue_token(ai, token).ok, "L6 AI token not issued");
    check(issue_invite("member.p3", 0, code).ok, "L6 setup code not issued");
    logout();
    set_acting_member(owner);

    const std::uint16_t port = static_cast<std::uint16_t>(20000 + std::random_device{}() % 20000);
    std::string serve_err; bool served = false;
    std::thread server([&] { served = serve(port, "none", serve_err); });
    std::string up;
    for (int i = 0; i < 50 && !has(up, "OK"); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        up = first_reply(port, "AUTH member.p2 p2-pass");
    }
    check(has(up, "OK"), "L6 the server did not come up: " + up);

    for (int i = 0; i < 3; ++i) check(has(first_reply(port, "AUTH " + ai + " wrong"), "auth failed"), "L6 AI try not 'auth failed'");
    const std::string paused = first_reply(port, "AUTH " + ai + " " + token);
    check(has(paused, "too many failed logins; try again in 15 minutes"), "L6 AI not paused after 3: " + paused);

    for (int i = 0; i < 8; ++i) first_reply(port, "AUTH member.p1 wrong");
    check(has(first_reply(port, "AUTH member.p1 p1-pass"), "OK"), "L6 a person was paused after 8");
    for (int i = 0; i < 9; ++i) check(has(first_reply(port, "AUTH member.p1 wrong"), "auth failed"), "L6 person try not 'auth failed'");
    check(has(first_reply(port, "AUTH member.p1 p1-pass"), "too many"), "L6 a person was not paused after 9");

    for (int i = 0; i < 9; ++i) first_reply(port, "SETUP member.p3 AAAAA-AAAAA short");
    check(!has(first_reply(port, "SETUP member.p3 AAAAA-AAAAA long-enough"), "too many"), "L6 a refused new password was counted");
    for (int i = 0; i < 8; ++i) first_reply(port, "SETUP member.p3 AAAAA-AAAAA long-enough");
    check(has(first_reply(port, "SETUP member.p3 " + code + " long-enough"), "too many"), "L6 wrong setup codes were not counted");

    check(has(first_reply(port, "AUTH member.p2 p2-pass"), "OK"), "L6 another person was paused too");
    std::vector<WireReply> r; std::string err;
    check(wire_exchange("127.0.0.1", port, "AUTH " + owner + " owner-pass", {"SHUTDOWN"}, r, err, 30) &&
          r.size() == 2 && r[1].ok, "L6 the owner could not log in and stop the server: " + err);
    server.join();
    check(served, "L6 serve() failed: " + serve_err);
}

} // namespace

int main() {
    const fs::path root = fs::temp_directory_path() /
        ("bbs_login_limit_smoke_" + std::to_string(std::random_device{}()) + std::to_string(std::random_device{}()));
    fs::create_directories(root / "data");
    rules();
    over_the_socket(root);
    std::error_code ec; fs::remove_all(root, ec);
    std::cout << (g_fail ? "BBS-LOGIN-LIMIT: FAIL " : "BBS-LOGIN-LIMIT: PASS ")
              << (g_checks - g_fail) << "/" << g_checks << "\n";
    return g_fail ? 1 : 0;
}
