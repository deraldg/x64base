// @dottalk.file v1
// subsystem: xbase
// layer: helper
// owns: cross-process cooperative locks via .lock sidecars (not synced; all-zero lock = empty)
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "xbase_locks.hpp"
#include "xbase.hpp"
#include "xbase/ramfs.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>  // OI-084: one-line note when an empty lock is reclaimed
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <chrono>
#include <string>
#include <sstream>
#include <atomic>
#include <mutex>
#include <thread>
#include <cctype>
#include <cstdint>
#include <cstdlib>   // std::getenv (DOTTALK_LOCK_SYNC)
#include <limits>
#include <locale>   // AIF-116: imbue(classic) on the owner-string and sidecar writers

#ifdef _WIN32
  #include <windows.h>
  #include <lmcons.h>
#else
  #include <unistd.h>
  #include <fcntl.h>
  #include <sys/utsname.h>
  #ifdef __linux__
    #include <sys/vfs.h>   // statfs: is boot_id the kernel's own
  #endif
  #include <signal.h>
  #include <cerrno>
  #ifdef __APPLE__
    #include <sys/types.h>
    #include <sys/sysctl.h>
  #endif
#endif

namespace fs = std::filesystem;

namespace xbase::locks {

// ---------------- this host ---------------------------------------------------
//
// WM-12 (AIF-177; AIF-178 F-4). A pid means something only on the machine that
// issued it. The stale rule used to test a lock's recorded pid HERE whatever
// machine wrote the lock, so on a network share a live lock written by another
// host -- whose pid does not exist here -- was judged stale and taken: two
// writers in one table. A host name is not enough to tell machines apart:
// measured 2026-12-05, WSL reports the same host name as the Windows host it
// runs on ("Grimwood"), and the two have separate pid spaces on one shared
// D: drive. So each lock now records a HOST ID derived from the machine's own
// identity, and a pid is tested only when the lock was written on this host.
//
//   Windows: "win-" + hash of the computer name and the serial number of the
//            Windows system volume. NOT the registry MachineGuid: every process
//            on one host must compute the same id, and a process whose HKLM is
//            redirected (RegOverridePredefKey, which the ODBC inspection runner
//            uses to register the driver privately) cannot read it. Measured
//            2026-12-05: with the GUID, the driver in that runner judged a
//            crashed child process's lock on the same host to be another
//            host's, and six crash-recovery probes went red.
//   Linux:   "nix-" + hash of /etc/machine-id (WSL distributions have their
//            own), else of the host name.
//
// The id is a hash of the machine identity, not the identity itself: lock
// files sit beside the data, on shares other people read.
struct HostIdentity { std::string name; std::string id; };

static std::string fnv64_hex(const std::string& s) {
    std::uint64_t h = 14695981039346656037ull;   // FNV-1a 64 offset basis
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << std::hex << h;
    return os.str();
}

static HostIdentity make_host_identity() {
    HostIdentity hi;
    std::string machine;
#ifdef _WIN32
    char cname[MAX_COMPUTERNAME_LENGTH + 1]{0};
    DWORD sz = MAX_COMPUTERNAME_LENGTH + 1;
    if (::GetComputerNameA(cname, &sz)) hi.name.assign(cname, sz); else hi.name = "winhost";
    char windir[MAX_PATH + 1]{0};
    DWORD serial = 0;
    const UINT n = ::GetSystemWindowsDirectoryA(windir, MAX_PATH);
    if (n >= 3 && n < MAX_PATH) {
        const char root[4] = { windir[0], ':', '\\', '\0' };
        if (::GetVolumeInformationA(root, nullptr, 0, &serial, nullptr, nullptr, nullptr, 0) && serial) {
            std::ostringstream os;
            os.imbue(std::locale::classic());
            os << "name:" << hi.name << "|vol:" << std::hex << serial;
            machine = os.str();
        }
    }
    const std::string kind = "win";
#else
    utsname u{};
    if (::uname(&u) == 0) hi.name = u.nodename; else hi.name = "unixhost";
    for (const char* f : {"/etc/machine-id", "/var/lib/dbus/machine-id"}) {
        std::ifstream in(f);
        if (in && std::getline(in, machine) && !machine.empty()) break;
        machine.clear();
    }
    const std::string kind = "nix";
#endif
    // No machine identity readable: fall back to the host name, so the rule is
    // never looser than comparing names.
    hi.id = kind + "-" + fnv64_hex(machine.empty() ? "name:" + hi.name : machine);
    return hi;
}

static const HostIdentity& this_host() {
    static const HostIdentity g = make_host_identity();
    return g;
}

// ---------------- this process, and the one a lock names ----------------------
//
// A process number is used again once its process has ended, so "a process with
// this number is running" does not say that it is the one that wrote the lock.
// A leftover lock whose number had gone to another program looked held until
// that program ended too (AIF120_LOCK_RECLAIM_V1 sec 5; measured over ODBC
// 2027-01-01). Number AND start time name one process for good, so each lock
// now records both (owner ruling 2027-01-01).
//
// The token is opaque: it is compared for equality and never as a time, so no
// clock setting can make a running owner look gone.
//
//   Windows: "win-" + the creation FILETIME, 20 digits
//   Linux:   "nix-" + PID namespace "." time namespace "." hash of the boot id,
//            16 hex digits "." start time in ticks since that boot, 20 digits
//            (ticks alone repeat from one boot to the next). /proc shows the
//            ticks in the READER's time namespace, so a container with its own
//            clock offset sees other ticks for the same live process. Tokens
//            from different namespaces are therefore not comparable (found by
//            member.ai.codex.local in the second opinion on PR 1328).
//   macOS:   "mac-" + seconds, 20 digits "." microseconds, 6 digits
//
// The widths are fixed so that a cut-off or damaged token never passes for a
// whole one (start_token_is_whole; second opinion on PR 1328).
//
// Empty when it cannot be read: no such process, no permission, or a platform
// with no reader here. Empty means "cannot tell" and never counts as evidence.
static std::string padded(std::string s, std::size_t width) {
    return s.size() < width ? std::string(width - s.size(), '0') + s : s;
}

#ifdef __linux__
// Is boot_id the kernel's own? A container manager may mount a made-up one over
// it (systemd-nspawn does). Two programs on one running kernel then read
// different boot ids, and a live owner looked like one from before a restart
// (reproduced by member.ai.codex.local, second opinion on PR 1328). So it counts
// only when it is a file of procfs and nothing is mounted on it by name.
static bool boot_id_is_the_kernels(const char* path) {
    struct statfs fs_info{};
    if (::statfs(path, &fs_info) != 0 || static_cast<unsigned long>(fs_info.f_type) != 0x9fa0ul) return false;   // PROC_SUPER_MAGIC
    std::ifstream mounts("/proc/self/mountinfo");
    std::string line;
    bool any = false;
    while (std::getline(mounts, line)) {
        // "36 35 98:0 /root /mount/point rw ...": field 5 is the mount point.
        std::istringstream fields(line);
        std::string skip, point;
        if (!(fields >> skip >> skip >> skip >> skip >> point)) return false;
        any = true;
        const std::string tail = "/sys/kernel/random/boot_id";
        if (point.size() >= tail.size() && point.compare(point.size() - tail.size(), tail.size(), tail) == 0) return false;
    }
    return any;
}

// Hash of the kernel's boot id, 16 hex digits; empty when it cannot be read or
// is not the kernel's own.
static const std::string& boot_hash() {
    static const std::string g = [] {
        const char* path = "/proc/sys/kernel/random/boot_id";
        std::ifstream in(path);
        std::string id;
        return in && std::getline(in, id) && !id.empty() && boot_id_is_the_kernels(path)
                   ? padded(fnv64_hex(id), 16) : std::string();
    }();
    return g;
}

// "pid:[4026531836]" -> "4026531836". A kernel without that kind of namespace
// has no such link, and every process then shares one, written "0". Empty when
// it cannot be read, as with no /proc.
static std::string own_namespace(const char* kind) {
    char buf[64];
    const ssize_t n = ::readlink((std::string("/proc/self/ns/") + kind).c_str(), buf, sizeof(buf));
    if (n < 0) {
        const bool absent = errno == ENOENT;
        return absent && ::access("/proc/self/stat", R_OK) == 0 ? std::string("0") : std::string();
    }
    const std::string text(buf, static_cast<std::size_t>(n));
    const auto open = text.find('['), close = text.find(']');
    return open == std::string::npos || close == std::string::npos || close < open + 2
               ? std::string() : text.substr(open + 1, close - open - 1);
}
#endif

// WHERE a process number counts. In another Linux PID namespace (a container)
// the same number names another process or none, so "no such process" says
// nothing about an owner there: kill() from a container could not see a live
// owner outside it, and the lock was taken (found by member.ai.codex.local and
// member.ai.grok.xai in the second opinion on PR 1328; older than that change).
//
//   Linux:   "nix-" + hash of the boot id "." PID namespace, "?" for a part
//            that cannot be read or, for the boot id, trusted
//   Others:  empty, one process space per host
static std::string own_pid_space() {
#ifdef __linux__
    const std::string ns = own_namespace("pid");
    return "nix-" + (boot_hash().empty() ? std::string("?") : boot_hash()) + "." + (ns.empty() ? "?" : ns);
#else
    return std::string();
#endif
}

static std::string process_start_token(unsigned long pid) {
#ifdef _WIN32
    HANDLE h = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!h) return std::string();
    FILETIME created{}, ended{}, kernel{}, user{};
    const BOOL ok = ::GetProcessTimes(h, &created, &ended, &kernel, &user);
    ::CloseHandle(h);
    if (!ok) return std::string();
    return "win-" + padded(std::to_string((static_cast<unsigned long long>(created.dwHighDateTime) << 32) | created.dwLowDateTime), 20);
#elif defined(__linux__)
    const std::string pid_ns = own_namespace("pid"), time_ns = own_namespace("time");
    if (boot_hash().empty() || pid_ns.empty() || time_ns.empty()) return std::string();
    // A /proc mounted for another PID namespace numbers processes differently,
    // so /proc/<pid> could be somebody else. Then nothing can be told.
    char self[32];
    const ssize_t self_len = ::readlink("/proc/self", self, sizeof(self));
    if (self_len <= 0 ||
        std::string(self, static_cast<std::size_t>(self_len)) != std::to_string(::getpid()))
        return std::string();
    std::ifstream in("/proc/" + std::to_string(pid) + "/stat");
    std::string line;
    if (!in || !std::getline(in, line)) return std::string();
    // Field 2 is the program name in parentheses and may hold spaces and ")",
    // so count from the LAST ")". Start time is field 22, the 20th after it.
    const auto close = line.rfind(')');
    if (close == std::string::npos) return std::string();
    std::istringstream rest(line.substr(close + 1));
    std::string field;
    for (int i = 0; i < 20; ++i) if (!(rest >> field)) return std::string();
    return "nix-" + pid_ns + "." + time_ns + "." + boot_hash() + "." + padded(field, 20);
#elif defined(__APPLE__)
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, static_cast<int>(pid) };
    struct kinfo_proc info{};
    std::size_t size = sizeof(info);
    if (::sysctl(mib, 4, &info, &size, nullptr, 0) != 0 || size == 0) return std::string();
    return "mac-" + padded(std::to_string(static_cast<long long>(info.kp_proc.p_starttime.tv_sec)), 20)
         + "." + padded(std::to_string(static_cast<long long>(info.kp_proc.p_starttime.tv_usec)), 6);
#else
    (void)pid;
    return std::string();
#endif
}

