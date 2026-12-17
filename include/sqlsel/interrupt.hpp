// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: the SQL engine's stop flag: statement timeout and cancel check points (DQ-0051)
// project: project.x64base.runtime
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
#pragma once

// Owner ruling 2026-12-17 (card "Choose where the server may stop a running
// statement": "Check points in the engine"). A host that runs statements for
// someone else (x64base_sqld) ARMS this flag before a statement and DISARMS it
// after. The SQL engine asks should_stop() in its row loops; a loop that sees
// true stops reading. Nothing else in the tree arms it, so the CLI, the ODBC
// driver and every spec behave exactly as before: unarmed, should_stop() is one
// relaxed atomic load.
//
// THE FLAG IS STICKY, AND THAT IS THE SAFETY PROPERTY. Some loops stop through
// a path that looks like "no more rows" (a cursor that returns false, a catch
// that breaks). So no loop is trusted to report the stop: once should_stop()
// has said true, stopped() stays true until the next arm(), and the statement's
// entry points (execute_select, the DML stage step) turn a stopped statement
// into ONE error -- 57014 -- whatever partial result the loops left behind. A
// truncated result is never returned as a success.
//
// WRITES: a DML statement is checked once more just before it stages its rows;
// a stopped statement stages nothing, and COMMIT itself is never checked, so a
// commit that has started always finishes (owner: "writes only before COMMIT
// applies anything").
//
// One process = one session in x64base_sqld (process per connection), so the
// state is process-wide; parallel scan workers of one statement read it too.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

namespace sqlsel::interrupt {

enum class Reason : int { None = 0, Canceled = 1, Timeout = 2 };

namespace detail {
struct State {
    std::atomic<bool> armed{false};
    std::atomic<int> reason{0};                  // sticky while armed
    std::atomic<std::int64_t> deadline_ns{0};    // steady clock; 0 = none
    std::atomic<std::int64_t> next_poll_ns{0};
    std::mutex poll_mutex;
    std::function<bool()> poll;                  // host's "was I canceled?" (cheap, ~every 100 ms)
};
inline State& state() { static State s; return s; }
inline std::int64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline constexpr std::int64_t kPollEveryNs = 100'000'000;   // 100 ms
} // namespace detail

// Host side. set_poll once per process; arm before a statement (timeout_ms 0 =
// no time limit), disarm after it. cancel() may be called from any thread.
inline void set_poll(std::function<bool()> poll) {
    auto& s = detail::state();
    std::lock_guard<std::mutex> g(s.poll_mutex);
    s.poll = std::move(poll);
}
inline void arm(std::int64_t timeout_ms) {
    auto& s = detail::state();
    s.reason.store(0, std::memory_order_relaxed);
    s.deadline_ns.store(timeout_ms > 0 ? detail::now_ns() + timeout_ms * 1'000'000 : 0, std::memory_order_relaxed);
    s.next_poll_ns.store(0, std::memory_order_relaxed);
    s.armed.store(true, std::memory_order_release);
}
inline void disarm() { detail::state().armed.store(false, std::memory_order_release); }
inline void cancel() { detail::state().reason.store(static_cast<int>(Reason::Canceled), std::memory_order_release); }

// Engine side. Cheap when unarmed. Once true it stays true (sticky) until arm().
inline bool should_stop() {
    auto& s = detail::state();
    if (!s.armed.load(std::memory_order_acquire)) return false;
    if (s.reason.load(std::memory_order_acquire) != 0) return true;
    // Read the clock every 64 checks per thread: a row loop is far costlier.
    thread_local unsigned tick = 0;
    if ((++tick & 63u) != 0) return false;
    const std::int64_t now = detail::now_ns();
    const std::int64_t deadline = s.deadline_ns.load(std::memory_order_relaxed);
    if (deadline != 0 && now >= deadline) {
        int none = 0;
        s.reason.compare_exchange_strong(none, static_cast<int>(Reason::Timeout));
        return true;
    }
    std::int64_t due = s.next_poll_ns.load(std::memory_order_relaxed);
    if (now >= due && s.next_poll_ns.compare_exchange_strong(due, now + detail::kPollEveryNs)) {
        std::unique_lock<std::mutex> g(s.poll_mutex, std::try_to_lock);
        if (g.owns_lock() && s.poll && s.poll()) {
            int none = 0;
            s.reason.compare_exchange_strong(none, static_cast<int>(Reason::Canceled));
            return true;
        }
    }
    return s.reason.load(std::memory_order_acquire) != 0;
}
// The same check without the 64-call stride, for once-per-statement points.
inline bool check_now() {
    auto& s = detail::state();
    if (!s.armed.load(std::memory_order_acquire)) return false;
    for (int i = 0; i < 64; ++i) if (should_stop()) return true;
    return false;
}

inline Reason stopped() {
    auto& s = detail::state();
    if (!s.armed.load(std::memory_order_acquire)) return Reason::None;
    return static_cast<Reason>(s.reason.load(std::memory_order_acquire));
}

// The error text, PostgreSQL's wording (SQLSTATE 57014 in both cases).
inline std::string message(Reason r) {
    return r == Reason::Timeout ? "canceling statement due to statement timeout"
                                : "canceling statement due to user request";
}

} // namespace sqlsel::interrupt
