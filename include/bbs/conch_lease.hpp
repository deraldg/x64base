// @dottalk.file v1
// subsystem: bbs
// layer: header
// owns: the conch lease table: who may write a shared git repository now, for how long, and who waits
// project: project.x64base.runtime
// lane: AIF-195
// owner: member.derald
// status: experimental

// conch_lease.hpp -- the conch as a lease lock held by the BBS daemon (AIF-195, slice C1).
//
// "The conch": William Golding, Lord of the Flies (1954) -- only the one holding the conch may
// speak. House term (labtalk/ai_portal/AI_GLOSSARY_V1.md). Design and owner rulings C-a..C-o:
// docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md.
//
// Library model: TAKE checks the conch out with a due date (lease, default 15 min); RENEW extends
// it; RELEASE returns it; waiters form a FIFO holds list and keep their place with WAIT; an expired
// lease ends by itself; only the owner may BREAK. Every event is written to SYSCONLOG.
//
// Single authority: one ConchBoard per daemon process. The daemon's accept loop is serialized, so
// every command here runs alone and a grant is atomic without any extra locking. TAKE NEVER
// blocks: a queued caller gets a ticket and polls with WAIT. Not reentrant and not recursive: a
// repeat TAKE by the holding session returns the same lease; there is no nesting count.
//
// The lease is ADVISORY over git: git's own index.lock remains the hard lock (doc section 6.6).
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace dottalk::bbs::conch {

inline constexpr std::uint64_t kDefaultTtl  = 900;    // 15 min (ruling C-c)
inline constexpr std::uint64_t kMinTtl      = 30;
inline constexpr std::uint64_t kMaxTtl      = 3600;   // 60 min
inline constexpr std::uint64_t kKeepAlive   = 60;     // a waiter must WAIT this often (C-f)
inline constexpr std::uint64_t kPickup      = 60;     // pickup window once the conch is free (C-f)
inline constexpr std::size_t   kMaxWaiters  = 32;     // per key
inline constexpr std::size_t   kMaxText     = 160;    // reason / detail column width

struct Lease {
    std::uint64_t lease_no = 0;   // 0 = free
    std::string   holder, session, reason;
    std::uint64_t granted = 0, expires = 0, ttl = 0;
};

struct Waiter {
    std::uint64_t ticket = 0;
    std::string   member, session, reason;
    std::uint64_t ttl = 0, queued = 0, last_wait = 0, offered = 0;   // offered: 0 = not yet at the front of a free conch
};

struct KeyState {
    std::string   key, parent, repo_path, descr;
    Lease         lease;
    std::uint64_t next_lease = 1;
    std::uint64_t next_ticket = 1;
    std::deque<Waiter> queue;
    std::map<std::uint64_t, std::string> ended;   // recent lease_no -> RELEASE | EXPIRE | BREAK
};

// The permission an op needs (checked by the server before dispatch, ruling C-i).
//   STATUS, QUEUE, LOG         -> bbs.read
//   TAKE RENEW RELEASE WAIT LEAVE NOTE -> conch.take
//   BREAK                      -> conch.break (and the server also requires is_owner_member)
// Returns "" for an unknown op (the handler answers ERR for it).
std::string required_perm(const std::string& op_upper);

class ConchBoard {
public:
    using Clock = std::function<std::uint64_t()>;   // UTC epoch seconds

    // dir: the BBS store directory (default_bbs_dir()). An empty dir = memory only (no tables).
    explicit ConchBoard(std::string dir, Clock clock = {});

    // Run one command line after "CONCH" (e.g. "TAKE git:ccode TTL 600 AS land :: PR 62").
    // member = the authenticated member. Returns response lines; the first is OK ... or ERR ...
    // A table write failure adds a trailing "WARN persist: ..." line; the in-memory decision stands
    // (the daemon is the authority; the tables are its durable record).
    std::vector<std::string> handle(const std::string& member, const std::string& rest);

    // Loaded state, for tests and STATUS.
    const std::map<std::string, KeyState>& keys() const { return keys_; }
    std::string last_error() const { return load_err_; }

private:
    void load();
    void tick(std::uint64_t now);
    void tick_key(KeyState& k, std::uint64_t now);
    std::vector<std::string> grant(KeyState& k, const std::string& member, const std::string& session,
                                   std::uint64_t ttl, const std::string& reason, std::uint64_t now);
    std::uint64_t now() const;

    // persistence (no-ops when dir_ is empty); errors collect into persist_err_
    void save_lease(const KeyState& k);
    void save_waiter(const KeyState& k, const Waiter& w, int state);
    void log(const KeyState& k, const char* event, const std::string& member, const std::string& session,
             std::uint64_t lease_no, const std::string& detail);

    std::string dir_;
    Clock clock_;
    bool loaded_ = false;
    std::string load_err_, persist_err_;
    std::uint64_t next_log_id_ = 1;
    std::map<std::string, KeyState> keys_;
};

// The daemon's one board over default_bbs_dir() (created on first use).
ConchBoard& daemon_board();

// Read-only view of the conch tables for a client that shares the store (the CLI): STATUS, QUEUE
// and LOG, in the daemon's line format with a "(read from the tables)" note. Never writes,
// never creates a table (ruling C-g). A lease past its EXPIRES shows FREE even before the
// daemon has logged the EXPIRE. t = now, UTC epoch seconds.
std::vector<std::string> read_view(const std::string& dir, const std::string& rest, std::uint64_t t);

} // namespace dottalk::bbs::conch