// This process's own token. Kept per process number AND process space: a fork()
// child inherits the kept value, and its parent's start time beside its own
// number would make its live locks look abandoned. A failed read is not kept,
// so the next lock tries again.
static std::string own_start_token(unsigned long pid, const std::string& space) {
    static std::mutex m;
    static unsigned long cached_pid = 0;
    static std::string cached_space, cached;
    std::lock_guard<std::mutex> guard(m);
    if (cached.empty() || cached_pid != pid || cached_space != space) {
        cached = process_start_token(pid);
        cached_pid = pid;
        cached_space = space;
    }
    return cached;
}

static std::vector<std::string> dotted_parts(const std::string& s, std::size_t from) {
    std::vector<std::string> parts;
    for (;;) {
        const auto dot = s.find('.', from);
        parts.push_back(s.substr(from, dot == std::string::npos ? dot : dot - from));
        if (dot == std::string::npos) return parts;
        from = dot + 1;
    }
}

static bool only(const std::string& s, const char* allowed, std::size_t min, std::size_t max) {
    return s.size() >= min && s.size() <= max && s.find_first_not_of(allowed) == std::string::npos;
}
static constexpr const char* kDec = "0123456789";
static constexpr const char* kHex = "0123456789abcdef";

// The full form of each platform's token, as process_start_token writes it.
static bool start_token_is_whole(const std::string& t) {
    if (t.size() <= 4) return false;
    const std::string kind = t.substr(0, 4);
    const auto p = dotted_parts(t, 4);
    if (kind == "win-") return p.size() == 1 && only(p[0], kDec, 20, 20);
    if (kind == "mac-") return p.size() == 2 && only(p[0], kDec, 20, 20) && only(p[1], kDec, 6, 6);
    if (kind == "nix-") return p.size() == 4 && only(p[0], kDec, 1, 20) && only(p[1], kDec, 1, 20) &&
                               only(p[2], kHex, 16, 16) && only(p[3], kDec, 20, 20);
    return false;
}

