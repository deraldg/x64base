// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: AIF-074
// owner: member.derald
// status: experimental

// SQLSEL's two-table read transaction depends on the cooperative xbase lock
// protocol, not on a private mutex. This fixture drives real DbArea instances,
// real lock sidecars, and (G6) two separately scheduled processes released by
// one start gate. The race arm proves atomic publication: exactly one process
// acquires the same table sidecar and the published owner is never overwritten.
//
// WM-6 (AIF-177, OW4 option A): the write-intent ladder.
//   G7  one process, separate owners: an intent lock admits readers and refuses
//       writers; commit-pending is refused while a foreign reader holds a lease
//       and leaves no sidecar; once granted it refuses new readers as
//       contention; clearing it admits them again; unlock removes both files
//   G8  two processes released by one start gate, 16 rounds: a reader taking a
//       lease against a writer that holds an intent lock and marks it pending.
//       Never both: either the reader is refused or the commit is.
//
// MW3 (AIF-177, owner ruling 2026-12-15 PT):
//   G9  ExclusiveTableHold, the lock PACK/ZAP/TURBOPACK/FIELDMGR APPEND take:
//       refused by an intent, table or record lock or a reader lease; survives
//       DbArea::close(); removes only a lock it created

//
// Process numbers are used again (owner ruling 2027-01-01):
//   G14 a real child process holds the table lock. Its lock is respected as
//       written, with no start time (an older build), with a damaged one, and
//       with another host's id. With another start time its number belongs to a
//       different process, and the lock is reclaimed. The same for a record
//       lock, a path lock, and a leftover that carries this process's number.
//       A cut-off or damaged start time proves nothing. On Linux neither does a
//       number that names nobody HERE when the lock comes from another PID
//       namespace (a container), or from one that could not be read.

#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"

#include <atomic>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <sddl.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {

unsigned long process_id() {
#ifdef _WIN32
    return static_cast<unsigned long>(::GetCurrentProcessId());
#else
    return static_cast<unsigned long>(::getpid());
#endif
}

bool require(bool condition, const std::string& message) {
    if (!condition) std::cerr << "FAIL: " << message << "\n";
    return condition;
}

bool make_table(const std::filesystem::path& path, std::string& error) {
    xbase::dbf_create::FieldSpec id;
    id.name = "ID";
    id.type = 'N';
    id.len = 6;
    id.dec = 0;
    return xbase::dbf_create::create_dbf(
        path.string(), std::vector<xbase::dbf_create::FieldSpec>{id},
        xbase::dbf_create::Flavor::X64, error);
}

bool write_live_foreign_lock(const std::filesystem::path& path) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "DotTalk++ lock\n"
        << "owner=foreign:" << process_id() << ":1\n"
        << "member=member.test.foreign\n"
        << "pid=" << process_id() << "\n"
        << "ms=1\n";
    out.flush();
    return static_cast<bool>(out);
}

