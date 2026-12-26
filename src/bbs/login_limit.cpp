// @dottalk.file v1
// subsystem: bbs
// layer: glue
// owns: the failed-login limit of the BBS server (see include/bbs/login_limit.hpp)
// project: project.x64base.runtime
// lane: AIF-179
// owner: member.derald
// status: experimental

#include "bbs/login_limit.hpp"
#include "identity/identity_bootstrap.hpp"     // find_member_by_key, identity_store

#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace dottalk::bbs {
namespace {

void read_env(const char* name, int max, int& value, std::string& warning) {
    const char* e = std::getenv(name);
    if (!e || !*e) return;
    char* end = nullptr;
    const long v = std::strtol(e, &end, 10);
    if (end != e && *end == '\0' && v >= 1 && v <= max) { value = static_cast<int>(v); return; }
    if (!warning.empty()) warning += "; ";
    warning += std::string(name) + " ignored: it must be a whole number from 1 to " + std::to_string(max);
}

std::uint64_t steady_seconds() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<seconds>(steady_clock::now().time_since_epoch()).count());
}

} // namespace

LoginLimits login_limits_from_env(std::string& warning) {
    LoginLimits l;
    warning.clear();
    read_env("DOTTALK_BBS_MAX_FAILED_LOGINS_HUMAN", 1000, l.human_max, warning);
    read_env("DOTTALK_BBS_MAX_FAILED_LOGINS_AI",    1000, l.ai_max,    warning);
    read_env("DOTTALK_BBS_LOGIN_PAUSE_MINUTES",     1440, l.pause_min, warning);
    return l;
}

LoginLimiter::LoginLimiter(LoginLimits limits, Clock clock)
    : limits_(limits), clock_(clock ? std::move(clock) : Clock(steady_seconds)) {}

LoginLimiter::Entry* LoginLimiter::current(const Caller& c, std::uint64_t now) {
    Table& t = table(c);
    const auto it = t.find(c.name);
    if (it == t.end()) return nullptr;
    const Entry& e = it->second;
    const bool over = e.until ? now >= e.until : now - e.last >= pause_seconds();
    if (over || e.credential != c.credential) { t.erase(it); return nullptr; }
    return &it->second;
}

std::uint64_t LoginLimiter::paused_for(const Caller& c) {
    const std::uint64_t now = clock_();
    const Entry* e = current(c, now);
    return e && e->until ? e->until - now : 0;
}

bool LoginLimiter::failed(const Caller& c) {
    const std::uint64_t now = clock_();
    Entry* e = current(c, now);
    if (!e) {
        if (!c.known && unknown_.size() >= kMaxUnknownNames)
            unknown_.erase(std::min_element(unknown_.begin(), unknown_.end(),
                [](const auto& a, const auto& b) { return a.second.last < b.second.last; }));
        e = &table(c)[c.name];
        e->credential = c.credential;
    }
    if (e->until) return false;                 // already paused; the pause is not extended
    e->last = now;
    if (++e->fails < limit_for(c)) return false;
    e->until = now + pause_seconds();
    return true;
}

void LoginLimiter::succeeded(const Caller& c) { table(c).erase(c.name); }

int LoginLimiter::count(const Caller& c) const {
    const Table& t = table(c);
    const auto it = t.find(c.name);
    return it == t.end() ? 0 : it->second.fails;
}

LoginLimiter::Caller login_caller(const std::string& member_key) {
    using namespace dottalk::identity;
    LoginLimiter::Caller c;
    c.name = member_key;
    const InMemoryIdentityStore& s = identity_store();
    if (const TeamMember* m = find_member_by_key(s, member_key)) {
        c.known = true;
        c.human = m->kind == MemberKind::Human;
        if (m->user_id)
            for (const auto& u : s.users) if (u.id == *m->user_id) { c.credential = u.credential_ref; break; }
    } else {
        // Same limit a real member with such a name would get, so the count gives nothing away.
        c.human = member_key.rfind("member.ai.", 0) != 0;
        c.name.resize(std::min<std::size_t>(c.name.size(), 64));
    }
    return c;
}

} // namespace dottalk::bbs