// Two tokens that were both read whole, by the same method, in the same
// namespaces and, on Linux, from the same boot, and differ. Anything else (one
// missing, another method, another namespace, another boot, damaged text)
// proves nothing. The boot part must match too (AIF-177, the note left by
// member.ai.grok.xai on PR 1328): a real earlier boot is already reclaimed by
// pidspace, so a pstart boot that differs while pidspace names this boot was
// altered, and must not make a live owner look gone.
static bool start_tokens_differ(const std::string& recorded, const std::string& running) {
    if (!start_token_is_whole(recorded) || !start_token_is_whole(running) ||
        recorded.compare(0, 4, running, 0, 4) != 0 || recorded == running) return false;
    if (running.compare(0, 4, "nix-") != 0) return true;
    const auto a = dotted_parts(recorded, 4), b = dotted_parts(running, 4);
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

// ---------------- process/session owner --------------------------------------

static std::string make_owner_string() {
    const std::string host = this_host().name;
#ifdef _WIN32
    const unsigned long pid = static_cast<unsigned long>(::GetCurrentProcessId());
#else
    const unsigned long pid = static_cast<unsigned long>(::getpid());
#endif

    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();

    // AIF-116 / AIF-031: this string is an IDENTITY TOKEN that is parsed back,
    // not display text. It must never carry locale digit grouping -- a stray
    // "16,984" makes the pid unparseable and every live lock look stale.
    // Imbued here as defence in depth; the cause is fixed in
    // include/runtime/utf8_init.hpp.
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << host << ":" << pid << ":" << ms;
    return os.str();
}

// The process owner token. `id` is minted once and never changes. `member` is
// pushed in by the shell (see set_current_member) and may change during a
// session; it is attribution, never equality.
static Owner& mutable_current_owner() {
    static Owner g_owner{ make_owner_string(), std::string() };
    return g_owner;
}

// WM-3e-3 (AIF-177): see set_acting_owner in xbase_locks.hpp.
static thread_local const Owner* t_acting_owner = nullptr;

const Owner& current_owner() {
    return t_acting_owner ? *t_acting_owner : mutable_current_owner();
}

const Owner* set_acting_owner(const Owner* owner) noexcept {
    const Owner* prior = t_acting_owner;
    t_acting_owner = owner;
    return prior;
}
static std::atomic<unsigned long long> lease_sequence{0};
static std::recursive_mutex lock_mutex;
Owner new_owner(std::string member) {
    return {make_owner_string() + ":session:" + std::to_string(++lease_sequence), std::move(member)};
}

void set_current_member(std::string member) {
    mutable_current_owner().member = std::move(member);
}

// ---------------- in-memory bookkeeping (this process only) -------------------

struct ReaderLease { std::string path; Owner owner; };
struct LockBook {
    std::vector<ReaderLease> readers;
    bool table{false};
    std::unordered_set<std::uint64_t> recs;
    // Record-level writers (owner ruling 2026-12-19 PT, "record level locks").
    // Kept apart from `recs` on purpose: these belong to an open SQL
    // transaction's OWNER (a connection), not to the process, and UNLOCK
    // (release_user_locks) must not drop them.
    std::unordered_map<std::uint64_t, Owner> staged;
    std::vector<ReaderLease> writers;   // "<table>.lock.w<hash>" sidecars
    // Waiting changes of this area stand on the table lock (table_lock_waits).
    bool table_waits{false};
    // Its holder let the table lock go meanwhile: drop it once nothing waits.
    bool table_drop_after{false};
};

static std::unordered_map<const DbArea*, LockBook>& book() {
    static std::unordered_map<const DbArea*, LockBook> g;
    return g;
}

// ONE LOCK FILE SERVES EVERY WORK AREA OF THIS PROGRAM ON A TABLE (USE ... AGAIN),
// so the area that lets go first must leave it to the others (2026-12-31 PT, a
// change lost at COMMIT; found by Codex). Does another area still need the
// record, for a waiting change or by the user's own LOCK?
static bool record_needed_elsewhere(const DbArea& a, std::uint64_t recno, const Owner& me) {
    for (const auto& [area, held] : book()) {
        if (area == &a || area->filename() != a.filename()) continue;
        const auto f = held.staged.find(recno);
        if ((f != held.staged.end() && f->second == me) || held.recs.count(recno)) return true;
    }
    return false;
}

// ---------------- paths -------------------------------------------------------

static std::string resolved_db_path(const DbArea& a) {
    return a.filename();
}

static std::string table_lock_path(const DbArea& a) {
    fs::path p = resolved_db_path(a);
    p += ".lock";
    return p.string();
}

// WM-6 (AIF-177): the commit-pending sidecar. It sits in the "<table>.lock."
// namespace on purpose: reader leases already refuse any foreign sidecar there
// that is not itself a reader lease, so publishing it shuts new readers out
// with no new check on the reader side.
static std::string table_pending_path(const DbArea& a) {
    return table_lock_path(a) + ".pending";
}

// Record-level writers: one shared write-intent sidecar per writer, in the
// "<table>.lock." namespace on purpose. try_lock_table (FLOCK, PACK) and the
// exclusive try_lock_table_intent already refuse any foreign sidecar there, so
// a table with an open record-level writer is fenced from them with no new
// check on their side. The name is the owner's hash, so the same owner always
// finds its own sidecar again.
static std::string table_writer_path(const DbArea& a, const Owner& me) {
    return table_lock_path(a) + ".w" + fnv64_hex(me.id);
}

static std::string record_lock_path(const DbArea& a, std::uint64_t recno) {
    fs::path p = resolved_db_path(a);
    p += ".lock.";
    p += std::to_string(recno);
    return p.string();
}

// ---------------- lock file metadata -----------------------------------------

struct LockMeta {
    std::string owner;
    unsigned long pid{0};
    long long ms{0};
    // AIF-116: distinguishes "the owner's pid was read cleanly" from "the pid
    // could not be determined". pid==0 cannot carry that distinction, because
    // is_pid_alive(0) is false and would make an unreadable owner look dead.
    bool pid_valid{false};
    std::string member;              // AIF-144 stage 1; empty means none recorded
    bool has_member{false};
    std::string kind;                // WM-6: "intent" for a write-intent table lock
    std::string host;                // WM-12: the writer's host name (display)
    std::string hostid;              // WM-12: the writer's host id; empty from older writers
    std::string pstart;              // the writer's start token; empty from older writers
    std::string pidspace;            // where its pid counts (Linux); empty from older writers
};

// Trailing CR / stray whitespace tolerated; anything else is a parse failure.
static std::string trim_ascii_ws(std::string s) {
    const auto is_ws = [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n';
    };
    while (!s.empty() && is_ws(s.front())) s.erase(s.begin());
    while (!s.empty() && is_ws(s.back()))  s.pop_back();
    return s;
}

// Asks whether a lock file is there, and never throws. On Windows a file that is
// being deleted can answer "access denied" instead of yes or no for a moment.
// fs::exists(path) throws then, which ended a program that only had to wait
// (build-msvc of PR 1367: two engines, one table). So look again, 50 times and at
// least 50 ms. Unknown: still no answer.
enum class PathLook { Absent, Present, Unknown };
static PathLook look_at_path(const std::string& path) {
    for (int looks = 1;; ++looks) {
        std::error_code ec;
        const bool there = fs::exists(path, ec);
        if (!ec) return there ? PathLook::Present : PathLook::Absent;
        if (looks >= 50) return PathLook::Unknown;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
// Fail closed: a lock file that nobody can ask about counts as there.
static bool lock_may_exist(const std::string& path) {
    return look_at_path(path) != PathLook::Absent;
}

// WM-1 (owner ruling 2026-12-04): a lock its owner is releasing is contention,
// not I/O. On Windows a lock deleted while another handle is open lingers
// "delete pending": exists() may say yes or fail, and opening or creating it
// is ACCESS_DENIED, for a few milliseconds. So this is true only if the path
// is (or was already) seen and then goes away within a short bound. A path
// never seen (missing parent, ACL denial on create) or one that stays put
// (an unreadable lock) is false, and the caller keeps reporting Io. Called on
// error paths only, so the bounded wait never touches a successful lock.
static bool lock_was_released(const std::string& path, bool already_seen) {
    bool seen = already_seen;
    for (int i = 0; i < 50; ++i) {
        std::error_code ec;
        const bool exists = fs::exists(path, ec);
        if (!ec && !exists) return seen;
        seen = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

static bool read_lock_meta(const std::string& path, LockMeta& meta,
                           PathLockFailure* failure = nullptr) {
    std::ifstream f(path, std::ios::binary);
    // A failed open is retried while the path still exists. On Windows a lock
    // whose owner is deleting it refuses opens until the delete completes, and
    // its owner can publish a NEW lock at the same path within that window, so
    // one failed open followed by "it exists" is not evidence of an unreadable
    // lock. Measured on GitHub's Windows runners (beta 1.d release build): 1 in
    // about 2000 churned acquisitions read as Io. Locally never.
    for (int i = 0; !f && i < 50; ++i) {
        std::error_code ec;
        if (!fs::exists(path, ec) && !ec) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        f.clear();
        f.open(path, std::ios::binary);
    }
    if (!f) {
        // WM-1 (owner ruling 2026-12-04): a lock that is GONE by the time we
        // open it was released by its owner after the caller's exists check.
        // That is contention (retryable 40001), not I/O. A lock that is still
        // there but cannot be read stays Io.
        if (failure) *failure = lock_was_released(path, true) ? PathLockFailure::Contended
                                                              : PathLockFailure::Io;
        return false;
    }

    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("owner=", 0) == 0) {
            meta.owner = line.substr(6);
        } else if (line.rfind("member=", 0) == 0) {
            // AIF-144 stage 1. An older writer emits no such line, and this
            // reader then leaves has_member false -- which is the honest
            // answer, not a degraded one. Conversely an OLDER READER skips this
            // line entirely, because the loop only recognises keys it knows:
            // the tolerate-unknown precedent (R130's posture KEY lines). So the
            // sidecar format needs no version bump in either direction.
            const std::string m = trim_ascii_ws(line.substr(7));
            if (!m.empty()) { meta.member = m; meta.has_member = true; }
        } else if (line.rfind("kind=", 0) == 0) {
            // WM-6 (AIF-177). Same tolerate-unknown rule as member=: an older
            // reader skips the line and sees an ordinary table lock, which
            // refuses its readers -- the stricter answer, never a looser one.
            meta.kind = trim_ascii_ws(line.substr(5));
        } else if (line.rfind("host=", 0) == 0) {
            // WM-12. Tolerate-unknown again: an older reader skips both lines.
            meta.host = trim_ascii_ws(line.substr(5));
        } else if (line.rfind("hostid=", 0) == 0) {
            meta.hostid = trim_ascii_ws(line.substr(7));
        } else if (line.rfind("pstart=", 0) == 0) {
            meta.pstart = trim_ascii_ws(line.substr(7));
        } else if (line.rfind("pidspace=", 0) == 0) {
            meta.pidspace = trim_ascii_ws(line.substr(9));
            if (meta.pidspace.empty()) meta.pidspace = "?";   // damaged, not absent
        } else if (line.rfind("pid=", 0) == 0) {
            // AIF-116: parse STRICTLY, and require the WHOLE field to be
            // consumed. std::stoul takes the longest valid prefix and does
            // NOT throw on trailing junk, so a locale-grouped "pid=16,984"
            // silently yielded 16 -- a pid that is not alive, which sent
            // every live lock down the stale-recovery path and defeated
            // mutual exclusion. Leaving pid_valid false on failure is what
            // makes the caller fail closed instead of open.
            const std::string raw = trim_ascii_ws(line.substr(4));
            try {
                std::size_t consumed = 0;
                const unsigned long v = std::stoul(raw, &consumed);
                if (!raw.empty() && consumed == raw.size()) {
                    meta.pid       = v;
                    meta.pid_valid = true;
                }
            } catch (...) {
                // pid_valid stays false: owner is UNKNOWN, not dead.
            }
        } else if (line.rfind("ms=", 0) == 0) {
            try {
                meta.ms = std::stoll(line.substr(3));
            } catch (...) {
                meta.ms = 0;
            }
        }
    }

    if (failure && f.bad()) {
        *failure = PathLockFailure::Io;
        return false;
    }
    if (failure && meta.owner.empty()) {
        // AIF-181: libc++ (macOS) opens a directory and reports the failed read
        // as end of file, never bad(). A path that is there and is not a
        // regular file is unreadable, not contended, whatever the library says.
        std::error_code ec;
        const fs::file_status st = fs::status(path, ec);
        if (!ec && fs::exists(st) && !fs::is_regular_file(st)) {
            *failure = PathLockFailure::Io;
            return false;
        }
        *failure = PathLockFailure::Contended;
    }
    return !meta.owner.empty();
}

static bool read_owner_from_file(const std::string& path, std::string& out_owner) {
    LockMeta meta;
    if (!read_lock_meta(path, meta)) {
        out_owner.clear();
        return false;
    }

    out_owner = meta.owner;
    return true;
}

static std::string lock_file_body(const Owner& owner, const char* kind = nullptr) {
    // AIF-116: the sidecar is a machine-read protocol file, not output. Its
    // numbers are parsed back by read_lock_meta and must be locale-immune.
    std::ostringstream out;
    out.imbue(std::locale::classic());

#ifdef _WIN32
    const unsigned long pid = static_cast<unsigned long>(::GetCurrentProcessId());
#else
    const unsigned long pid = static_cast<unsigned long>(::getpid());
#endif

    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();

    out << "DotTalk++ lock\n";
    // WM-6: the kind line comes BEFORE the owner line. A reader that catches
    // the file half written and still finds an owner has therefore seen the
    // kind too; one that finds no owner fails closed, as it always did.
    if (kind && *kind) out << "kind=" << kind << "\n";
    out << "owner=" << owner.id << "\n";
    // Written ONLY when non-empty, so a reader can tell "no member recorded"
    // from "a member whose name is blank". R6 at the file format.
    if (!owner.member.empty()) out << "member=" << owner.member << "\n";
    // WM-12: before pid=, so a reader that finds the pid has found the host.
    out << "host="   << this_host().name << "\n";
    out << "hostid=" << this_host().id   << "\n";
    // Before pid= for the same reason. Left out when it cannot be read, and an
    // older reader skips the line: both then apply the rule by number alone.
    const std::string space = own_pid_space();
    if (!space.empty()) out << "pidspace=" << space << "\n";
    const std::string started = own_start_token(pid, space);
    if (!started.empty()) out << "pstart=" << started << "\n";
    out << "pid="   << pid      << "\n";
    out << "ms="    << ms       << "\n";
    return out.str();
}

// A lock is mutual exclusion only if creating its sidecar is atomic. The old
// exists()+ofstream(trunc) pair left a race where two processes could both see
// absence and the second could overwrite the first process's live owner token.
// Exactly one creator must win, and the payload must be complete before any
// reader can see the lock.
//
// OI-084 (owner card "Yes, both parts", 2026-12-12). This used to create the
// lock with CREATE_NEW / O_EXCL and only THEN write the owner body, so for a
// moment the lock existed EMPTY. A process stopped in that moment left a 0-byte
// lock with no owner in it, which AIF-116 (fail closed) must presume alive, so
// nothing ever reclaimed it: measured on Grimwood 2026-12-12, PARLL.dbf.lock
// blocked SQLSEL_PARALLEL in every run until moved aside by hand. Now the body
// is written to a private temp file in the lock's folder, flushed, and then
// PUBLISHED under the lock name by an operation that fails if the name exists
// (Windows MoveFileExW without REPLACE_EXISTING; POSIX link()). Exclusion is
// unchanged and a lock is never visible empty. A filesystem that refuses hard
// links (FAT, exFAT) on POSIX falls back to the old create-then-write path.
static std::string lock_temp_path(const std::string& path) {
    static std::atomic<unsigned long long> serial{0};
#ifdef _WIN32
    const unsigned long pid = static_cast<unsigned long>(::GetCurrentProcessId());
#else
    const unsigned long pid = static_cast<unsigned long>(::getpid());
#endif
    // Beside the lock (a hard link / rename must stay on one volume) but
    // OUTSIDE every "<table>.lock." sidecar namespace: foreign_sidecars()
    // reads any name with that prefix as a record lock, so a temp named after
    // the lock made a racing table lock lose with "record locked" (measured,
    // dottalkpp_lock_protocol_test 5 of 20 runs, before this name).
    const fs::path lock(path);
    const fs::path dir = lock.has_parent_path() ? lock.parent_path() : fs::path();
    return (dir / (".x64lock-" + std::to_string(pid) + "-" + std::to_string(++serial) + ".tmp")).string();
}

// OWNER RULING 2026-12-15 (card "Yes, open the PR", after the prototype was
// measured on Grimwood: 1-row SQLSEL INSERT median 25.0 -> 17.6 ms, 200
// record locks ~740 -> ~466 ms): a lock
// file is NOT synced to disk. A lock never outlives its process -- after a
// crash or power cut every lock is stale and is reclaimed -- so durability
// buys nothing for the lock itself, and it cost three FlushFileBuffers per
// SQLSEL statement on Windows. What a power cut CAN leave is a lock whose
// metadata landed and whose body did not: 0 bytes, or (NTFS) a body of zero
// bytes. empty_lock_is_abandoned treats both as empty and reclaims them after
// the grace. DOTTALK_LOCK_SYNC=1 restores the old sync, for A/B timing.
static bool lock_sync_enabled() {
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_LOCK_SYNC");
        return v && v[0] == '1';
    }();
    return on;
}

static bool write_lock_file(const std::string& path, const Owner& owner, std::string* err,
                            PathLockFailure* failure = nullptr, const char* kind = nullptr) {
    if (xbase::ramfs::is_virtual(path)) return true;
    const std::string body = lock_file_body(owner, kind);
    const std::string temp = lock_temp_path(path);

#ifdef _WIN32
    const fs::path lock_path(path);
    const fs::path temp_path(temp);
    HANDLE h = ::CreateFileW(temp_path.c_str(), GENERIC_WRITE, 0,
                             nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        if (failure) *failure = PathLockFailure::Io;
        if (err) *err = "cannot create lock";
        return false;
    }

    std::size_t off = 0;
    bool ok = true;
    while (off < body.size()) {
        const DWORD want = static_cast<DWORD>(std::min<std::size_t>(
            body.size() - off, static_cast<std::size_t>(0xFFFFFFFFu)));
        DWORD wrote = 0;
        if (!::WriteFile(h, body.data() + off, want, &wrote, nullptr) || wrote == 0) {
            ok = false;
            break;
        }
        off += wrote;
    }
    if (ok && lock_sync_enabled()) ok = ::FlushFileBuffers(h) != FALSE;
    ::CloseHandle(h);
    if (!ok) {
        ::DeleteFileW(temp_path.c_str());
        if (failure) *failure = PathLockFailure::Io;
        if (err) *err = "write failed";
        return false;
    }
    if (!::MoveFileExW(temp_path.c_str(), lock_path.c_str(),
                       lock_sync_enabled() ? MOVEFILE_WRITE_THROUGH : 0)) {
        const DWORD e = ::GetLastError();
        ::DeleteFileW(temp_path.c_str());
        const bool exists = (e == ERROR_FILE_EXISTS || e == ERROR_ALREADY_EXISTS);
        if (failure) *failure = (exists || (e == ERROR_ACCESS_DENIED && lock_was_released(path, false)))
            ? PathLockFailure::Contended : PathLockFailure::Io;
        if (err) *err = exists ? "lock exists" : "cannot create lock";
        return false;
    }
    return true;
#else
    auto write_all = [&](int fd) {
        std::size_t off = 0;
        while (off < body.size()) {
            const ssize_t wrote = ::write(fd, body.data() + off, body.size() - off);
            if (wrote <= 0) return false;
            off += static_cast<std::size_t>(wrote);
        }
        return !lock_sync_enabled() || ::fsync(fd) == 0;
    };

    const int tfd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (tfd < 0) {
        if (failure) *failure = PathLockFailure::Io;
        if (err) *err = "cannot create lock";
        return false;
    }
    bool ok = write_all(tfd);
    if (::close(tfd) != 0) ok = false;
    if (!ok) {
        (void)::unlink(temp.c_str());
        if (failure) *failure = PathLockFailure::Io;
        if (err) *err = "write failed";
        return false;
    }
    if (::link(temp.c_str(), path.c_str()) == 0) {
        (void)::unlink(temp.c_str());
        return true;
    }
    const int link_errno = errno;
    (void)::unlink(temp.c_str());
    if (link_errno == EEXIST) {
        if (failure) *failure = PathLockFailure::Contended;
        if (err) *err = "lock exists";
        return false;
    }
    // Android app sandboxes (Termux) refuse link(2) with EACCES via SELinux,
    // even for a temp file this process just created in the same folder.
    if (link_errno != EPERM && link_errno != EACCES && link_errno != ENOTSUP && link_errno != EOPNOTSUPP &&
        link_errno != ENOSYS && link_errno != EXDEV) {
        if (failure) *failure = PathLockFailure::Io;
        if (err) *err = "cannot create lock";
        return false;
    }

    // No hard links on this filesystem: the old create-then-write path.
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
        if (failure) *failure = errno == EEXIST ? PathLockFailure::Contended : PathLockFailure::Io;
        if (err) *err = (errno == EEXIST) ? "lock exists" : "cannot create lock";
        return false;
    }
    ok = write_all(fd);
    if (::close(fd) != 0) ok = false;
    if (!ok) {
        (void)::unlink(path.c_str());
        if (failure) *failure = PathLockFailure::Io;
        if (err) *err = "write failed";
    }
    return ok;
#endif
}

// Remove a lock sidecar, riding out a brief sharing violation.
//
// On Windows a delete FAILS while another process has the file open without
// FILE_SHARE_DELETE, and std::ifstream opens that way. Another process reads a
// sidecar for a few microseconds every time it checks whether a table is
// locked, so a release that lands in that window used to fail -- and the
// rollback in try_lock_table ignores the result, so a lock refused in a race
// LEFT ITS SIDECAR BEHIND, owned by a live process, until that process exited.
// Measured 2026-12-04: dottalkpp_lock_protocol_test red 4 of 30 runs ("race
// winner did not remove its table sidecar"). The reader closes the file at
// once, so a short bounded retry is enough; a file still present after it is
// reported as before. A sidecar already gone counts as removed.
static void remove_lock_file(const std::string& path, std::error_code& ec) {
    for (int attempt = 0; ; ++attempt) {
        ec.clear();
        fs::remove(path, ec);
        if (!ec) return;
        std::error_code exists_ec;
        if (!fs::exists(path, exists_ec) && !exists_ec) { ec.clear(); return; }
        if (attempt >= 50) return;   // about 50 ms in all
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

static bool force_remove(const std::string& path, std::string* err) {
    // In-memory tables (AIF-043 V3): a RAM table is process-local/single-area --
    // there is no OS lock file to touch, so locking is a no-op success.
    if (xbase::ramfs::is_virtual(path)) return true;
    std::error_code ec;
    remove_lock_file(path, ec);
    if (ec && lock_may_exist(path)) {
        if (err) *err = "force unlock failed";
        return false;
    }
    return true;
}

// OI-084: true for a 0-byte lock whose last write is older than the grace.
static constexpr auto kEmptyLockGrace = std::chrono::seconds(10);
static bool empty_lock_is_abandoned(const std::string& path) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec) return false;
    // A body that is all zero bytes is the same "no owner" as 0 bytes: what
    // NTFS can leave when a power cut lands after the size but before the
    // data (lock files are not synced). Any non-zero byte is owner text and
    // stays under AIF-116 (presumed alive).
    if (size != 0) {
        if (size > 4096) return false;
        std::ifstream in(path, std::ios::binary);
        if (!in) return false;
        char c = 0;
        std::uintmax_t n = 0;
        while (in.get(c)) {
            if (c != '\0') return false;
            ++n;
        }
        if (n != size) return false;
    }
    const auto written = fs::last_write_time(path, ec);
    if (ec) return false;
    const auto age = fs::file_time_type::clock::now() - written;
    return age > kEmptyLockGrace;
}

// Removes such a lock and prints one line naming it. True when it is gone.
static bool reclaim_abandoned_empty_lock(const std::string& path) {
    if (!empty_lock_is_abandoned(path)) return false;
    std::string ignored;
    if (!force_remove(path, &ignored)) return false;
    std::cerr << "LOCK: reclaimed an empty lock file left by an interrupted run: " << path << "\n";
    return true;
}


static bool is_pid_alive(unsigned long pid) {
    if (pid == 0) return false;

    // Only a clear "no such process" counts as gone. A question that fails for
    // any other reason has no answer, and the owner is presumed alive.
#ifdef _WIN32
    HANDLE h = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!h) return ::GetLastError() != ERROR_INVALID_PARAMETER;

    DWORD exit_code = 0;
    const BOOL ok = ::GetExitCodeProcess(h, &exit_code);
    ::CloseHandle(h);

    return !ok || exit_code == STILL_ACTIVE;
#else
    // A number past pid_t would reach kill() negative and ask about a group.
    if (pid > static_cast<unsigned long>(std::numeric_limits<pid_t>::max())) return true;
    return ::kill(static_cast<pid_t>(pid), 0) == 0 || errno != ESRCH;
#endif
}