// Publishes atomically: write a sibling temp file, then rename it into place.
// The gates and results here are polled by EXISTENCE (wait_for_file), so a
// file that appears empty and is filled in afterwards can be read in between.
// AIF-186 R3 measured exactly that on s390x (qemu-user and a full
// qemu-system VM): a race child's result read back as '' every run, which the
// test reported as "did not produce exactly one winner". Emulation only
// widened a window that native hosts also have.
bool write_text(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::path tmp = path;
    tmp += ".tmp." + std::to_string(process_id());
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.flush();
        if (!out) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

bool wait_for_file(const std::filesystem::path& path,
                   std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::error_code ec;
    while (std::chrono::steady_clock::now() < deadline) {
        if (std::filesystem::exists(path, ec)) return true;
        ec.clear();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return std::filesystem::exists(path, ec);
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

int race_child(const std::filesystem::path& dbf,
               const std::filesystem::path& ready,
               const std::filesystem::path& go,
               const std::filesystem::path& release,
               const std::filesystem::path& result,
               const std::string& owner_id) {
    xbase::DbArea area;
    try {
        area.open(dbf.string());
    } catch (...) {
        (void)write_text(result, "ERROR open");
        return EXIT_FAILURE;
    }
    const xbase::locks::Owner owner{owner_id, "member.test.race"};
    std::string error;
    const bool reader = owner_id.rfind("reader-", 0) == 0;
    const bool record_writer = owner_id.rfind("record-", 0) == 0;
    const bool committer = owner_id.rfind("pending-", 0) == 0;
    // G8: the committer holds its intent lock BEFORE the gate, as a staging
    // transaction does; the race is the pending mark against the lease.
    if (committer && !xbase::locks::try_lock_table_intent(area, owner, &error)) {
        (void)write_text(result, "ERROR intent " + error);
        return EXIT_FAILURE;
    }
    if (!write_text(ready, "READY") ||
        !wait_for_file(go, std::chrono::seconds(10))) {
        (void)write_text(result, "ERROR gate");
        return EXIT_FAILURE;
    }
    const bool won = reader ? xbase::locks::try_lock_read(area, owner, &error)
                   : record_writer ? xbase::locks::try_lock_record(area, 1, owner, &error)
                   : committer ? xbase::locks::try_mark_commit_pending(area, owner, &error)
                   : xbase::locks::try_lock_table(area, owner, &error);
    if (!write_text(result, won ? "WIN " + owner_id : "LOSE " + error)) {
        return EXIT_FAILURE;
    }
    if (won && owner_id == "reader-dead") std::_Exit(EXIT_SUCCESS);
    if (won) {
        if (!wait_for_file(release, std::chrono::seconds(10))) return EXIT_FAILURE;
        error.clear();
        if (!(reader ? xbase::locks::unlock_read(area, owner, &error) : record_writer ? xbase::locks::unlock_record(area, 1, owner, &error) : xbase::locks::unlock_table(area, owner, &error))) return EXIT_FAILURE;
    } else if (committer) {
        if (!wait_for_file(release, std::chrono::seconds(10))) return EXIT_FAILURE;
        error.clear();
        if (!xbase::locks::unlock_table(area, owner, &error)) return EXIT_FAILURE;
    }
    area.close();
    return EXIT_SUCCESS;
}

struct ChildProcess {
#ifdef _WIN32
    PROCESS_INFORMATION info{};
#else
    pid_t pid = -1;
#endif
};

std::string quoted_arg(const std::string& arg) {
    std::string out = "\"";
    for (const char ch : arg) {
        if (ch == '\"') out += '\\';
        out += ch;
    }
    out += '\"';
    return out;
}

bool launch_race_child(const std::filesystem::path& executable,
                       const std::filesystem::path& dbf,
                       const std::filesystem::path& ready,
                       const std::filesystem::path& go,
                       const std::filesystem::path& release,
                       const std::filesystem::path& result,
                       const std::string& owner_id,
                       ChildProcess& child) {
#ifdef _WIN32
    std::string command = quoted_arg(executable.string()) + " --race-child " +
                          quoted_arg(dbf.string()) + " " + quoted_arg(ready.string()) + " " +
                          quoted_arg(go.string()) + " " + quoted_arg(release.string()) + " " +
                          quoted_arg(result.string()) + " " + quoted_arg(owner_id);
    std::vector<char> mutable_command(command.begin(), command.end());
    mutable_command.push_back('\0');
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    return ::CreateProcessA(nullptr, mutable_command.data(), nullptr, nullptr, FALSE,
                            CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child.info) != FALSE;
#else
    const pid_t pid = ::fork();
    if (pid < 0) return false;
    if (pid == 0) {
        ::execl(executable.c_str(), executable.c_str(), "--race-child",
                dbf.c_str(), ready.c_str(), go.c_str(), release.c_str(),
                result.c_str(), owner_id.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    child.pid = pid;
    return true;
#endif
}

bool wait_child(ChildProcess& child) {
#ifdef _WIN32
    const DWORD waited = ::WaitForSingleObject(child.info.hProcess, 10000);
    DWORD exit_code = 1;
    const bool ok = waited == WAIT_OBJECT_0 &&
                    ::GetExitCodeProcess(child.info.hProcess, &exit_code) != FALSE &&
                    exit_code == 0;
    ::CloseHandle(child.info.hThread);
    ::CloseHandle(child.info.hProcess);
    return ok;
#else
    int status = 0;
    return child.pid > 0 && ::waitpid(child.pid, &status, 0) == child.pid &&
           WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

bool run_atomic_publication_race(const std::filesystem::path& executable,
                                 const std::filesystem::path& dbf,
                                 const std::filesystem::path& root, int mixed = 0) {
    namespace fs = std::filesystem;
    constexpr int rounds = 16;
    bool ok = true;
    for (int round = 0; round < rounds; ++round) {
        const fs::path round_dir = root / ((mixed ? "mixed_" + std::to_string(mixed) + "_" : "race_") + std::to_string(round));
        std::error_code ec;
        fs::create_directories(round_dir, ec);
        if (!require(!ec, "could not create race round directory")) return false;

        const fs::path ready_a = round_dir / "a.ready";
        const fs::path ready_b = round_dir / "b.ready";
        const fs::path go = round_dir / "go";
        const fs::path release = round_dir / "release";
        const fs::path result_a = round_dir / "a.result";
        const fs::path result_b = round_dir / "b.result";
        const std::string owner_a = (mixed ? "reader-a-" : "race-a-") + std::to_string(round);
        const std::string owner_b = (mixed == 2 ? "record-b-" : mixed == 3 ? "pending-b-" : "race-b-") + std::to_string(round);
        ChildProcess a;
        ChildProcess b;
        if (!require(launch_race_child(executable, dbf, ready_a, go, release,
                                       result_a, owner_a, a),
                     "could not launch race child A") ||
            !require(launch_race_child(executable, dbf, ready_b, go, release,
                                       result_b, owner_b, b),
                     "could not launch race child B")) {
            (void)write_text(release, "RELEASE");
            return false;
        }
        ok &= require(wait_for_file(ready_a, std::chrono::seconds(10)) &&
                      wait_for_file(ready_b, std::chrono::seconds(10)),
                      "race children did not reach the start gate");
        ok &= require(write_text(go, "GO"), "could not release race start gate");
        ok &= require(wait_for_file(result_a, std::chrono::seconds(10)) &&
                      wait_for_file(result_b, std::chrono::seconds(10)),
                      "race children did not publish results");

        const std::string a_result = read_text(result_a);
        const std::string b_result = read_text(result_b);
        const bool a_won = a_result.rfind("WIN ", 0) == 0;
        const bool b_won = b_result.rfind("WIN ", 0) == 0;
        ok &= require(mixed ? !(a_won && b_won) : a_won != b_won,
                      "atomic table-lock race did not produce exactly one winner: A='" +
                      a_result + "' B='" + b_result + "'");

        if (!mixed) {
        xbase::DbArea observer;
        observer.open(dbf.string());
        xbase::locks::LockHolder holder;
        const std::string winner = a_won ? owner_a : owner_b;
        ok &= require(xbase::locks::table_lock_holder(observer, &holder) &&
                      holder.owner_id == winner,
                      "published table-lock owner was missing or overwritten");
        observer.close();
        }

        ok &= require(write_text(release, "RELEASE"), "could not release race winner");
        ok &= require(wait_child(a) && wait_child(b), "race child exited unsuccessfully");
        ok &= require(!fs::exists(fs::path(dbf.string() + ".lock")),
                      "race winner did not remove its table sidecar");
        ok &= require(!fs::exists(fs::path(dbf.string() + ".lock.pending")),
                      "committer did not remove its pending sidecar");
    }
    return ok;
}

// A lock file that the system gives no yes or no about: std::filesystem::exists()
// fails for it. Windows: a file marked for deletion while a handle is open.
// Elsewhere: a symbolic link to itself. end() takes it away, once: a lock made at
// the same path afterwards is not its own.
struct SilentLock {
    explicit SilentLock(const std::filesystem::path& p) : path(p) {
#ifdef _WIN32
        handle = ::CreateFileW(p.c_str(), GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        FILE_DISPOSITION_INFO gone{TRUE};
        if (handle != INVALID_HANDLE_VALUE) ::SetFileInformationByHandle(handle, FileDispositionInfo, &gone, sizeof gone);
#else
        std::error_code ec;
        std::filesystem::create_symlink(p.filename(), p, ec);
#endif
        std::error_code ec2;
        (void)std::filesystem::exists(p, ec2);
        silent = static_cast<bool>(ec2);
    }
    ~SilentLock() { end(); }
    SilentLock(const SilentLock&) = delete;
    SilentLock& operator=(const SilentLock&) = delete;
    void end() {
#ifdef _WIN32
        if (handle != INVALID_HANDLE_VALUE) ::CloseHandle(handle);
        handle = INVALID_HANDLE_VALUE;
#else
        if (ended) return;
        ended = true;
        std::error_code ec;
        std::filesystem::remove(path, ec);
#endif
    }
    std::filesystem::path path;
    bool silent = false;
#ifdef _WIN32
    HANDLE handle = INVALID_HANDLE_VALUE;
#else
    bool ended = false;
#endif
};

} // namespace

int main(int argc, char** argv) {
    if (argc == 8 && std::string(argv[1]) == "--race-child") {
        return race_child(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7]);
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path() /
                         ("dottalkpp_lock_protocol_" + std::to_string(process_id()));
    fs::remove_all(dir, ec);
    ec.clear();
    fs::create_directories(dir, ec);
    if (!require(!ec && fs::is_directory(dir), "could not create scratch directory")) {
        return EXIT_FAILURE;
    }

    const fs::path dbf = dir / "LOCKTX.dbf";
    const fs::path table_lock = fs::path(dbf.string() + ".lock");
    const fs::path record_lock = fs::path(dbf.string() + ".lock.1");
    std::string error;
    if (!require(make_table(dbf, error), "could not create table: " + error)) {
        fs::remove_all(dir, ec);
        return EXIT_FAILURE;
    }

    bool ok = true;
    {
        xbase::DbArea area;
        area.open(dbf.string());
        const auto& me = xbase::locks::current_owner();

        // G1: ordinary table fencing is represented by a readable owner file.
        error.clear();
        ok &= require(xbase::locks::try_lock_table(area, me, &error),
                      "clean table lock refused: " + error);
        xbase::locks::LockHolder holder;
        ok &= require(xbase::locks::table_lock_holder(area, &holder) &&
                      holder.owner_id == me.id,
                      "table lock did not record the current owner");
        error.clear();
        ok &= require(xbase::locks::unlock_table(area, me, &error),
                      "clean table unlock failed: " + error);

        // G2: a live foreign record writer that arrived first defeats the table
        // fence. The failed acquisition must roll back its table sidecar.
        ok &= require(write_live_foreign_lock(record_lock),
                      "could not manufacture live foreign record lock");
        error.clear();
        ok &= require(!xbase::locks::try_lock_table(area, me, &error),
                      "table fence ignored live foreign record lock");
        // WM-12: a lock written on another host names that host in the refusal.
        ok &= require(error == "record locked (held from host foreign)",
                      "unexpected foreign-record refusal: " + error);
        ok &= require(!fs::exists(table_lock),
                      "failed table fence left its sidecar behind");
        fs::remove(record_lock, ec);

        // G3: an unreadable record owner is UNKNOWN, never stale. Fail closed
        // and preserve the evidence for an operator.
        {
            std::ofstream malformed(record_lock, std::ios::binary | std::ios::trunc);
            malformed << "not a lock owner\n";
        }
        error.clear();
        ok &= require(!xbase::locks::try_lock_table(area, me, &error),
                      "table fence ignored unreadable record lock");
        ok &= require(error == "record locked (owner unreadable)",
                      "unexpected unreadable-record refusal: " + error);
        ok &= require(fs::exists(record_lock) && !fs::exists(table_lock),
                      "fail-closed path removed evidence or leaked table lock");
        fs::remove(record_lock, ec);

        // G3b: an owner that releases its lock between the two looks of a check
        // (the file is there, then it is read) leaves nothing to read. That is
        // no lock, or the next one; never an unreadable owner.
        {
            const fs::path aside = dir / "churn.tmp";   // no lock name, so no scan reads it half written
            std::atomic<bool> stop{false};
            std::thread owner([&] {
                for (int n = 0; !stop; ++n) {
                    std::error_code e2;
                    write_live_foreign_lock(aside);
                    fs::rename(aside, record_lock, e2);
                    // Mostly without pause, for the race; now and then long enough
                    // that a check meets the lock, and that it meets none.
                    if (n % 8 == 3) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    fs::remove(record_lock, e2);
                    if (n % 8 == 7) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            });
            int unreadable = 0, granted = 0, refused = 0;
            const auto start = std::chrono::steady_clock::now();
            const auto past = [&](int seconds) { return std::chrono::steady_clock::now() - start > std::chrono::seconds(seconds); };
            while (!unreadable && !past(20) && !(past(2) && granted > 0 && refused > 0)) {
                error.clear();
                if (xbase::locks::try_lock_table(area, me, &error)) {
                    ++granted;
                    std::string ignored;
                    xbase::locks::unlock_table(area, me, &ignored);
                } else if (error.find("unreadable") != std::string::npos) ++unreadable;
                else ++refused;
            }
            stop = true;
            owner.join();
            ok &= require(unreadable == 0, "G3b a released lock was reported as unreadable: " + error);
            ok &= require(granted > 0 && refused > 0, "G3b the race did not happen (" + std::to_string(granted) +
                                                     " granted, " + std::to_string(refused) + " refused)");
            fs::remove(record_lock, ec);
            fs::remove(aside, ec);
        }

        // G3c: the same race at the table lock, seen by a writer's shared intent
        // (foreign_table_lock_refuses_writer). A table lock released between the
        // look and the read is no lock: the writer is granted, never refused as
        // an unreadable owner. The race must still both grant and refuse.
        {
            const fs::path aside = dir / "churn.tmp";
            std::atomic<bool> stop{false};
            std::thread owner([&] {
                for (int n = 0; !stop; ++n) {
                    std::error_code e2;
                    write_live_foreign_lock(aside);
                    fs::rename(aside, table_lock, e2);
                    if (n % 8 == 3) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    fs::remove(table_lock, e2);
                    if (n % 8 == 7) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            });
            int unreadable = 0, granted = 0, refused = 0;
            const auto start = std::chrono::steady_clock::now();
            const auto past = [&](int seconds) { return std::chrono::steady_clock::now() - start > std::chrono::seconds(seconds); };
            while (!unreadable && !past(20) && !(past(2) && granted > 0 && refused > 0)) {
                error.clear();
                if (xbase::locks::try_lock_table_writer(area, me, &error)) {
                    ++granted;
                    std::string ignored;
                    xbase::locks::unlock_table_writer(area, me, &ignored);
                } else if (error.find("unreadable") != std::string::npos) ++unreadable;
                else ++refused;
            }
            stop = true;
            owner.join();
            ok &= require(unreadable == 0, "G3c a released table lock was reported as unreadable: " + error);
            ok &= require(granted > 0 && refused > 0, "G3c the race did not happen (" + std::to_string(granted) +
                                                     " granted, " + std::to_string(refused) + " refused)");
            fs::remove(table_lock, ec);
            fs::remove(aside, ec);
        }

        // G3d: the same race at the table lock, seen by a staged row
        // (try_lock_record_staged's table_state). A table lock released between
        // the look and the read is no lock: the row is staged, never refused as
        // an unreadable owner. The race must still both grant and refuse.
        {
            const fs::path aside = dir / "churn.tmp";
            std::atomic<bool> stop{false};
            std::thread owner([&] {
                for (int n = 0; !stop; ++n) {
                    std::error_code e2;
                    write_live_foreign_lock(aside);
                    fs::rename(aside, table_lock, e2);
                    if (n % 8 == 3) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    fs::remove(table_lock, e2);
                    if (n % 8 == 7) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            });
            int unreadable = 0, granted = 0, refused = 0;
            const auto start = std::chrono::steady_clock::now();
            const auto past = [&](int seconds) { return std::chrono::steady_clock::now() - start > std::chrono::seconds(seconds); };
            while (!unreadable && !past(20) && !(past(2) && granted > 0 && refused > 0)) {
                error.clear();
                const auto r = xbase::locks::try_lock_record_staged(area, 1, me, &error);
                if (r == xbase::locks::StageLockResult::Locked) {
                    ++granted;
                    std::string ignored;
                    xbase::locks::unlock_record_staged(area, 1, me, &ignored);
                } else if (error.find("unreadable") != std::string::npos) ++unreadable;
                else ++refused;
            }
            stop = true;
            owner.join();
            ok &= require(unreadable == 0, "G3d a released table lock was reported as unreadable: " + error);
            ok &= require(granted > 0 && refused > 0, "G3d the race did not happen (" + std::to_string(granted) +
                                                     " granted, " + std::to_string(refused) + " refused)");
            fs::remove(table_lock, ec);
            fs::remove(record_lock, ec);
            fs::remove(aside, ec);
        }

        // G3e: a lock file that gives no yes or no (Windows, while it is being
        // deleted). Nothing throws; while it stays, it counts as held and every
        // lock is refused; once it is gone, the lock is granted.
        try {
            using namespace xbase::locks;
            {
                SilentLock lock(table_lock);
                ok &= require(lock.silent, "G3e could not make a table lock that gives no answer");
                ok &= require(is_table_locked(area), "G3e a table lock that gives no answer counted as free");
                ok &= require(table_lock_holder(area, nullptr), "G3e its holder counted as nobody");
                ok &= require(!try_lock_table(area, me, &error), "G3e a table lock was granted");
                ok &= require(!try_lock_table_intent(area, me, &error), "G3e a write-intent lock was granted");
                ok &= require(!try_lock_record(area, 1, me, &error), "G3e a record lock was granted");
                ok &= require(!unlock_table(area, me, &error), "G3e somebody else's lock was released");
            }
            {
                SilentLock lock(record_lock);
                ok &= require(lock.silent, "G3e could not make a record lock that gives no answer");
                ok &= require(is_record_locked(area, 1), "G3e a record lock that gives no answer counted as free");
                ok &= require(!try_lock_record(area, 1, me, &error), "G3e a record lock was granted over another");
                ok &= require(!try_lock_table(area, me, &error), "G3e a table lock was granted over a record lock");
            }
            ok &= require(!fs::exists(table_lock) && !fs::exists(record_lock), "G3e a refused lock left a file");
            // It goes away during the wait. A slow machine can miss the 50 ms, so
            // one of 20 tries has to get in.
            bool in = false;
            for (int i = 0; i < 20 && !in; ++i) {
                SilentLock lock(table_lock);
                std::thread owner([&] { std::this_thread::sleep_for(std::chrono::milliseconds(5)); lock.end(); });
                in = try_lock_table(area, me, &error);
                owner.join();
            }
            ok &= require(in, "G3e a table lock was refused although the other was gone: " + error);
            if (in) {
                LockHolder mine;
                ok &= require(fs::exists(table_lock) && table_lock_holder(area, &mine) && mine.owner_id == me.id,
                              "G3e the granted table lock is not there, or not ours");
                ok &= require(unlock_table(area, me, &error), "G3e unlock failed: " + error);
                ok &= require(!fs::exists(table_lock), "G3e the released table lock is still there");
            }
        } catch (const std::exception& e) {
            ok &= require(false, std::string("G3e a lock file that gives no answer threw: ") + e.what());
        }

        // G4: the reverse order is protected too. A record writer cannot enter
        // beneath a live foreign table fence and must leave no record sidecar.
        ok &= require(write_live_foreign_lock(table_lock),
                      "could not manufacture live foreign table lock");
        xbase::locks::Owner writer{"writer:" + std::to_string(process_id()) + ":2",
                                   "member.test.writer"};
        error.clear();
        ok &= require(!xbase::locks::try_lock_record(area, 1, writer, &error),
                      "record writer entered beneath foreign table fence");
        ok &= require(error == "table locked (held from host foreign)",
                      "unexpected foreign-table refusal: " + error);
        ok &= require(!fs::exists(record_lock),
                      "refused record writer left its sidecar behind");
        fs::remove(table_lock, ec);

        // G5: locks held by this process are re-entrant. This is required for a
        // SQLSEL statement to borrow a caller-owned FLOCK without deadlocking.
        error.clear();
        ok &= require(xbase::locks::try_lock_record(area, 1, me, &error),
                      "own record lock refused: " + error);
        error.clear();
        ok &= require(xbase::locks::try_lock_table(area, me, &error),
                      "own record lock prevented own table fence: " + error);
        error.clear();
        ok &= require(xbase::locks::unlock_table(area, me, &error),
                      "own table unlock failed: " + error);
        error.clear();
        ok &= require(xbase::locks::unlock_record(area, 1, me, &error),
                      "own record unlock failed: " + error);

        // G9 (OI-084, 2026-12-12): an EMPTY sidecar is what a process stopped
        // between creating and writing a lock left behind. A fresh one is
        // respected (its creator may still be writing); one older than the
        // grace names no owner, is reclaimed, and the lock is taken. Both for
        // the table lock itself and for a record sidecar under a table fence.
        auto plant_empty = [&](const fs::path& path, bool aged) {
            { std::ofstream f(path, std::ios::binary | std::ios::trunc); }
            if (aged) fs::last_write_time(path, fs::file_time_type::clock::now() - std::chrono::minutes(5), ec);
        };
        plant_empty(table_lock, false);
        error.clear();
        ok &= require(!xbase::locks::try_lock_table(area, me, &error) && fs::exists(table_lock),
                      "G9 a fresh empty table lock was not respected");
        plant_empty(table_lock, true);
        error.clear();
        ok &= require(xbase::locks::try_lock_table(area, me, &error),
                      "G9 an aged empty table lock was not reclaimed: " + error);
        ok &= require(xbase::locks::table_lock_holder(area, &holder) && holder.owner_id == me.id,
                      "G9 reclaimed table lock does not name the current owner");
        error.clear();
        ok &= require(xbase::locks::unlock_table(area, me, &error), "G9 table unlock failed: " + error);
        plant_empty(record_lock, false);
        error.clear();
        ok &= require(!xbase::locks::try_lock_table(area, me, &error) &&
                      error == "record locked (owner unreadable)" && fs::exists(record_lock),
                      "G9 a fresh empty record sidecar was not respected: " + error);
        plant_empty(record_lock, true);
        error.clear();
        ok &= require(xbase::locks::try_lock_table(area, me, &error) && !fs::exists(record_lock),
                      "G9 an aged empty record sidecar was not reclaimed: " + error);
        error.clear();
        ok &= require(xbase::locks::unlock_table(area, me, &error), "G9 second table unlock failed: " + error);

        // G10 (2026-12-15, lock files no longer synced): a power cut can leave
        // a lock whose size landed and whose body did not -- on NTFS a body of
        // ZERO BYTES. That names no owner either, so it follows G9 exactly:
        // fresh respected, aged reclaimed. A body with any non-zero byte is
        // owner text and stays presumed alive (AIF-116) however old it is.
        auto plant_bytes = [&](const fs::path& path, const std::string& body, bool aged) {
            { std::ofstream f(path, std::ios::binary | std::ios::trunc); f.write(body.data(), static_cast<std::streamsize>(body.size())); }
            if (aged) fs::last_write_time(path, fs::file_time_type::clock::now() - std::chrono::minutes(5), ec);
        };
        const std::string zeros(117, '\0');
        plant_bytes(table_lock, zeros, false);
        error.clear();
        ok &= require(!xbase::locks::try_lock_table(area, me, &error) && fs::exists(table_lock),
                      "G10 a fresh zero-filled table lock was not respected");
        plant_bytes(table_lock, zeros, true);
        error.clear();
        ok &= require(xbase::locks::try_lock_table(area, me, &error),
                      "G10 an aged zero-filled table lock was not reclaimed: " + error);
        error.clear();
        ok &= require(xbase::locks::unlock_table(area, me, &error), "G10 table unlock failed: " + error);
        plant_bytes(record_lock, zeros, true);
        error.clear();
        ok &= require(xbase::locks::try_lock_table(area, me, &error) && !fs::exists(record_lock),
                      "G10 an aged zero-filled record sidecar was not reclaimed: " + error);
        error.clear();
        ok &= require(xbase::locks::unlock_table(area, me, &error), "G10 second table unlock failed: " + error);
        std::string partial = zeros;
        partial[40] = 'x';
        plant_bytes(table_lock, partial, true);
        error.clear();
        ok &= require(!xbase::locks::try_lock_table(area, me, &error) && fs::exists(table_lock),
                      "G10 an aged lock with a non-zero byte was reclaimed (AIF-116 says presumed alive)");
        fs::remove(table_lock, ec);

        // G11 (DQ-0075, owner 2026-12-17 PT): the lock one record write takes.
        using WL = xbase::locks::RecordWriteLock;
        {
            WL w;
            error.clear();
            ok &= require(w.acquire(area, 1, &error) && w.mode() == WL::Mode::Acquired &&
                          fs::exists(record_lock),
                          "G11a a plain write did not lock its record: " + error);
            w.release();
            ok &= require(!fs::exists(record_lock), "G11a a plain write left its record lock");
        }
        {
            error.clear();
            ok &= require(xbase::locks::try_lock_record(area, 1, me, &error),
                          "G11b explicit record lock refused: " + error);
            WL w;
            error.clear();
            ok &= require(w.acquire(area, 1, &error) && w.mode() == WL::Mode::AlreadyHeld,
                          "G11b a write did not reuse the caller's record lock: " + error);
            w.release();
            ok &= require(fs::exists(record_lock) && xbase::locks::is_record_locked(area, 1),
                          "G11b a write released the caller's record lock");
            error.clear();
            ok &= require(xbase::locks::unlock_record(area, 1, me, &error),
                          "G11b record unlock failed: " + error);
        }
        {
            error.clear();
            ok &= require(xbase::locks::try_lock_table(area, me, &error),
                          "G11c table lock refused: " + error);
            WL w;
            error.clear();
            ok &= require(w.acquire(area, 1, &error) && w.mode() == WL::Mode::UnderTableLock &&
                          !fs::exists(record_lock),
                          "G11c a write under the caller's table lock made a record lock file: " + error);
            w.release();
            ok &= require(fs::exists(table_lock), "G11c a write released the caller's table lock");
            // An admin force-unlock takes the table lock away: the next write
            // must not trust the bookkeeping and locks its record instead.
            fs::remove(table_lock, ec);
            WL w2;
            error.clear();
            ok &= require(w2.acquire(area, 1, &error) && w2.mode() == WL::Mode::Acquired &&
                          fs::exists(record_lock),
                          "G11c a write trusted a table lock that is gone: " + error);
            w2.release();
            ok &= require(!fs::exists(record_lock), "G11c fallback write left its record lock");
            error.clear();
            (void)xbase::locks::unlock_table(area, me, &error);
        }
        {
            error.clear();
            ok &= require(xbase::locks::try_lock_table_intent(area, me, &error),
                          "G11d intent lock refused: " + error);
            WL w;
            error.clear();
            ok &= require(w.acquire(area, 1, &error) && w.mode() == WL::Mode::Acquired &&
                          fs::exists(record_lock),
                          "G11d a write under a write-intent lock skipped its record lock: " + error);
            w.release();
            ok &= require(!fs::exists(record_lock), "G11d write left its record lock");
            error.clear();
            ok &= require(xbase::locks::unlock_table(area, me, &error),
                          "G11d intent unlock failed: " + error);
        }

        // G12 (ruling C-k, owner 2026-12-17 PT "default wait 1"): a write that
        // meets ANOTHER session's table lock waits for it, up to the write
        // wait, then refuses as before. OFF refuses at once.
        {
            using clock = std::chrono::steady_clock;
            const auto ms_since = [](clock::time_point t) {
                return std::chrono::duration_cast<std::chrono::milliseconds>(clock::now() - t).count();
            };
            const std::uint32_t saved = xbase::locks::write_wait_ms();
            ok &= require(saved == 1000 || std::getenv("DOTTALK_REPROCESS_MS") != nullptr,
                          "G12 the default write wait is not 1000 ms");

            // G12a: the foreign lock goes away after ~150 ms; the write gets in.
            ok &= require(write_live_foreign_lock(table_lock), "G12a could not plant a foreign table lock");
            xbase::locks::set_write_wait_ms(1000);
            std::thread drop([&] {
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
                // Release the way a real holder does (remove_lock_file in
                // xbase_locks.cpp): on Windows a delete fails while the waiting
                // writer has the sidecar open for its few-microsecond read, so
                // one bare remove could leave the "released" lock in place and
                // the write refused after the full wait (Grimwood 2026-12-19 PT,
                // Check-RL1). Retry until it is gone, about 500 ms at most.
                for (int attempt = 0; attempt < 500; ++attempt) {
                    std::error_code e2;
                    fs::remove(table_lock, e2);
                    if (!fs::exists(table_lock, e2)) break;
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            });
            {
                WL w;
                error.clear();
                const auto t0 = clock::now();
                const bool got = w.acquire(area, 1, &error);
                const auto took = ms_since(t0);
                ok &= require(got && w.mode() == WL::Mode::Acquired,
                              "G12a a write did not wait out a released foreign table lock: " + error);
                ok &= require(took >= 100, "G12a the write got in before the foreign lock went away ("
                                           + std::to_string(took) + " ms)");
                w.release();
            }
            drop.join();
            ok &= require(!fs::exists(record_lock), "G12a the write left its record lock");

            // G12b: the foreign lock stays; the write refuses after the wait.
            ok &= require(write_live_foreign_lock(table_lock), "G12b could not plant a foreign table lock");
            xbase::locks::set_write_wait_ms(200);
            {
                WL w;
                error.clear();
                const auto t0 = clock::now();
                const bool got = w.acquire(area, 1, &error);
                const auto took = ms_since(t0);
                ok &= require(!got && error.find("table locked") != std::string::npos,
                              "G12b a write under a held foreign table lock was not refused: " + error);
                ok &= require(took >= 180 && took < 1000,
                              "G12b the refusal did not come after the 200 ms wait ("
                              + std::to_string(took) + " ms)");
            }
            ok &= require(!fs::exists(record_lock), "G12b the refused write left its record lock");

            // G12c: OFF refuses at once, as before the ruling.
            xbase::locks::set_write_wait_ms(0);
            {
                WL w;
                error.clear();
                const auto t0 = clock::now();
                const bool got = w.acquire(area, 1, &error);
                const auto took = ms_since(t0);
                ok &= require(!got && took < 100,
                              "G12c with the wait OFF a write did not refuse at once ("
                              + std::to_string(took) + " ms): " + error);
            }
            fs::remove(table_lock, ec);
            xbase::locks::set_write_wait_ms(saved);
        }

        // G13 (owner card 2026-12-18 PT, VFP UNLOCK): release_user_locks drops
        // every record lock and the plain table lock this session holds in the
        // area, and keeps a write-intent table lock.
        {
            const fs::path record_lock2 = fs::path(dbf.string() + ".lock.2");
            error.clear();
            ok &= require(xbase::locks::try_lock_record(area, 1, me, &error) &&
                          xbase::locks::try_lock_record(area, 2, me, &error),
                          "G13a record locks refused: " + error);
            error.clear();
            ok &= require(xbase::locks::try_lock_table(area, me, &error),
                          "G13a table lock refused: " + error);
            const auto r = xbase::locks::release_user_locks(area);
            ok &= require(r.records == 2 && r.table && !r.kept_intent,
                          "G13a UNLOCK did not report two records and the table (records "
                          + std::to_string(r.records) + ")");
            ok &= require(!fs::exists(record_lock) && !fs::exists(record_lock2) && !fs::exists(table_lock),
                          "G13a UNLOCK left a lock file behind");

            error.clear();
            ok &= require(xbase::locks::try_lock_table_intent(area, me, &error),
                          "G13b intent lock refused: " + error);
            const auto r2 = xbase::locks::release_user_locks(area);
            ok &= require(r2.kept_intent && !r2.table && fs::exists(table_lock),
                          "G13b UNLOCK released a write transaction's intent lock");
            error.clear();
            ok &= require(xbase::locks::unlock_table(area, me, &error),
                          "G13b intent unlock failed: " + error);

            const auto r3 = xbase::locks::release_user_locks(area);
            ok &= require(r3.records == 0 && !r3.table && !r3.kept_intent,
                          "G13c UNLOCK with nothing held reported a release");
        }

        bool temp_left = false;
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (e.path().filename().string().rfind(".x64lock-", 0) == 0) temp_left = true;
        ok &= require(!temp_left, "G9 a lock publish left its temp file behind");

        area.close();
    }

    // G6: two real processes attempt the same absent sidecar after both have
    // announced readiness. Exactly one may acquire it, and its owner record
    // must remain intact until the parent releases it.
    ok &= run_atomic_publication_race(fs::absolute(argv[0]), dbf, dir);

    ok &= run_atomic_publication_race(fs::absolute(argv[0]), dbf, dir, 1);
    ok &= run_atomic_publication_race(fs::absolute(argv[0]), dbf, dir, 2);
    ok &= run_atomic_publication_race(fs::absolute(argv[0]), dbf, dir, 3);   // G8
    {
        // G7: the write-intent ladder, one process, separate owners.
        using namespace xbase::locks;
        xbase::DbArea reader_area, writer_area;
        reader_area.open(dbf.string(), xbase::DbArea::OpenMode::ReadOnly);
        writer_area.open(dbf.string());
        const auto r = new_owner("reader.g7"), w = new_owner("writer.g7"),
                   other = new_owner("other.g7");
        const fs::path pending_path(dbf.string() + ".lock.pending");
        ReadLockFailure failure = ReadLockFailure::None;
        error.clear();
        ok &= require(try_lock_read(reader_area, r, &error, &failure),
                      "G7 reader before intent: " + error);
        ok &= require(try_lock_table_intent(writer_area, w, &error),
                      "G7 a reader's lease must not stop an intent lock: " + error);
        LockHolder holder;
        ok &= require(table_lock_holder(writer_area, &holder) && holder.owner_id == w.id &&
                      holder.intent && !holder.pending, "G7 holder reports write intent");
        ok &= require(try_lock_read(reader_area, r, &error, &failure),
                      "G7 intent admits a second lease: " + error);
        ok &= require(unlock_read(reader_area, r, &error), "G7 nested lease release");
        ok &= require(!try_lock_table(writer_area, other, &error) &&
                      !try_lock_table_intent(writer_area, other, &error) &&
                      !try_lock_record(writer_area, 1, other, &error),
                      "G7 intent refuses every other writer");
        failure = ReadLockFailure::None;
        ok &= require(!try_mark_commit_pending(writer_area, w, &error, &failure) &&
                      failure == ReadLockFailure::Conflict && !fs::exists(pending_path),
                      "G7 pending refused while a reader holds a lease, no sidecar left: " + error);
        ok &= require(!try_mark_commit_pending(writer_area, other, &error, &failure) &&
                      failure == ReadLockFailure::Conflict,
                      "G7 pending under another owner's table lock is contention");
        ok &= require(unlock_read(reader_area, r, &error), "G7 last lease release");
        ok &= require(try_mark_commit_pending(writer_area, w, &error, &failure),
                      "G7 pending granted with no reader: " + error);
        ok &= require(table_lock_holder(writer_area, &holder) && holder.intent && holder.pending,
                      "G7 holder reports commit pending");
        failure = ReadLockFailure::None;
        ok &= require(!try_lock_read(reader_area, r, &error, &failure) &&
                      failure == ReadLockFailure::Conflict,
                      "G7 pending refuses a new reader as contention");
        ok &= require(reader_lock_holders(reader_area).empty(),
                      "G7 a refused reader leaves no lease");
        ok &= require(try_lock_record(writer_area, 1, w, &error) &&
                      unlock_record(writer_area, 1, w, &error),
                      "G7 the committer's own record locks pass under pending: " + error);
        ok &= require(clear_commit_pending(writer_area, w, &error) && !fs::exists(pending_path),
                      "G7 pending cleared");
        ok &= require(try_lock_read(reader_area, r, &error, &failure) &&
                      unlock_read(reader_area, r, &error),
                      "G7 cleared pending admits readers again: " + error);
        ok &= require(try_mark_commit_pending(writer_area, w, &error, &failure),
                      "G7 pending again: " + error);
        ok &= require(unlock_table(writer_area, w, &error) && !fs::exists(pending_path) &&
                      !fs::exists(table_lock), "G7 unlock removes the lock and the pending mark");
        reader_area.close();
        writer_area.close();
        std::cout << "write_intent_ladder: " << (ok ? "PASS" : "FAIL") << "\n";
    }
    {
        // G10: record-level writers (owner ruling 2026-12-19 PT, "record level
        // locks"). Two writers share a table; each holds only its staged rows.
        using namespace xbase::locks;
        xbase::DbArea a_area, b_area, c_area, reader_area;
        a_area.open(dbf.string());
        b_area.open(dbf.string());
        c_area.open(dbf.string());
        reader_area.open(dbf.string(), xbase::DbArea::OpenMode::ReadOnly);
        const auto a = new_owner("writer.a.g10"), b = new_owner("writer.b.g10"),
                   c = new_owner("cli.g10"), r = new_owner("reader.g10");
        const fs::path pending_path(dbf.string() + ".lock.pending");
        bool g = true;
        error.clear();
        g &= require(try_lock_table_writer(a_area, a, &error), "G10 writer A: " + error);
        g &= require(try_lock_table_writer(b_area, b, &error), "G10 writer B shares: " + error);
        g &= require(try_lock_table_writer(a_area, a, &error), "G10 writer A re-entrant: " + error);
        g &= require(holds_table_writer(a_area, a) && !holds_table_writer(a_area, c),
                     "G10 holds_table_writer");
        g &= require(!fs::exists(table_lock), "G10 shared intent publishes no table lock");
        // Readers and other-row writes are admitted; FLOCK and exclusive intent are not.
        ReadLockFailure rf = ReadLockFailure::None;
        g &= require(try_lock_read(reader_area, r, &error, &rf) && unlock_read(reader_area, r, &error),
                     "G10 a reader beside two writers: " + error);
        g &= require(!try_lock_table(c_area, c, &error) && !fs::exists(table_lock),
                     "G10 FLOCK refused while writers are open");
        g &= require(!try_lock_table_intent(c_area, c, &error) && !fs::exists(table_lock),
                     "G10 exclusive intent refused while writers are open");
        // Rows: A stages 1, B stages 2. B on 1 is refused; A on 1 re-entrant.
        g &= require(try_lock_record_staged(a_area, 1, a, &error) == StageLockResult::Locked,
                     "G10 A stages row 1: " + error);
        g &= require(try_lock_record_staged(b_area, 2, b, &error) == StageLockResult::Locked,
                     "G10 B stages row 2: " + error);
        g &= require(try_lock_record_staged(b_area, 1, b, &error) == StageLockResult::Refused,
                     "G10 B on A's row is refused");
        g &= require(try_lock_record_staged(a_area, 1, a, &error) == StageLockResult::Locked,
                     "G10 A's own row is re-entrant: " + error);
        // A plain REPLACE lock (CLI) on a staged row is refused; on a free row admitted.
        g &= require(!try_lock_record(c_area, 1, c, &error), "G10 REPLACE on a staged row refused");
        // A reader still passes a staged row (nothing written until commit)...
        g &= require(try_lock_read(reader_area, r, &error, &rf) && unlock_read(reader_area, r, &error),
                     "G10 reader beside staged rows: " + error);
        g &= require(try_lock_record(c_area, 3, c, &error), "G10 REPLACE on a free row: " + error);
        // ...but a reader is refused by the CLI's short write lock, as before.
        g &= require(!try_lock_read(reader_area, r, &error, &rf), "G10 short write lock still fences readers");
        // The fence: refused while the CLI's short write lock is in flight.
        FenceFailure ff = FenceFailure::None;
        g &= require(!try_lock_table_commit_fence(a_area, a, &error, &ff) && ff == FenceFailure::Busy &&
                     !fs::exists(table_lock), "G10 fence waits for a short write lock");
        g &= require(unlock_record(c_area, 3, c, &error), "G10 REPLACE lock release");
        // Now A fences, past B's shared intent and B's staged row.
        g &= require(try_lock_table_commit_fence(a_area, a, &error, &ff), "G10 A fences: " + error);
        LockHolder holder;
        g &= require(table_lock_holder(a_area, &holder) && holder.owner_id == a.id && holder.intent,
                     "G10 the fence reads as A's intent");
        // During A's fence: B's fence is busy, B's new row is Busy, a reader passes
        // until pending, a third writer may still open.
        g &= require(!try_lock_table_commit_fence(b_area, b, &error, &ff) && ff == FenceFailure::Busy,
                     "G10 one fence at a time");
        g &= require(try_lock_record_staged(b_area, 4, b, &error) == StageLockResult::Busy,
                     "G10 staging under another's fence is Busy");
        g &= require(try_lock_table_writer(c_area, c, &error), "G10 a writer opens beside a fence: " + error);
        g &= require(unlock_table_writer(c_area, c, &error), "G10 that writer closes");
        g &= require(try_lock_read(reader_area, r, &error, &rf) && unlock_read(reader_area, r, &error),
                     "G10 reader before pending: " + error);
        g &= require(try_mark_commit_pending(a_area, a, &error, &rf), "G10 pending under the fence: " + error);
        g &= require(!try_lock_read(reader_area, r, &error, &rf), "G10 pending fences readers");
        // A commits: releases fence, its rows, its intent.
        g &= require(unlock_table(a_area, a, &error) && !fs::exists(table_lock) &&
                     !fs::exists(pending_path), "G10 A's fence released: " + error);
        g &= require(release_staged_records(a_area, a) == 1 && !fs::exists(record_lock),
                     "G10 A's staged row released");
        g &= require(unlock_table_writer(a_area, a, &error), "G10 A's intent released: " + error);
        // B may now take row 1; area close drops B's locks by their owner.
        g &= require(try_lock_record_staged(b_area, 1, b, &error) == StageLockResult::Locked,
                     "G10 B takes the released row: " + error);
        g &= require(!try_lock_table(c_area, c, &error), "G10 FLOCK still refused while B is open");
        b_area.close();
        g &= require(!fs::exists(record_lock) && !fs::exists(fs::path(dbf.string() + ".lock.2")),
                     "G10 close drops B's staged rows");
        g &= require(try_lock_table(c_area, c, &error), "G10 close drops B's intent: " + error);
        // With a FLOCK up, a writer is refused and leaves no sidecar.
        g &= require(!try_lock_table_writer(a_area, a, &error) && !holds_table_writer(a_area, a),
                     "G10 a writer is refused under FLOCK");
        g &= require(unlock_table(c_area, c, &error), "G10 FLOCK release");
        // UNLOCK (release_user_locks) keeps a transaction's locks.
        g &= require(try_lock_table_writer(a_area, a, &error) &&
                     try_lock_record_staged(a_area, 1, a, &error) == StageLockResult::Locked,
                     "G10 A again: " + error);
        a_area.close();
        g &= require(!fs::exists(record_lock), "G10 close drops A");
        c_area.close();
        reader_area.close();
        std::size_t left = 0;
        for (const auto& e : fs::directory_iterator(dir))
            if (e.path().filename().string().rfind("LOCKTX.dbf.lock", 0) == 0) ++left;
        g &= require(left == 0, "G10 no lock sidecars left behind");
        ok &= g;
        std::cout << "record_level_writers: " << (g ? "PASS" : "FAIL") << "\n";
    }
    {
        // G9: MW3 (AIF-177, owner ruling 2026-12-15 PT). The exclusive hold that
        // PACK, ZAP, TURBOPACK and FIELDMGR APPEND take is refused by every
        // foreign holder -- intent lock (an ODBC transaction), table lock,
        // record lock, reader lease -- leaves nothing behind when refused,
        // SURVIVES DbArea::close() (each command closes the area before it
        // swaps the files), and on release removes only a lock it created.
        using namespace xbase::locks;
        const auto other = new_owner("other.g9");
        xbase::DbArea mine, theirs;
        mine.open(dbf.string());
        theirs.open(dbf.string());
        error.clear();
        const auto refused_clean = [&](const char* what) {
            ExclusiveTableHold hold;
            std::string why;
            const bool refused = !hold.acquire(mine, &why);
            bool clean = !hold.held();
            LockHolder h;
            // The foreign holder's own sidecar is still the foreign holder's.
            if (table_lock_holder(mine, &h)) clean = clean && h.owner_id == other.id;
            ok &= require(refused && clean, std::string("G9 refused by ") + what + ": " + why);
        };
        ok &= require(try_lock_table_intent(theirs, other, &error), "G9 intent: " + error);
        refused_clean("a write-intent lock");
        ok &= require(unlock_table(theirs, other, &error), "G9 intent release");
        ok &= require(try_lock_table(theirs, other, &error), "G9 table: " + error);
        refused_clean("a table lock");
        ok &= require(unlock_table(theirs, other, &error), "G9 table release");
        ok &= require(try_lock_record(theirs, 1, other, &error), "G9 record: " + error);
        refused_clean("a record lock");
        ok &= require(unlock_record(theirs, 1, other, &error), "G9 record release");
        ok &= require(try_lock_read(theirs, other, &error), "G9 reader: " + error);
        refused_clean("a reader lease");
        ok &= require(unlock_read(theirs, other, &error), "G9 reader release");
        ok &= require(!fs::exists(table_lock), "G9 refusals leave no table lock");
        {
            ExclusiveTableHold hold;
            ok &= require(hold.acquire(mine, &error) && hold.held() && fs::exists(table_lock),
                          "G9 acquired with no foreign holder: " + error);
            mine.close();
            ok &= require(fs::exists(table_lock), "G9 the hold survives DbArea::close()");
            ok &= require(!try_lock_read(theirs, other, &error) &&
                          !try_lock_table_intent(theirs, other, &error),
                          "G9 a closed-and-held table still refuses others");
            mine.open(dbf.string());
            hold.release();
            ok &= require(!fs::exists(table_lock), "G9 release removes the lock it created");
        }
        {
            // The caller's own FLOCK before the command: kept, and handed back.
            ok &= require(try_lock_table(mine, current_owner(), &error), "G9 own FLOCK: " + error);
            {
                ExclusiveTableHold hold;
                ok &= require(hold.acquire(mine, &error), "G9 re-entrant on own FLOCK: " + error);
                mine.close();
                mine.open(dbf.string());
            }
            ok &= require(fs::exists(table_lock), "G9 the caller's FLOCK outlives the hold");
            mine.close();
            ok &= require(!fs::exists(table_lock), "G9 the handed-back FLOCK is released by close()");
        }
        theirs.close();
        std::cout << "exclusive_hold: " << (ok ? "PASS" : "FAIL") << "\n";
    }
    {
        ChildProcess child;
        ok &= require(launch_race_child(fs::absolute(argv[0]),dbf,dir/"dead.ready",dir/"dead.go",dir/"dead.release",dir/"dead.result","reader-dead",child),"launch abandoned-reader child");
        ok &= require(wait_for_file(dir/"dead.ready",std::chrono::seconds(10)),"dead reader ready");
        write_text(dir/"dead.go","GO");
        ok &= require(wait_child(child),"abandoned reader exited");
        ok &= require(read_text(dir/"dead.result").rfind("WIN ",0)==0,"dead reader had a real lease");
        xbase::DbArea writer; writer.open(dbf.string());
        ok &= require(!xbase::locks::reader_lock_holders(writer).empty(),"dead reader sidecar persisted");
        ok &= require(xbase::locks::try_lock_table(writer,&error),"writer reclaims actual dead process reader");
        ok &= require(xbase::locks::reader_lock_holders(writer).empty(),"dead lease removed");
        xbase::locks::unlock_table(writer);
    }
    {
        using namespace xbase::locks;
        xbase::DbArea r1, r2, writer;
        r1.open(dbf.string(), xbase::DbArea::OpenMode::ReadOnly);
#ifdef _WIN32
        r2.open((dbf.parent_path()/"locktx.DBF").string(), xbase::DbArea::OpenMode::ReadOnly);
#else
        r2.open(dbf.string(), xbase::DbArea::OpenMode::ReadOnly);
#endif
        writer.open(dbf.string());
        auto one = new_owner("reader.one"), two = new_owner("reader.two"), w = new_owner("writer");
        ReadLockFailure failure;
        ok &= require(one != two, "same-process owners must differ");
        const auto before = read_text(dbf);
        ok &= require(try_lock_read(r1,one,&error,&failure) && try_lock_read(r2,two,&error,&failure), "readers must coexist");
        ok &= require(reader_lock_holders(r1).size()==2, "reader holders visible");
        ok &= require(!try_lock_table(writer,w,&error) && !try_lock_record(writer,1,w,&error), "readers block both writer paths");
        r1.close();
        ok &= require(reader_lock_holders(r2).size()==1 && !try_lock_record(writer,1,w,&error), "closing one connection preserves sibling lease");
        ok &= require(try_lock_read(r2,two,&error), "nested lease");
        unlock_read(r2,two,&error);
        ok &= require(!try_lock_table(writer,w,&error), "nested release preserves outer lease");
        unlock_read(r2,two,&error);
        ok &= require(try_lock_table(writer,w,&error), "writer succeeds after last reader");
        ok &= require(!try_lock_read(r2,two,&error,&failure) && failure==ReadLockFailure::Conflict, "writer blocks reader as contention");
        unlock_table(writer,w,&error);
        ok &= require(try_lock_record(writer,1,w,&error), "record writer acquisition");
        ok &= require(!try_lock_read(r2,two,&error,&failure) && failure==ReadLockFailure::Conflict, "record writer blocks reader");
        unlock_record(writer,1,w,&error);
        const fs::path stale(dbf.string()+".lock.rdead");
        // WM-12: only a lock written on THIS host is provably dead, so the
        // fixture carries this host's name as the owner token's host part.
        const std::string here = xbase::locks::current_owner().id.substr(0, xbase::locks::current_owner().id.find(':'));
        write_text(stale,"owner=" + here + ":0:1\npid=0\n");
        ok &= require(try_lock_table(writer,w,&error) && !fs::exists(stale), "dead reader reclaimed by writer");
        unlock_table(writer,w,&error);
        // G14: see the head of this file.
        {
            const fs::path ready = dir/"g14.ready", go = dir/"g14.go", release = dir/"g14.release", result = dir/"g14.result";
            ChildProcess child;
            ok &= require(launch_race_child(fs::absolute(argv[0]), dbf, ready, go, release, result, "g14-child", child), "G14 launch");
            ok &= require(wait_for_file(ready, std::chrono::seconds(10)) && write_text(go, "GO") &&
                          wait_for_file(result, std::chrono::seconds(10)) && read_text(result).rfind("WIN ",0)==0, "G14 child holds the table lock");
            const std::string live = read_text(table_lock);
            // Replaces the value of one line; an empty value drops the line.
            const auto with = [](std::string body, const std::string& key, const std::string& value) {
                const auto at = body.find("\n" + key + "=");
                if (at == std::string::npos) return std::string();
                const auto end = body.find('\n', at + 1);
                return body.replace(at, end - at, value.empty() ? std::string() : "\n" + key + "=" + value);
            };
            const auto at = live.find("\npstart=");
#ifdef __linux__
            // Here the kernel's boot id is hidden (some containers): no start
            // time is written, and only the older rule can be checked.
            const bool no_boot = live.find("\npidspace=nix-?.") != std::string::npos;
            if (no_boot) std::cout << "G14 skipped: the kernel's boot id cannot be read here\n";
#else
            const bool no_boot = false;
#endif
            ok &= require(no_boot || (at != std::string::npos && at < live.find("\npid=")), "G14 a lock records the start time, before the process number: " + live);
            if (at != std::string::npos) {
                const std::string token = live.substr(at + 8, live.find('\n', at + 1) - at - 8);
                std::string other = token;
                other.back() = other.back() == '1' ? '2' : '1';
                const auto refused = [&](const std::string& body, const char* what) {
                    ok &= require(!body.empty() && write_text(table_lock, body), std::string("G14 plant ") + what);
                    ok &= require(!try_lock_table(writer,w,&error) && read_text(table_lock)==body, std::string("G14 respected: ") + what);
                };
                refused(live, "the lock as written");
                refused(with(live,"pstart",""), "no start time (older build)");
                refused(with(live,"pstart",token.substr(0,4)+"1,234"), "damaged start time");
                refused(with(live,"pstart","xyz-1"), "start time read by another method");
                refused(with(live,"pstart",token.substr(0,4)), "start time with no value");
                refused(with(live,"pstart",token.substr(0,4)+"1."), "start time with an empty part");
                refused(with(live,"pstart",token.substr(0,token.size()-1)), "start time cut by one digit");
                refused(with(live,"pstart",token+"0"), "start time with a digit too many");
                refused(with(live,"pstart",token.substr(0,token.size()-1)+"x"), "start time with a letter");
                if (const auto dot = token.rfind('.'); dot != std::string::npos)
                    refused(with(live,"pstart",token.substr(0,dot+1)), "start time with its last part empty");
#ifdef __linux__
                // nix-<pid ns>.<time ns>.<boot>.<ticks>: in another namespace
                // the same live process may show other ticks.
                const auto p1 = token.find('.'), p2 = token.find('.', p1 + 1), p3 = token.find('.', p2 + 1);
                ok &= require(p3 != std::string::npos, "G14 Linux token has four parts: " + token);
                if (p3 != std::string::npos) {
                    refused(with(live,"pstart",token.substr(0,p1+1)+"1"+token.substr(p2,p3-p2)+"."+std::string(19,'0')+"1"), "another time namespace");
                    refused(with(live,"pstart","nix-1"+token.substr(p1,p3-p1)+"."+std::string(19,'0')+"1"), "another PID namespace");
                    refused(with(live,"pstart",token.substr(0,p3)), "shortened start time");
                    refused(with(live,"pstart",token.substr(0,p2+1)+token.substr(p3)), "start time with no boot");
                }
                // pidspace=nix-<boot>.<pid ns>. "gone" names no process here:
                // the live owner is in a container that we cannot see into.
                const auto sp = live.find("\npidspace=");
                ok &= require(sp != std::string::npos && sp < live.find("\npid="), "G14 a lock records its process space: " + live);
                if (sp != std::string::npos) {
                    const std::string space = live.substr(sp + 10, live.find('\n', sp + 1) - sp - 10);
                    const std::string boot = space.substr(0, space.find('.'));
                    const std::string gone = with(live,"pid","2147483646");
                    refused(with(gone,"pidspace",boot+".1"), "unseen owner in another PID namespace");
                    refused(with(with(gone,"pidspace",boot+".1"),"pstart",""), "unseen owner there, no start time");
                    refused(with(gone,"pidspace",boot+".?"), "unseen owner, PID namespace not readable");
                    refused(with(gone,"pidspace",boot+"."), "unseen owner, PID namespace missing");
                    refused(with(gone,"pidspace",boot.substr(0,boot.size()-1)+space.substr(boot.size())), "unseen owner, boot cut short");
                    refused(with(gone,"pidspace","?"), "unseen owner, damaged process space");
                    refused(with(gone,"pidspace","nix-?.1"), "unseen owner, boot id not the kernel's");
                    refused(with(gone,"pidspace","nix-?"+space.substr(boot.size())), "same PID namespace, boot id not the kernel's");
                    refused(with(live,"pid","4294967295"), "process number out of range");
                }
#endif
                refused(with(with(live,"pstart",other),"hostid","win-0"), "another host");
                refused(with(with(live,"pstart",other),"pid","1,234"), "unreadable process number");
                const std::string reused = with(live,"pstart",other);
                const auto reclaimed = [&](const fs::path& path, const std::string& body, const char* what, auto take, auto give) {
                    write_text(path, body); error.clear();
                    ok &= require(take(), std::string("G14 not reclaimed: ") + what + ": " + error);
                    give();
                    ok &= require(!fs::exists(path), std::string("G14 left behind: ") + what);
                };
                const auto take_table = [&]{ return try_lock_table(writer,w,&error); };
                const auto give_table = [&]{ unlock_table(writer,w,&error); };
                reclaimed(table_lock, reused, "table lock", take_table, give_table);
#ifdef __linux__
                // Only the boot inside pstart differs; pidspace still names this
                // boot, so the lock was not written before a restart. A live
                // owner's lock stays (AIF-177). Before the boot part was
                // compared, this lock was reclaimed.
                if (p3 != std::string::npos) {
                    refused(with(live,"pstart",token.substr(0,p2+1)+std::string(16,'0')+token.substr(p3)), "same ticks, another boot inside pstart only");
                    std::string other_boot = other;
                    const auto q2 = other_boot.find('.', other_boot.find('.') + 1), q3 = other_boot.find('.', q2 + 1);
                    other_boot = other_boot.substr(0,q2+1)+std::string(16,'0')+other_boot.substr(q3);
                    refused(with(live,"pstart",other_boot), "other ticks, another boot inside pstart only");
                }
                reclaimed(table_lock, with(live,"pid","2147483646"), "ended process of this PID namespace", take_table, give_table);
                reclaimed(table_lock, with(live,"pidspace","nix-"+std::string(16,'0')+".1"), "another PID namespace, earlier boot", take_table, give_table);
                reclaimed(table_lock, with(with(with(live,"pid","2147483646"),"pidspace",""),"pstart",""), "ended process, older build", take_table, give_table);
#endif
                reclaimed(record_lock, reused, "record lock under a table lock", take_table, give_table);
                reclaimed(record_lock, reused, "record lock", [&]{ return try_lock_record(writer,1,w,&error); }, [&]{ unlock_record(writer,1,w,&error); });
                const fs::path journal(dbf.string()+".tbj.lock");
                reclaimed(journal, reused, "path lock", [&]{ return try_lock_path(journal.string(),w,&error); }, [&]{ unlock_path(journal.string(),w,&error); });
                // A leftover that carries OUR number, from an earlier process.
                ok &= require(try_lock_table(writer,w,&error), "G14 own table lock");
                const std::string own = read_text(table_lock);
                unlock_table(writer,w,&error);
                const fs::path probe = dir/"g14.ours.lock";
                const auto ours = [&](const std::string& body) { return write_text(probe, body) && sidecar_from_this_process(probe.string()); };
                ok &= require(ours(own) && !ours(live), "G14 tells its own lock from the child's");
                ok &= require(!ours(with(own,"pstart",other)), "G14 our number in an earlier process is not us");
#ifdef __linux__
                ok &= require(!ours(with(own,"pidspace","nix-"+std::string(16,'0')+".1")), "G14 our number in another container is not us");
#endif
                fs::remove(probe);
                const auto own_at = own.find("\npstart=");
                std::string earlier = own_at == std::string::npos ? std::string() : own.substr(own_at + 8, own.find('\n', own_at + 1) - own_at - 8);
                ok &= require(!earlier.empty() && earlier != token, "G14 two processes carry different start times");
                if (!earlier.empty()) {
                    earlier.back() = earlier.back() == '1' ? '2' : '1';
                    reclaimed(table_lock, with(with(own,"owner","earlier"),"pstart",earlier), "earlier process with our number", take_table, give_table);
                }
            }
            write_text(table_lock, live);   // give the child its lock back: it removes it
            ok &= require(write_text(release, "RELEASE") && wait_child(child), "G14 child ended badly");
            ok &= require(!fs::exists(table_lock), "G14 child left its lock");
        }
        const auto started = std::chrono::steady_clock::now();
        for (int i=0;i<200;++i) {
            ok &= require(try_lock_record(writer,1,w,&error), "record hot-path acquire");
            ok &= require(unlock_record(writer,1,w,&error), "record hot-path release");
        }
        std::cout << "record_lock_200_acquire_release_ms=" <<
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count() << "\n";
#ifdef _WIN32
        // Deny file creation on this disposable directory only; restore its DACL.
        DWORD needed=0;
        GetFileSecurityW(dir.c_str(),DACL_SECURITY_INFORMATION,nullptr,0,&needed);
        std::vector<unsigned char> original(needed);
        PSECURITY_DESCRIPTOR denied=nullptr;
        const bool saved = needed && GetFileSecurityW(dir.c_str(),DACL_SECURITY_INFORMATION,
            reinterpret_cast<PSECURITY_DESCRIPTOR>(original.data()),needed,&needed);
        const bool built = ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:(D;;0x2;;;WD)(A;;FA;;;WD)",SDDL_REVISION_1,&denied,nullptr);
        const bool applied = saved && built && SetFileSecurityW(dir.c_str(),DACL_SECURITY_INFORMATION,denied);
        ok &= require(applied,"install disposable folder no-create DACL");
        if (applied) {
            ok &= require(!try_lock_read(r2,two,&error,&failure) && failure==ReadLockFailure::Access,
                          "non-writable folder is access failure, not contention");
            ok &= require(SetFileSecurityW(dir.c_str(),DACL_SECURITY_INFORMATION,
                          reinterpret_cast<PSECURITY_DESCRIPTOR>(original.data())),"restore fixture DACL");
        }
        if (denied) LocalFree(denied);
#endif
        // An unreadable sidecar is a permanent access failure, not 40001.
        fs::create_directory(table_lock,ec);
        ok &= require(!try_lock_read(r2,two,&error,&failure) && failure==ReadLockFailure::Access, "unreadable sidecar classified as access failure");
        fs::remove(table_lock,ec);
        ok &= require(before==read_text(dbf), "reader protocol never modifies DBF bytes");
        r2.close();writer.close();
        // AIF-181: what CLOSE does next. An empty name must stay empty; libc++
        // makes absolute("") the current folder, and the area then read as open.
        writer.setFilename("");
        ok &= require(writer.filename().empty(), "a closed area kept a file name");
        std::cout << "shared_readers: " << (ok ? "PASS" : "FAIL") << "\n";
    }

    fs::remove_all(dir, ec);
    ok &= require(!fs::exists(dir), "scratch directory did not self-erase");
    if (ok) std::cout << "lock_protocol: PASS -- table/record handshake, abandoned empty sidecars, shared readers, write-intent ladder, record-level writers, exclusive hold, ACL access and process races\n";
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
