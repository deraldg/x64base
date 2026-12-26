// @dottalk.file v1
// subsystem: bbs
// layer: header
// owns: the failed-login limit of the BBS server: how many wrong logins in a row pause a member, and for how long
// project: project.x64base.runtime
// lane: AIF-179
// owner: member.derald
// status: experimental

// login_limit.hpp -- failed-login limit for the BBS server (AIF-179).
//
// Owner 2026-12-26: "failed logins 9 for humans 3 for ai", then "make those variables".
// After that many wrong logins IN A ROW, logins under that name are refused for the pause, without
// checking the password. A good login clears the count. So does a new credential (USER PASSWD,
// USER TOKEN, USER INVITE at the console), which is how the owner lets a member back in at once.
//
// COUNTED BY MEMBER NAME, NOT ADDRESS. tailscale serve forwards every remote client to loopback,
// so all callers share 127.0.0.1 and an address count would pause everyone together. The cost: a
// caller who can reach the port can pause somebody else's name. The pause therefore always ends by
// itself, and the console on the host (USER LOGIN, BBS ...) never passes through this limit, so
// the owner cannot be shut out. The owner's name is NOT exempt: it is the one most worth guessing.
//
// In memory only: a daemon restart clears every count.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>

namespace dottalk::bbs {

struct LoginLimits {
    int human_max = 9;       // DOTTALK_BBS_MAX_FAILED_LOGINS_HUMAN, 1..1000
    int ai_max    = 3;       // DOTTALK_BBS_MAX_FAILED_LOGINS_AI,    1..1000 (every non-human member)
    int pause_min = 15;      // DOTTALK_BBS_LOGIN_PAUSE_MINUTES,     1..1440
};

// Defaults, overridden by the environment. A value that is not a whole number in range is ignored,
// so a typo cannot switch the limit off; `warning` then names it.
LoginLimits login_limits_from_env(std::string& warning);

class LoginLimiter {
public:
    using Clock = std::function<std::uint64_t()>;   // seconds; must not go backwards
    explicit LoginLimiter(LoginLimits limits, Clock clock = {});

    // Who is trying to log in. `credential` is the stored (hashed) credential: when it changes,
    // the old count no longer applies. An unknown name is counted too, so that the answers do not
    // tell a caller which names exist.
    struct Caller {
        std::string name;
        bool        known = false;
        bool        human = true;
        std::string credential;
    };

    // Seconds left in the pause; 0 = may try.
    std::uint64_t paused_for(const Caller& c);
    // Count one wrong login. Returns true when this one started the pause.
    bool failed(const Caller& c);
    void succeeded(const Caller& c);

    int limit_for(const Caller& c) const { return c.human ? limits_.human_max : limits_.ai_max; }
    int count(const Caller& c) const;
    std::size_t unknown_names() const { return unknown_.size(); }

    static constexpr std::size_t kMaxUnknownNames = 1024;   // made-up names cannot grow memory

private:
    struct Entry { int fails = 0; std::uint64_t last = 0, until = 0; std::string credential; };
    using Table = std::map<std::string, Entry>;
    Table&       table(const Caller& c)       { return c.known ? known_ : unknown_; }
    const Table& table(const Caller& c) const { return c.known ? known_ : unknown_; }
    std::uint64_t pause_seconds() const { return static_cast<std::uint64_t>(limits_.pause_min) * 60; }
    Entry* current(const Caller& c, std::uint64_t now);   // drops a stale entry; null = none

    LoginLimits limits_;
    Clock clock_;
    Table known_, unknown_;
};

// The caller behind a member name, looked up in the identity store.
LoginLimiter::Caller login_caller(const std::string& member_key);

} // namespace dottalk::bbs