// WM-12 (AIF-178 F-4). Was this lock written on this host? A lock carrying a
// host id is compared by id. One from an older writer has none; its owner token
// still begins "<host name>:", and that is compared case-insensitively, which is
// exactly as loose as the old rule and no looser for anything written from now
// on. An owner with no host part is not provably local.
static bool written_here(const LockMeta& meta) {
    if (!meta.hostid.empty()) return meta.hostid == this_host().id;
    const auto colon = meta.owner.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    const std::string a = meta.owner.substr(0, colon);
    const std::string& b = this_host().name;
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

// Does the recorded process number count here? See own_pid_space. A lock from an
// older build records no space, and keeps the old rule.
enum class PidSpace { Here, EarlierBoot, CannotTell };
static PidSpace pid_space_of(const LockMeta& meta) {
#ifdef __linux__
    if (meta.pidspace.empty()) return PidSpace::Here;
    if (meta.pidspace.compare(0, 4, "nix-") != 0) return PidSpace::CannotTell;
    const auto theirs = dotted_parts(meta.pidspace, 4);
    const auto ours = dotted_parts(own_pid_space(), 4);
    if (theirs.size() != 2) return PidSpace::CannotTell;
    const bool boot_known = only(theirs[0], kHex, 16, 16);
    if (!boot_known && theirs[0] != "?") return PidSpace::CannotTell;
    // This machine has started again since: no process of that boot is left.
    // Both ids are the kernel's own (boot_id_is_the_kernels).
    if (boot_known && only(theirs[1], kDec, 1, 20) && ours[0] != "?" && theirs[0] != ours[0])
        return PidSpace::EarlierBoot;
    return only(theirs[1], kDec, 1, 20) && theirs == ours ? PidSpace::Here : PidSpace::CannotTell;
#else
    (void)meta;
    return PidSpace::Here;
#endif
}

// THE STALE RULE, in one place (it was three copies). A lock may be reclaimed
// only when its owner is PROVABLY gone: the pid was parsed cleanly (AIF-116),
// the lock was written on THIS host (WM-12) and in THIS process space, and that
// pid is not alive here, or is alive but belongs to a process that started at
// another time than the writer (the number was used again). A lock from before
// this machine's last start is dead too. Anything else -- unreadable, written
// elsewhere, or by an older build that recorded neither -- is presumed alive. A
// crashed lock of a remote host or of another container is therefore cleared
// there, or by hand.
static bool owner_provably_dead(const LockMeta& meta) {
    if (!meta.pid_valid || !written_here(meta)) return false;
    switch (pid_space_of(meta)) {
        case PidSpace::CannotTell:  return false;
        case PidSpace::EarlierBoot: return true;
        case PidSpace::Here:        break;
    }
    if (!is_pid_alive(meta.pid)) return true;
    return !meta.pstart.empty() && start_tokens_differ(meta.pstart, process_start_token(meta.pid));
}

// Who holds it, for the refusal a person reads: the program on this host, with
// the member it recorded, or the host a lock came from.
static std::string held_elsewhere_note(const LockMeta& meta) {
    if (written_here(meta)) {
        if (!meta.pid_valid) return std::string();
        return " (held by " + (meta.has_member ? meta.member + ", " : std::string()) +
               "process " + std::to_string(meta.pid) + ")";
    }
    const auto colon = meta.owner.find(':');
    const std::string host = !meta.host.empty() ? meta.host
                           : colon == std::string::npos ? std::string("unknown") : meta.owner.substr(0, colon);
    return " (held from host " + host + ")";
}

// AIF-144 stage 1b. ONE PLACE DECIDES WHETHER A LOCK IS MINE.
//
// Four sites used to compare the recorded owner field against this process's
// token by hand -- remove_if_owned, create_or_validate_owned, and twice in the
// table-lock check inside try_lock_record. Four hand-written implementations of
// one rule, and nothing forced them to agree: unspell any single one and no
// test would notice.
//
// This comment deliberately DESCRIBES that comparison instead of quoting it, so
// a maintainer grepping for the old spelling to confirm none survive does not
// match the paragraph explaining that none survive. Three separate documents
// today were caught spelling the pattern they were warning about.
//
// It also left Owner::operator== with ZERO CALLERS in the whole tree, which is
// the AIF-079 shape (registered and unreachable) and made stage 1's stated
// decision -- "the member is deliberately outside operator==" -- a decision
// about an operator nobody invoked. The rule was real; it was enforced by four
// string comparisons rather than by the operator that claimed to express it.
//
// Today this is EXACTLY the liveness token, byte for byte what it replaced.
// Its value is that AIF-144 sec 7's member-aware refusal rule -- "only the
// principal may release across a member switch" -- now has ONE site to land in
// rather than four to be applied consistently across.
static bool lock_is_mine(const LockMeta& meta, const Owner& me) {
    return Owner{meta.owner, meta.member} == me;
}

static bool remove_if_owned(const std::string& path, const Owner& me, std::string* err) {
    if (xbase::ramfs::is_virtual(path)) return true;  // RAM table: no OS lock file
    if (!lock_may_exist(path)) return true;

    LockMeta meta;
    if (!read_lock_meta(path, meta)) {
        if (err) *err = "unknown owner";
        return false;
    }

    if (!lock_is_mine(meta, me)) {
        if (err) *err = "not lock owner";
        return false;
    }

    std::error_code ec;
    remove_lock_file(path, ec);
    if (ec && lock_may_exist(path)) {
        if (err) *err = "unlock failed";
        return false;
    }
    return true;
}

static bool create_or_validate_owned(const std::string& path, const Owner& me, std::string* err,
                                     PathLockFailure* failure = nullptr,
                                     const char* kind = nullptr) {
    if (xbase::ramfs::is_virtual(path)) return true;  // RAM table: lock is a no-op success
    const PathLook look = look_at_path(path);
    if (look == PathLook::Unknown) {
        if (failure) *failure = PathLockFailure::Io;
        if (err) *err = "cannot inspect lock";
        return false;
    }
    if (look == PathLook::Absent) return write_lock_file(path, me, err, failure, kind);

    // OI-084: an EMPTY lock older than the grace below was left by a process
    // stopped between creating the file and writing its owner (only builds
    // before the atomic publish above could do that, or a foreign tool). It
    // names no owner, so it cannot be anyone's live lock: reclaim it and say
    // so. The grace covers a creator on an older build that is still between
    // its two steps (microseconds in practice). A lock that carries ANY owner
    // text still follows AIF-116 below and is never reclaimed on age.
    if (reclaim_abandoned_empty_lock(path)) return write_lock_file(path, me, err, failure, kind);

    LockMeta meta;
    if (!read_lock_meta(path, meta, failure)) {
        if (err) *err = "lock exists";
        return false;
    }

    // Re-entrant lock in same process/session.
    if (lock_is_mine(meta, me)) {
        return true;
    }

    // Stale lock: owner process is PROVABLY gone.
    // AIF-116: fail CLOSED. Only an owner whose pid was parsed cleanly may be
    // declared stale. An unreadable or malformed owner is presumed ALIVE and
    // its lock is respected. The old test treated "cannot tell" as "go ahead",
    // which is how a grouped pid turned every live lock into a free one.
    // WM-12: and only a lock written on this host (owner_provably_dead).
    if (owner_provably_dead(meta)) {
        std::string ignored;
        if (!force_remove(path, &ignored)) {
            if (failure) *failure = PathLockFailure::Io;
            if (err) *err = "stale lock exists";
            return false;
        }
        return write_lock_file(path, me, err, failure, kind);
    }

    if (failure) *failure = PathLockFailure::Contended;
    if (err) *err = "lock exists" + held_elsewhere_note(meta);
    return false;
}

// What one look at a lock sidecar found.
enum class LockLook { Absent, Read, Unreadable };

// Looks at a lock sidecar until it is read, or found absent.
//
// An owner can release its lock after the look at the file and before it is
// read. Then there is nothing to read, and no lock, or already the next one:
// look again. A lock that stays unreadable is refused (AIF-116): after 20 looks
// and 50 ms, or at once the second time that it cannot be opened, because
// read_lock_meta() has then waited itself. Time alone is not enough: on Windows
// a file that is being deleted refuses to open, a sleep of 1 ms can take 15, and
// 50 ms then hold two or three looks.
//
// PR 1357 gave foreign_sidecar() this retry. The table-lock checks of a writer
// (foreign_table_lock_refuses_writer) and of a staged row (table_state) looked
// only twice, so they share it now. Only an absent file gives Absent, so the
// answer stays fail closed. reclaim_empty says whether an abandoned empty lock
// (OI-084) counts as absent, as each caller did before.
//
// The callers hold lock_mutex. The wait is bounded: a file that stays but does
// not open ends it at the second such look, and any other failure ends it after
// 20 looks and 50 ms. A file that is absent or readable is answered at once.
static LockLook look_for_lock(const std::string& path, LockMeta& meta, bool reclaim_empty) {
    const auto give_up = std::chrono::steady_clock::now() + std::chrono::milliseconds(50);
    int closed = 0;   // looks at a file that stayed but did not open
    for (int looks = 1;; ++looks) {
        std::error_code ec;
        if (!fs::exists(path, ec) && !ec) return LockLook::Absent;
        // OI-084: an empty sidecar past the grace names no owner and is not live.
        if (reclaim_empty && !ec && reclaim_abandoned_empty_lock(path)) return LockLook::Absent;
        meta = {};
        PathLockFailure why = PathLockFailure::None;
        if (!ec && read_lock_meta(path, meta, &why)) return LockLook::Read;
        if (why == PathLockFailure::Io) ++closed;
        if (closed > 1 || (looks >= 20 && std::chrono::steady_clock::now() >= give_up)) {
            return LockLook::Unreadable;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

// A table fence and a record writer use a two-sided handshake:
//
//   table side  -- publish the table lock, then reject any older foreign
//                  record lock that was already in flight;
//   record side -- check the table lock, publish the record lock, then check
//                  the table lock again before the caller may write.
//
// The second record-side check closes the only interleaving that a single
// pre-check cannot: a writer checks an empty table-lock path just before a
// reader publishes its table fence. Both operations are non-blocking.
// Readers publish before checking writers; writers check readers after publishing.
// Therefore overlapping acquisitions cannot both return success. Unknown metadata
// is an access failure, never evidence of a dead owner or retryable contention.
static bool lock_kind_admits_readers(const std::string& kind) {
    return kind == "intent" || kind == "writer" || kind == "stage" || kind == "fence";
}

static bool foreign_sidecar(const std::string& path, const Owner& me,
                            std::string* err, ReadLockFailure* failure, const char* kind = "table",
                            bool intent_admits_readers = false) {
    LockMeta meta;
    switch (look_for_lock(path, meta, true)) {
    case LockLook::Absent: return false;
    case LockLook::Unreadable:
        if (err) *err = std::string(kind) + " locked (owner unreadable)";
        if (failure) *failure = ReadLockFailure::Access;
        return true;
    case LockLook::Read: break;
    }
    if (lock_is_mine(meta, me)) return false;
    if (owner_provably_dead(meta)) {
        if (force_remove(path, err)) return false;
        if (failure) *failure = ReadLockFailure::Access;
        return true;
    }
    // WM-6 (AIF-177, OW4 option A): a write-intent table lock admits readers.
    // Its commit is fenced from them by the pending sidecar instead.
    // Record-level writers (2026-12-19 PT): so do a writer's shared intent
    // ("writer"), a staged row ("stage": nothing is written until commit) and
    // the commit fence before its pending mark ("fence").
    if (intent_admits_readers && lock_kind_admits_readers(meta.kind)) return false;
    if (err) *err = std::string(kind) + " locked" + held_elsewhere_note(meta);
    if (failure) *failure = ReadLockFailure::Conflict;
    return true;
}
// SidecarSkip: which foreign writer sidecars a caller looks past.
//   None        -- every foreign sidecar counts (FLOCK, exclusive intent).
//   ForReaders  -- a reader lease looks past writer/stage/fence kinds.
//   ForFence    -- the commit fence looks past other writers' shared intent
//                  and their staged rows (row locks already keep them off
//                  this commit's rows); a short REPLACE lock still counts.
enum class SidecarSkip { None, ForReaders, ForFence };

// The logs of COMMITs that a directory scan saw beside a table.
struct RedoLogs {
    bool usual = false;                 // <table>.tbj
    std::vector<std::string> further;   // the <n> of each <table>.tbj<n>, of a second writer
    void look(const std::string& name, const std::string& log_prefix) {
        if (name.rfind(log_prefix, 0) != 0) return;
        if (name.size() == log_prefix.size()) usual = true;
        else if (name.find_first_not_of("0123456789", log_prefix.size()) == std::string::npos)
            further.push_back(name.substr(log_prefix.size()));
    }
};

static bool foreign_sidecars(DbArea& a, const Owner& me, bool readers_only,
                             bool writers_only, std::string* err,
                             ReadLockFailure* failure = nullptr,
                             SidecarSkip skip = SidecarSkip::None, RedoLogs* redo_log = nullptr) {
    if (xbase::ramfs::is_virtual(a.filename())) return false;
    fs::path db(a.filename());
    const std::string prefix = db.filename().string() + ".lock.";
    const std::string log_prefix = db.filename().string() + ".tbj";
    std::error_code ec;
    fs::directory_iterator it(db.has_parent_path() ? db.parent_path() : fs::current_path(), ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (redo_log) redo_log->look(name, log_prefix);
        if (name.rfind(prefix, 0) != 0) continue;
        const bool reader = name.size() > prefix.size() && name[prefix.size()] == 'r';
        if ((readers_only && !reader) || (writers_only && reader)) continue;
        const bool pending = name == prefix + "pending";
        // A staged row this process booked for THIS owner is its own lock: it
        // made the file and nobody else may take it while the owner lives
        // (owner_provably_dead). Reading it back proves nothing new, and with
        // thousands of staged rows those reads were most of a commit's lock
        // scan (2026-12-21 PT, lock escalation round: two full scans per
        // commit, one open per staged row each).
        if (!reader && !pending && name.size() > prefix.size()) {
            const std::string tail = name.substr(prefix.size());
            if (tail.find_first_not_of("0123456789") == std::string::npos && tail.size() < 20) {
                const auto bit = book().find(&a);
                if (bit != book().end()) {
                    const auto sit = bit->second.staged.find(std::stoull(tail));
                    if (sit != bit->second.staged.end() && sit->second == me) continue;
                }
            }
        }
        if (skip == SidecarSkip::ForFence && !reader && !pending) {
            LockMeta meta;
            if (read_lock_meta(it->path().string(), meta) &&
                (meta.kind == "writer" || meta.kind == "stage")) continue;
        }
        if (foreign_sidecar(it->path().string(), me, err, failure,
                            reader ? "reader" : pending ? "table (commit pending)" : "record",
                            skip == SidecarSkip::ForReaders)) return true;
    }
    if (ec) {
        if (err) *err = "cannot inspect lock directory";
        if (failure) *failure = ReadLockFailure::Access;
        return true;
    }
    return false;
}
static bool table_lock_allows_owner(DbArea& a, const Owner& me, std::string* err, RedoLogs* redo_log = nullptr) {
    return !foreign_sidecar(table_lock_path(a), me, err, nullptr) &&
           !foreign_sidecars(a, me, true, false, err, nullptr, SidecarSkip::None, redo_log);
}

static std::atomic<InterruptedCommitProbe>& interrupted_commit_probe() {
    static std::atomic<InterruptedCommitProbe> probe{nullptr};
    return probe;
}
void set_interrupted_commit_probe(InterruptedCommitProbe probe) { interrupted_commit_probe().store(probe); }

// `redo_log`: what a directory scan just made saw. Asked AFTER the lock
// is taken: whoever wrote the log held the lock until the log was gone.
static bool interrupted_commit_refuses(const DbArea& a, const RedoLogs& redo_log, std::string* err) {
    if (!redo_log.usual && redo_log.further.empty()) return false;
    const auto probe = interrupted_commit_probe().load();
    std::string why;
    if (!probe || !probe(a.filename(), redo_log.further, why)) return false;
    if (err) *err = why;
    return true;
}

bool interrupted_commit_waits(const DbArea& a, std::string* err) {
    if (xbase::ramfs::is_virtual(a.filename())) return false;
    const fs::path db(a.filename());
    const std::string log_prefix = db.filename().string() + ".tbj";
    RedoLogs seen;
    std::error_code ec;
    fs::directory_iterator it(db.has_parent_path() ? db.parent_path() : fs::current_path(), ec), end;
    for (; !ec && it != end; it.increment(ec)) seen.look(it->path().filename().string(), log_prefix);
    if (ec) {
        if (err) *err = "cannot inspect lock directory";
        return true;
    }
    return interrupted_commit_refuses(a, seen, err);
}
static bool table_has_foreign_record_lock(DbArea& a, const Owner& me, std::string* err, RedoLogs* redo_log = nullptr) {
    return foreign_sidecars(a, me, false, false, err, nullptr, SidecarSkip::None, redo_log);
}
bool try_lock_read(DbArea& a, const Owner& me, std::string* err, ReadLockFailure* failure) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (failure) *failure = ReadLockFailure::None;
    if (!a.isOpen()) {
        if (err) *err = "table is not open";
        if (failure) *failure = ReadLockFailure::Access;
        return false;
    }
    // A unique lease per acquisition avoids shared-close and nested-query unlocks.
    const std::string path = a.filename() + ".lock.r" +
        std::to_string(
#ifdef _WIN32
            ::GetCurrentProcessId()
#else
            ::getpid()
#endif
        ) + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" + std::to_string(++lease_sequence);
    if (!write_lock_file(path, me, err)) {
        if (failure) *failure = ReadLockFailure::Access;
        return false;
    }
    try {
        if (foreign_sidecar(table_lock_path(a), me, err, failure, "table", true) ||
            foreign_sidecars(a, me, false, true, err, failure, SidecarSkip::ForReaders)) {
            std::string ignored;
            remove_if_owned(path, me, &ignored);
            return false;
        }
        book()[&a].readers.push_back({path, me});
    } catch (...) {
        // A failed inspection must never leak a published but unowned lease.
        std::string ignored;
        try { remove_if_owned(path, me, &ignored); } catch (...) {}
        if (failure) *failure = ReadLockFailure::Access;
        if (err) *err = "cannot inspect reader lock dependencies";
        return false;
    }
    return true;
}
bool unlock_read(DbArea& a, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    auto found = book().find(&a);
    if (found == book().end()) return true;
    auto& leases = found->second.readers;
    for (std::size_t i = leases.size(); i > 0; --i) {
        if (leases[i-1].owner != me) continue;
        if (!remove_if_owned(leases[i-1].path, me, err)) return false;
        leases.erase(leases.begin() + (i-1));
        return true;
    }
    return true;
}
std::vector<LockHolder> reader_lock_holders(const DbArea& a) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    std::vector<LockHolder> result;
    if (xbase::ramfs::is_virtual(a.filename())) return result;
    fs::path db(a.filename());
    const std::string prefix = db.filename().string() + ".lock.r";
    for (const auto& e : fs::directory_iterator(db.has_parent_path() ? db.parent_path() : fs::current_path())) {
        if (e.path().filename().string().rfind(prefix, 0) != 0) continue;
        LockMeta m;
        if (read_lock_meta(e.path().string(), m)) result.push_back({m.owner,m.member,m.has_member});
        else result.push_back({});
    }
    return result;
}

// ---------------- Public API: Table ------------------------------------------

bool try_lock_table(DbArea& a, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (a.isReadOnly()) { if (err) *err = "table is read-only"; return false; }
    const std::string lp = table_lock_path(a);
    bool already_owned = false;
    if (lock_may_exist(lp)) {
        LockMeta prior;
        already_owned = read_lock_meta(lp, prior) && lock_is_mine(prior, me);
    }
    if (!create_or_validate_owned(lp, me, err)) return false;

    // Record-level writers (DQ-0161): a table lock this owner already holds as
    // its COMMIT FENCE has proved, when it was taken, that no short write lock
    // is in flight; other writers' shared intent and staged rows are allowed
    // beside it by design. The commit's own fence borrow (cli::fence) must not
    // be refused by them.
    bool under_own_fence = false;
    if (already_owned) {
        LockMeta prior;
        under_own_fence = read_lock_meta(lp, prior) && prior.kind == "fence";
    }
    std::string record_error;
    RedoLogs redo_log;
    if ((under_own_fence
            ? foreign_sidecars(a, me, false, true, &record_error, nullptr, SidecarSkip::ForFence)
            : table_has_foreign_record_lock(a, me, &record_error, &redo_log)) ||
        (!already_owned && interrupted_commit_refuses(a, redo_log, &record_error))) {
        if (!already_owned) {
            std::string ignored;
            (void)remove_if_owned(lp, me, &ignored);
        }
        if (err) *err = record_error;
        return false;
    }

    book()[&a].table = true;
    return true;
}

bool unlock_table(DbArea& a, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    // WM-6: a pending mark never outlives its owner's table lock, and it goes
    // FIRST, so no reader can find it without the table lock beside it.
    {
        std::string ignored;
        (void)remove_if_owned(table_pending_path(a), me, &ignored);
    }
    const std::string lp = table_lock_path(a);
    if (me == current_owner()) {
        bool needed = false;
        for (auto& [area, held] : book()) {
            if (area == &a || !held.table_waits || area->filename() != a.filename()) continue;
            held.table_drop_after = needed = true;
        }
        if (needed) {
            const auto mine = book().find(&a);
            if (mine != book().end()) mine->second.table = false;
            return true;   // stays until the other area's changes are gone
        }
    }
    const bool ok = remove_if_owned(lp, me, err);
    if (ok) {
        // One file for every work area of this program on this table.
        for (auto& [area, held] : book())
            if (held.table && area->filename() == a.filename()) held.table = false;
    }
    return ok;
}

void table_lock_waits(DbArea& a, bool waits) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    const auto it = book().find(&a);
    if (it == book().end() && !waits) return;
    LockBook& held = it == book().end() ? book()[&a] : it->second;
    const bool drop = !waits && held.table_drop_after;
    held.table_waits = waits;
    held.table_drop_after = false;
    if (drop) {
        std::string ignored;
        (void)unlock_table(a, current_owner(), &ignored);
    }
}

void forget_table_borrow(DbArea& a) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    const auto it = book().find(&a);
    if (it != book().end()) it->second.table = false;
}

bool holds_table_lock(const DbArea& a) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    const auto it = book().find(&a);
    return it != book().end() && it->second.table;
}

// ---------------- Public API: the write-intent ladder (WM-6) ------------------
//
// SQLite's RESERVED / PENDING / EXCLUSIVE ladder without its waiting (OW4
// option A, X64BASE_ODBC_WRITE_MODE_SCOPING_V1 s5.2). Two sides, the same
// publish-then-check handshake as the table fence and the record lock:
//
//   reader  -- publish its lease, then look for a foreign pending sidecar
//              (try_lock_read, via the writer sidecars it already scans);
//   writer  -- publish the pending sidecar, then look for foreign leases.
//
// A reader that published before the writer looked is found and the commit is
// refused; one that published after finds the pending sidecar and is refused.
// Both may be refused, never both admitted.

bool try_lock_table_intent(DbArea& a, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (a.isReadOnly()) { if (err) *err = "table is read-only"; return false; }
    const std::string lp = table_lock_path(a);
    bool already_owned = false;
    if (lock_may_exist(lp)) {
        LockMeta prior;
        already_owned = read_lock_meta(lp, prior) && lock_is_mine(prior, me);
    }
    // An own lock of either kind is re-entrant and keeps its kind: a table the
    // owner fenced with a plain table lock stays fenced from readers too.
    if (!create_or_validate_owned(lp, me, err, nullptr, "intent")) return false;

    // Writers only: a reader's lease does not stop an intent lock.
    std::string record_error;
    if (foreign_sidecars(a, me, false, true, &record_error)) {
        if (!already_owned) {
            std::string ignored;
            (void)remove_if_owned(lp, me, &ignored);
        }
        if (err) *err = record_error;
        return false;
    }

    book()[&a].table = true;
    return true;
}

bool try_mark_commit_pending(DbArea& a, const Owner& me, std::string* err,
                             ReadLockFailure* failure) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (failure) *failure = ReadLockFailure::None;
    if (xbase::ramfs::is_virtual(a.filename())) return true;   // RAM table: no readers
    LockMeta table;
    const bool readable = read_lock_meta(table_lock_path(a), table);
    if (!readable || !lock_is_mine(table, me)) {
        // Another live owner holds the table: contention, as the commit
        // fence would have reported it. No lock, or one that cannot be read:
        // the caller's lock is gone, which is not a retryable conflict.
        const bool foreign = readable && !owner_provably_dead(table);
        if (err) *err = foreign ? "table locked" : "the table lock is not held";
        if (failure) *failure = foreign ? ReadLockFailure::Conflict : ReadLockFailure::Access;
        return false;
    }
    const std::string pp = table_pending_path(a);
    PathLockFailure pf = PathLockFailure::None;
    if (!create_or_validate_owned(pp, me, err, &pf)) {
        if (failure) *failure = pf == PathLockFailure::Contended ? ReadLockFailure::Conflict
                                                                 : ReadLockFailure::Access;
        return false;
    }
    std::string reader_error;
    ReadLockFailure rf = ReadLockFailure::None;
    if (foreign_sidecars(a, me, true, false, &reader_error, &rf)) {
        std::string ignored;
        (void)remove_if_owned(pp, me, &ignored);
        if (err) *err = rf == ReadLockFailure::Conflict ? std::string("a reader holds the table")
                                                        : reader_error;
        if (failure) *failure = rf == ReadLockFailure::None ? ReadLockFailure::Access : rf;
        return false;
    }
    return true;
}

bool clear_commit_pending(DbArea& a, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    return remove_if_owned(table_pending_path(a), me, err);
}

// ---------------- Public API: record-level writers (2026-12-19 PT) ------------
//
// Owner ruling 2026-12-19 PT, "record level locks": several transactions may
// write one table at once, each holding only the rows it staged. Same
// publish-then-check handshake as every other lock here:
//
//   writer side -- publish "<table>.lock.w<hash>", then look at the table lock;
//   fence side  -- FLOCK / exclusive intent publish the table lock, then scan
//                  the sidecars, where the writer's sidecar is a foreign one.
//
// So a writer and a FLOCK may both be refused, never both admitted.

static bool foreign_table_lock_refuses_writer(DbArea& a, const Owner& me, std::string* err) {
    const std::string lp = table_lock_path(a);
    LockMeta meta;
    // A table lock released between the look and the read is no lock: look
    // again, as foreign_sidecar() does (PR 1357).
    switch (look_for_lock(lp, meta, true)) {
    case LockLook::Absent: return false;
    case LockLook::Unreadable: if (err) *err = "table locked (owner unreadable)"; return true;
    case LockLook::Read: break;
    }
    if (lock_is_mine(meta, me)) return false;
    if (owner_provably_dead(meta)) {
        if (force_remove(lp, err)) return false;
        return true;
    }
    // Another writer's commit fence is a few milliseconds of apply. Opening a
    // transaction beside it is safe: nothing is written until this writer
    // takes the fence itself.
    if (meta.kind == "fence") return false;
    if (err) *err = "table locked" + held_elsewhere_note(meta);
    return true;
}

bool try_lock_table_writer(DbArea& a, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (a.isReadOnly()) { if (err) *err = "table is read-only"; return false; }
    if (xbase::ramfs::is_virtual(a.filename())) return true;
    if (foreign_table_lock_refuses_writer(a, me, err)) return false;
    const std::string wp = table_writer_path(a, me);
    bool already_owned = false;
    {
        std::error_code ec;
        if (fs::exists(wp, ec)) {
            LockMeta prior;
            already_owned = read_lock_meta(wp, prior) && lock_is_mine(prior, me);
        }
    }
    if (!create_or_validate_owned(wp, me, err, nullptr, "writer")) return false;
    // The second look closes the FLOCK race (see above).
    if (foreign_table_lock_refuses_writer(a, me, err)) {
        if (!already_owned) { std::string ignored; (void)remove_if_owned(wp, me, &ignored); }
        return false;
    }
    if (!already_owned) book()[&a].writers.push_back({wp, me});
    return true;
}

bool unlock_table_writer(DbArea& a, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (xbase::ramfs::is_virtual(a.filename())) return true;
    const std::string wp = table_writer_path(a, me);
    const bool ok = remove_if_owned(wp, me, err);
    if (ok) {
        auto it = book().find(&a);
        if (it != book().end()) {
            auto& w = it->second.writers;
            for (std::size_t i = w.size(); i > 0; --i)
                if (w[i-1].path == wp) w.erase(w.begin() + (i-1));
        }
    }
    return ok;
}

bool holds_table_writer(const DbArea& a, const Owner& me) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (xbase::ramfs::is_virtual(a.filename())) return false;
    LockMeta meta;
    return read_lock_meta(table_writer_path(a, me), meta) && lock_is_mine(meta, me);
}

static bool refusal_is_busy(const std::string& why);

StageLockResult try_lock_record_staged(DbArea& a, std::uint64_t recno, const Owner& me,
                                       std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (a.isReadOnly()) { if (err) *err = "table is read-only"; return StageLockResult::Refused; }
    if (recno == 0) { if (err) *err = "bad recno"; return StageLockResult::Refused; }
    if (xbase::ramfs::is_virtual(a.filename())) return StageLockResult::Locked;

    auto table_state = [&](std::string* why) -> StageLockResult {
        const std::string lp = table_lock_path(a);
        LockMeta meta;
        // A table lock released between the look and the read is no lock: look
        // again, as foreign_sidecar() does (PR 1357).
        switch (look_for_lock(lp, meta, false)) {
        case LockLook::Absent: return StageLockResult::Locked;
        case LockLook::Unreadable: if (why) *why = "table locked (owner unreadable)"; return StageLockResult::Refused;
        case LockLook::Read: break;
        }
        if (lock_is_mine(meta, me) || owner_provably_dead(meta)) return StageLockResult::Locked;
        if (why) *why = (meta.kind == "fence" ? "another transaction is committing" : "table locked")
                        + held_elsewhere_note(meta);
        return meta.kind == "fence" ? StageLockResult::Busy : StageLockResult::Refused;
    };

    StageLockResult t = table_state(err);
    if (t != StageLockResult::Locked) return t;

    const std::string rp = record_lock_path(a, recno);
    bool already_owned = false;
    {
        std::error_code ec;
        if (fs::exists(rp, ec)) {
            LockMeta prior;
            already_owned = read_lock_meta(rp, prior) && lock_is_mine(prior, me);
        }
    }
    PathLockFailure pf = PathLockFailure::None;
    if (!create_or_validate_owned(rp, me, err, &pf, "stage")) {
        return StageLockResult::Refused;
    }
    t = table_state(err);
    if (t == StageLockResult::Locked && !already_owned) {
        // A directory scan, which also finds a further writer's log (.tbj2 ...)
        // left since the first row. It reads this area's own lock files too, so
        // past the usual escalation limit (SET LOCKESCALATE raised or off) only
        // the usual log is looked for, and COMMIT's own scan finds the others.
        const bool scan = book()[&a].staged.size() < kDefaultRowLockEscalation;
        std::error_code ec;
        std::string why;
        if (scan ? interrupted_commit_waits(a, &why)
                 : interrupted_commit_refuses(a, {fs::exists(a.filename() + ".tbj", ec) || ec, {}}, &why)) {
            if (err) *err = why;
            t = refusal_is_busy(why) ? StageLockResult::Busy : StageLockResult::Refused;
        }
    }
    if (t != StageLockResult::Locked) {
        if (!already_owned) { std::string ignored; (void)remove_if_owned(rp, me, &ignored); }
        return t;
    }
    book()[&a].staged[recno] = me;
    return StageLockResult::Locked;
}

bool holds_record_staged(const DbArea& a, std::uint64_t recno, const Owner& me) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    auto it = book().find(&a);
    if (it == book().end()) return false;
    auto f = it->second.staged.find(recno);
    return f != it->second.staged.end() && f->second == me;
}

bool unlock_record_staged(DbArea& a, std::uint64_t recno, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (recno == 0) { if (err) *err = "bad recno"; return false; }
    if (xbase::ramfs::is_virtual(a.filename())) return true;
    // One file serves both: a record the user also took with LOCK stays locked.
    auto it = book().find(&a);
    if (it != book().end() && it->second.recs.count(recno) && it->second.staged.count(recno)) {
        it->second.staged.erase(recno);
        return true;
    }
    const bool ok = record_needed_elsewhere(a, recno, me) ||
                    remove_if_owned(record_lock_path(a, recno), me, err);
    if (ok && it != book().end()) it->second.staged.erase(recno);
    return ok;
}

bool wait_lock_record_staged(DbArea& a, std::uint64_t recno, const Owner& me, std::string* err) {
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(write_wait_ms());
    for (int step = 5;; step = std::min(step * 2, 50)) {
        std::string why;
        const StageLockResult r = try_lock_record_staged(a, recno, me, &why);
        if (r == StageLockResult::Locked) return true;
        const auto now = std::chrono::steady_clock::now();
        if ((r != StageLockResult::Busy && !refusal_is_busy(why)) || now >= deadline) {
            if (err) *err = why;
            return false;
        }
        std::this_thread::sleep_for(std::min<std::chrono::steady_clock::duration>(
            std::chrono::milliseconds(step), deadline - now));
    }
}

std::size_t release_staged_records(DbArea& a, const Owner& me) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    auto it = book().find(&a);
    if (it == book().end()) return 0;
    std::vector<std::uint64_t> mine;
    for (const auto& [rn, owner] : it->second.staged) if (owner == me) mine.push_back(rn);
    std::size_t n = 0;
    for (const auto rn : mine) {
        std::string ignored;
        if (unlock_record_staged(a, rn, me, &ignored)) ++n;
    }
    return n;
}

bool try_lock_table_commit_fence(DbArea& a, const Owner& me, std::string* err,
                                 FenceFailure* failure) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (failure) *failure = FenceFailure::None;
    if (a.isReadOnly()) { if (err) *err = "table is read-only"; if (failure) *failure = FenceFailure::Access; return false; }
    if (xbase::ramfs::is_virtual(a.filename())) return true;
    const std::string lp = table_lock_path(a);
    bool already_owned = false;
    {
        std::error_code ec;
        if (fs::exists(lp, ec)) {
            LockMeta prior;
            already_owned = read_lock_meta(lp, prior) && lock_is_mine(prior, me);
        }
    }
    PathLockFailure pf = PathLockFailure::None;
    if (!create_or_validate_owned(lp, me, err, &pf, "fence")) {
        if (failure) *failure = pf == PathLockFailure::Io ? FenceFailure::Access : FenceFailure::Busy;
        return false;
    }
    std::string why;
    ReadLockFailure rf = ReadLockFailure::None;
    if (foreign_sidecars(a, me, false, true, &why, &rf, SidecarSkip::ForFence)) {
        if (!already_owned) { std::string ignored; (void)remove_if_owned(lp, me, &ignored); }
        if (err) *err = why;
        if (failure) *failure = rf == ReadLockFailure::Access ? FenceFailure::Access : FenceFailure::Busy;
        return false;
    }
    book()[&a].table = true;
    return true;
}

bool is_table_locked(const DbArea& a, std::string* owner_out) {
    const std::string lp = table_lock_path(a);
    if (!lock_may_exist(lp)) {
        if (owner_out) owner_out->clear();
        return false;
    }

    if (owner_out) {
        (void)read_owner_from_file(lp, *owner_out);
    }

    return true;
}

// Back-compat shims

bool try_lock_table(DbArea& a, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    return try_lock_table(a, current_owner(), err);
}

void unlock_table(DbArea& a) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    std::string ignored;
    (void)unlock_table(a, current_owner(), &ignored);
}

bool is_table_locked(const DbArea& a) {
    return lock_may_exist(table_lock_path(a));
}

// ---------------- Public API: Record -----------------------------------------

bool try_lock_record(DbArea& a, std::uint64_t recno, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (a.isReadOnly()) { if (err) *err = "table is read-only"; return false; }
    if (recno == 0) {
        if (err) *err = "bad recno";
        return false;
    }

    if (!table_lock_allows_owner(a, me, err)) return false;

    const std::string rp = record_lock_path(a, recno);
    bool already_owned = false;
    if (lock_may_exist(rp)) {
        LockMeta prior;
        already_owned = read_lock_meta(rp, prior) && lock_is_mine(prior, me);
    }
    if (!create_or_validate_owned(rp, me, err)) return false;

    // Close the table-lock/record-lock publication race. A foreign table fence
    // that appeared after our first check wins; a newly created record lock is
    // rolled back before this function can authorize a write.
    std::string table_error;
    RedoLogs redo_log;
    if (!table_lock_allows_owner(a, me, &table_error, &redo_log) ||
        (!already_owned && interrupted_commit_refuses(a, redo_log, &table_error))) {
        if (!already_owned) {
            std::string ignored;
            (void)remove_if_owned(rp, me, &ignored);
        }
        if (err) *err = table_error;
        return false;
    }

    book()[&a].recs.insert(recno);
    return true;
}

bool unlock_record(DbArea& a, std::uint64_t recno, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (recno == 0) {
        if (err) *err = "bad recno";
        return false;
    }

    // The other half of unlock_record_staged: a waiting change still needs it,
    // here or in another work area of this program on the same table.
    if (holds_record_staged(a, recno, me) || record_needed_elsewhere(a, recno, me)) {
        book()[&a].recs.erase(recno);
        return true;
    }

    const std::string rp = record_lock_path(a, recno);
    const bool ok = remove_if_owned(rp, me, err);
    if (ok) book()[&a].recs.erase(recno);
    return ok;
}

bool holds_record_lock(const DbArea& a, std::uint64_t recno) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    const auto it = book().find(&a);
    return it != book().end() && it->second.recs.count(recno) != 0;
}

// -------- who holds it (AIF-144 stage 1) -------------------------------------
static bool holder_from_file(const std::string& path, LockHolder* out) {
    LockMeta meta;
    if (!read_lock_meta(path, meta)) return false;
    if (out) {
        out->owner_id   = meta.owner;
        out->member     = meta.member;
        out->has_member = meta.has_member;
    }
    return true;
}

bool is_record_locked(const DbArea& a, std::uint64_t recno, std::string* owner_out) {
    if (recno == 0) {
        if (owner_out) owner_out->clear();
        return false;
    }

    const std::string rp = record_lock_path(a, recno);
    if (!lock_may_exist(rp)) {
        if (owner_out) owner_out->clear();
        return false;
    }

    if (owner_out) {
        (void)read_owner_from_file(rp, *owner_out);
    }

    return true;
}

// AIF-144 stage 1. These mirror the two predicates above exactly -- same
// existence guard, same recno==0 rejection -- and differ only in reading the
// member alongside the owner id. Deliberately NOT folded into the existing
// signatures: `is_*_locked(..., std::string*)` has callers throughout the
// tree, and widening a predicate everyone already uses to answer a question
// only one caller asks is how a small addition becomes a sweep.
bool table_lock_holder(const DbArea& a, LockHolder* out) {
    if (out) *out = LockHolder{};
    const std::string lp = table_lock_path(a);
    if (!lock_may_exist(lp)) return false;
    (void)holder_from_file(lp, out);
    if (out) {
        LockMeta meta;
        out->intent = read_lock_meta(lp, meta) &&
                      (meta.kind == "intent" || meta.kind == "fence");
        out->pending = lock_may_exist(table_pending_path(a));
    }
    return true;
}

bool record_lock_holder(const DbArea& a, std::uint64_t recno, LockHolder* out) {
    if (out) *out = LockHolder{};
    if (recno == 0) return false;
    const std::string rp = record_lock_path(a, recno);
    if (!lock_may_exist(rp)) return false;
    (void)holder_from_file(rp, out);
    return true;
}

// AIF-178 M1. Path sidecar locks: the table lock's rules, applied to a path
// the caller names. See the header for why the journal needs one.
bool try_lock_path(const std::string& lock_path, const Owner& me, std::string* err,
                   PathLockFailure* failure) {
    if (failure) *failure = PathLockFailure::None;
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (lock_path.empty()) {
        if (failure) *failure = PathLockFailure::Io;
        if (err) *err = "empty lock path";
        return false;
    }
    return create_or_validate_owned(lock_path, me, err, failure);
}

bool unlock_path(const std::string& lock_path, const Owner& me, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (lock_path.empty()) return true;
    return remove_if_owned(lock_path, me, err);
}

bool set_path_lock_member(const std::string& lock_path, const Owner& me, const std::string& member) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    LockMeta meta;
    if (lock_path.empty() || member.empty() || !read_lock_meta(lock_path, meta) || !lock_is_mine(meta, me)) return false;
    {
        std::ofstream out(lock_path, std::ios::binary | std::ios::app);
        out << "\nmember=" << member << "\n";
        out.close();
        if (!out) return false;
    }
    return read_lock_meta(lock_path, meta) && lock_is_mine(meta, me) && meta.member == member;
}

// WM-12: the stale rule for callers outside this file (INIT's sweep).
bool sidecar_owner_provably_dead(const std::string& lock_path) {
    LockMeta meta;
    return read_lock_meta(lock_path, meta) && owner_provably_dead(meta);
}

bool sidecar_from_this_process(const std::string& lock_path) {
    LockMeta meta;
    if (!read_lock_meta(lock_path, meta) || !meta.pid_valid || !written_here(meta)) return false;
#ifdef _WIN32
    const unsigned long pid = static_cast<unsigned long>(::GetCurrentProcessId());
#else
    const unsigned long pid = static_cast<unsigned long>(::getpid());
#endif
    // Our number in another container, or in an earlier process, is not us.
    const std::string space = own_pid_space();
    return meta.pid == pid && (meta.pidspace.empty() || meta.pidspace == space) &&
           !start_tokens_differ(meta.pstart, own_start_token(pid, space));
}

bool path_lock_holder(const std::string& lock_path, LockHolder* out) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (out) *out = LockHolder{};
    if (lock_path.empty() || !lock_may_exist(lock_path)) return false;
    (void)holder_from_file(lock_path, out);
    return true;
}

// Back-compat shims

bool try_lock_record(DbArea& a, std::uint64_t recno, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    return try_lock_record(a, recno, current_owner(), err);
}

void unlock_record(DbArea& a, std::uint64_t recno) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    std::string ignored;
    (void)unlock_record(a, recno, current_owner(), &ignored);
}

bool is_record_locked(const DbArea& a, std::uint64_t recno) {
    return lock_may_exist(record_lock_path(a, recno));
}

// ---------------- Admin -------------------------------------------------------

bool force_unlock_table(DbArea& a, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    {
        std::string ignored;
        (void)force_remove(table_pending_path(a), &ignored);   // WM-6
    }
    const std::string lp = table_lock_path(a);
    const bool ok = force_remove(lp, err);
    if (ok) book()[&a].table = false;
    return ok;
}

bool force_unlock_record(DbArea& a, std::uint64_t recno, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (recno == 0) {
        if (err) *err = "bad recno";
        return false;
    }

    const std::string rp = record_lock_path(a, recno);
    const bool ok = force_remove(rp, err);
    if (ok) book()[&a].recs.erase(recno);
    return ok;
}

// ---------------- Cleanup -----------------------------------------------------

UserLockRelease release_user_locks(DbArea& a, bool keep_table) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    const Owner& me = current_owner();
    UserLockRelease out;
    auto it = book().find(&a);
    if (it == book().end()) return out;

    // A snapshot: unlock_record() erases from the very set it would walk
    // (the AIF-113 lesson recorded in release_held below).
    const std::unordered_set<std::uint64_t> held = it->second.recs;
    for (const auto r : held) {
        std::string ignored;
        const bool needed = holds_record_staged(a, r, me);
        if (unlock_record(a, r, me, &ignored)) ++(needed ? out.kept_records : out.records);
    }

    it = book().find(&a);
    if (it != book().end() && it->second.table && !keep_table) {
        LockHolder h;
        if (table_lock_holder(a, &h) && h.intent) {
            out.kept_intent = true;
        } else {
            std::string ignored;
            if (unlock_table(a, me, &ignored)) out.table = !(table_lock_holder(a, &h) && h.owner_id == me.id);
        }
    }
    return out;
}

void release_held(DbArea& a) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    const Owner& me = current_owner();
    auto it = book().find(&a);
    if (it == book().end()) return;

    const auto readers = it->second.readers;
    for (const auto& lease : readers) {
        std::string ignored;
        (void)remove_if_owned(lease.path, lease.owner, &ignored);
    }
    it->second.readers.clear();

    // AIF-113: ITERATE A SNAPSHOT. unlock_record() below does
    // `book()[&a].recs.erase(recno)` -- it erases from the very set this loop
    // walks. Range-for over a container an inner call mutates is undefined
    // behaviour, and it was latent here for as long as this function had no
    // callers: the defect could not fire because nothing ever entered the
    // loop. Wiring release_held into DbArea::close() is what makes it
    // reachable, so the snapshot lands in the same change as the wiring.
    //
    // A DEAD FUNCTION IS NOT A TESTED FUNCTION. This lane's charter asks
    // whether release_held should gain a call site or be deleted with a
    // reason; it did not ask whether the body was correct, because nothing
    // had exercised it.
    const std::unordered_set<std::uint64_t> held = it->second.recs;
    for (const auto r : held) {
        std::string ignored;
        (void)unlock_record(a, r, me, &ignored);
    }
    it->second.recs.clear();

    // Record-level writers: by the owner recorded with each, because a
    // connection's transaction owns them, not the process.
    const auto staged = it->second.staged;
    for (const auto& [rn, owner] : staged) {
        std::string ignored;
        if (!record_needed_elsewhere(a, rn, owner))
            (void)remove_if_owned(record_lock_path(a, rn), owner, &ignored);
    }
    it->second.staged.clear();
    const auto writers = it->second.writers;
    for (const auto& w : writers) {
        std::string ignored;
        (void)remove_if_owned(w.path, w.owner, &ignored);
    }
    it->second.writers.clear();

    // Closing one work area leaves the table lock to another one that holds it
    // too, by its own LOCK TABLE or its waiting changes (2026-12-31 PT).
    bool held_elsewhere = false;
    for (const auto& [area, other] : book())
        if (area != &a && other.table && area->filename() == a.filename()) held_elsewhere = true;
    if ((it->second.table || it->second.table_drop_after) && !held_elsewhere) {
        std::string ignored;
        (void)unlock_table(a, me, &ignored);
    }
    it->second.table = false;

    // AIF-113: DROP THE ROW, do not merely empty it. book() is a
    // process-global keyed on `const DbArea*` and NOTHING in this translation
    // unit ever erased from it, so every area this process locked left a
    // permanent entry and a long session that opens and closes many areas grew
    // the map without bound.
    //
    // Size is the lesser half. This function now runs immediately before an
    // area is destroyed, and a destroyed DbArea's ADDRESS can be reused by the
    // next one. A surviving row would hand the new area the old one's
    // bookkeeping. Empty is not the same as absent: a lock taken on a reused
    // address must start from no entry, which is what erase gives it.
    book().erase(it);
}

// ---------------- One record write (DQ-0075) ---------------------------------

static bool path_lock_is_mine(const std::string& path, const Owner& me,
                              bool refuse_intent = false) {
    LockMeta meta;
    if (!read_lock_meta(path, meta) || !lock_is_mine(meta, me)) return false;
    // A write-intent lock admits readers (WM-6), so it does not fence a
    // direct write from them the way a plain table lock does: such a write
    // takes its own record lock, which checks the reader leases.
    return !(refuse_intent && (meta.kind == "intent" || meta.kind == "fence"));
}

// ---------------- The write wait (ruling C-k) -----------------------------------

static std::uint32_t initial_write_wait_ms() {
    const char* v = std::getenv("DOTTALK_REPROCESS_MS");
    if (!v || !*v) return 1000;
    std::uint64_t n = 0;
    for (const char* p = v; *p; ++p) {
        if (*p < '0' || *p > '9') return 1000;
        n = n * 10 + static_cast<std::uint64_t>(*p - '0');
        if (n > 600000) return 1000;
    }
    return static_cast<std::uint32_t>(n);
}
static std::atomic<std::uint32_t>& write_wait_store() {
    static std::atomic<std::uint32_t> ms{initial_write_wait_ms()};
    return ms;
}
void set_write_wait_ms(std::uint32_t ms) { write_wait_store().store(ms); }
std::uint32_t write_wait_ms() { return write_wait_store().load(); }

// ---------------- Row-lock escalation (record locks R5) -------------------------

namespace {
constexpr std::uint64_t kEscalationUnset = ~std::uint64_t{0};
std::atomic<std::uint64_t>& escalation_store() {
    static std::atomic<std::uint64_t> v{kEscalationUnset};
    return v;
}
}  // namespace

void set_row_lock_escalation(std::size_t rows) {
    escalation_store().store(std::min<std::uint64_t>(rows, kMaxRowLockEscalation));
}
void clear_row_lock_escalation() { escalation_store().store(kEscalationUnset); }
bool row_lock_escalation_is_set() { return escalation_store().load() != kEscalationUnset; }

std::size_t row_lock_escalation() {
    const std::uint64_t set = escalation_store().load();
    if (set != kEscalationUnset) return static_cast<std::size_t>(set);
    // From the LIVE environment: on Windows through GetEnvironmentVariableA,
    // because the CRT's getenv copy does not see a change the host process
    // made after the CRT started (same as DOTTALK_ROW_WRITE_LOCKS).
    std::string v;
#ifdef _WIN32
    char buf[24] = {};
    const unsigned long n = ::GetEnvironmentVariableA("DOTTALK_ROW_LOCK_ESCALATE", buf, sizeof buf);
    if (n > 0 && n < sizeof buf) v.assign(buf, n);
#else
    if (const char* e = std::getenv("DOTTALK_ROW_LOCK_ESCALATE")) v = e;
#endif
    for (auto& c : v) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (v.empty()) return kDefaultRowLockEscalation;
    if (v == "0" || v == "OFF" || v == "NO" || v == "FALSE") return 0;
    if (v.find_first_not_of("0123456789") != std::string::npos || v.size() > 9)
        return kDefaultRowLockEscalation;
    return static_cast<std::size_t>(std::min<std::uint64_t>(std::stoull(v), kMaxRowLockEscalation));
}

// BUSY, NOT BROKEN. Only a refusal that names another owner's lock is worth
// waiting out; an inspection or I/O failure, a read-only table or a bad recno
// will say the same thing in a second, so they refuse at once.
static bool refusal_is_busy(const std::string& why) {
    if (why.find("cannot") != std::string::npos ||
        why.find("stale") != std::string::npos ||
        why.find("read-only") != std::string::npos ||
        why.find("bad recno") != std::string::npos) return false;
    return why.find("locked") != std::string::npos ||
           why.find("lock exists") != std::string::npos;
}

bool RecordWriteLock::acquire(DbArea& a, std::uint64_t recno, std::string* err) {
    const auto start = std::chrono::steady_clock::now();
    int attempt = 0;
    for (;;) {
        std::string why;
        {
            std::lock_guard<std::recursive_mutex> guard(lock_mutex);
            release();
            const Owner& me = current_owner();
            if (!xbase::ramfs::is_virtual(a.filename()) && !a.isReadOnly() && recno != 0) {
                auto it = book().find(&a);
                if (it != book().end()) {
                    if (it->second.table && path_lock_is_mine(table_lock_path(a), me, true)) {
                        area_ = &a; recno_ = recno; mode_ = Mode::UnderTableLock;
                        return true;
                    }
                    if (it->second.recs.count(recno) &&
                        path_lock_is_mine(record_lock_path(a, recno), me)) {
                        area_ = &a; recno_ = recno; mode_ = Mode::AlreadyHeld;
                        return true;
                    }
                }
            }
            if (try_lock_record(a, recno, me, &why)) {
                area_ = &a; recno_ = recno; mode_ = Mode::Acquired;
                return true;
            }
        }
        // THE WAIT (C-k), OUTSIDE lock_mutex so this process's other threads
        // keep locking while this one sleeps. 5 ms, doubling to 50 ms.
        const std::uint32_t limit = write_wait_ms();
        const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (limit == 0 || !refusal_is_busy(why) ||
            waited >= static_cast<long long>(limit)) {
            if (err) *err = why;
            return false;
        }
        const long long step = std::min<long long>(5LL << std::min(attempt, 4), 50);
        const long long left = static_cast<long long>(limit) - waited;
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(step, left)));
        ++attempt;
    }
}

void RecordWriteLock::release() {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (mode_ == Mode::Acquired && area_) {
        std::string ignored;
        (void)unlock_record(*area_, recno_, current_owner(), &ignored);
    }
    area_ = nullptr; recno_ = 0; mode_ = Mode::None;
}

RecordWriteLock::~RecordWriteLock() {
    try { release(); } catch (...) {}
}

// ---------------- Exclusive hold (MW3) ---------------------------------------

bool ExclusiveTableHold::acquire(DbArea& a, std::string* err) {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (held_) return true;
    if (xbase::ramfs::is_virtual(a.filename())) return true;   // no sidecars on RAM tables
    const Owner& me = current_owner();
    const std::string lp = table_lock_path(a);
    bool prior_mine = false;
    if (lock_may_exist(lp)) {
        LockMeta prior;
        prior_mine = read_lock_meta(lp, prior) && lock_is_mine(prior, me);
    }
    if (!try_lock_table(a, me, err)) return false;
    // Detach from the area: close() must not release it mid-operation.
    auto it = book().find(&a);
    if (it != book().end()) it->second.table = false;
    area_     = &a;
    path_     = lp;
    owner_    = me;
    held_     = true;
    was_held_ = prior_mine;
    return true;
}

void ExclusiveTableHold::release() {
    std::lock_guard<std::recursive_mutex> guard(lock_mutex);
    if (!held_) return;
    held_ = false;
    if (was_held_) {
        // The caller's own FLOCK: give it back to the (reopened) area so its
        // UNLOCK and close() still find it.
        if (area_ && area_->isOpen() && area_->filename() + ".lock" == path_)
            book()[area_].table = true;
        return;
    }
    std::string ignored;
    (void)remove_if_owned(path_ + ".pending", owner_, &ignored);
    (void)remove_if_owned(path_, owner_, &ignored);
}

ExclusiveTableHold::~ExclusiveTableHold() {
    try { release(); } catch (...) {}
}

} // namespace xbase::locks
