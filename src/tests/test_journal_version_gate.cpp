// @dottalk.file v1
// subsystem: tests
// layer: smoke
// project: project.x64base.runtime
// lane: multi-area-commit
// owner: member.derald
// status: experimental
//
// AIF-160 / AIF-061 -- THE JOURNAL VERSION GATE, AND ITS CONTROL.
//
// WHAT IS UNDER TEST. recover_table_buffer_journal() used to replay a .tbj log
// without ever reading the "TBJ<n>" header it has always written. It scanned
// for a line beginning 'C', replayed 'I'/'U'/'D', and skipped everything else
// with no default branch. A log from a NEWER build would therefore be half
// replayed: its 'C' honoured, its unknown records dropped in silence. For the
// memo records AIF-061 designed, that means recovered rows referencing memo
// objects the memo store was never told to write -- a table that opens clean
// with the damage one field deep.
//
// The gate refuses a version it does not understand, and PRESERVES the log
// rather than deleting it, because an unreadable log may be a committed
// transaction a newer build can still replay.
//
// WHY G0 EXISTS AND WHY IT IS NOT A FORMALITY. Three of the four arms below
// assert that NOTHING HAPPENED. A fixture that could never have produced a
// replay in the first place satisfies all three while measuring nothing -- the
// house rule from the L3 arm, "never credit G1 without D1", in a new place. G0
// is the detector: the SAME forged log shape, the only difference being the
// version token, and it MUST replay. If G0 fails, T1 and T2 mean nothing and
// this test says so rather than reporting three greens.
//
// WHAT THIS TEST DOES NOT CLAIM.
//   - Nothing about what this build WRITES. kJournalVersionWritten is still 1
//     and nothing in the tree emits a P marker yet; every TBJ2 log here is
//     forged, which is the only way to produce one. The P lane grades the
//     READER, and the reader shipping first is the point.
//   - Nothing about AIF-061's memo record. The U arms forge an 'M'-shaped line
//     to stand for a record from the future, and 'M' is unknown at every
//     version this build reads; what the real record contains is not decided
//     here.
//   - THE D LANE TESTS THE GUARD, NOT ITS CALLERS. It drives
//     journal_note_decided and journal_note_rollback directly, at the layer
//     that owns them. commit_group marks each member after decide_committed
//     and release_sql_transaction walks its enlistments into rollback, and
//     NEITHER OF THOSE PATHS IS EXERCISED HERE -- an edit that stopped
//     commit_group from marking would leave every arm in this file green. That
//     is a real gap and it is named rather than papered over; closing it needs
//     a fixture that can make an APPLY fail after a decision, which is a
//     different instrument.
//   - Nothing about a record this build knows but writes WRONGLY. The U lane
//     asks only whether an unrecognised tag is refused.
//   - Nothing about a real crash. The logs here are forged by hand, which is
//     the only way to produce a version this build cannot write.
//   - Nothing about a pre-header journal. Every log this family has written
//     carries the header; whether one ever existed without it was not swept.
//   - S0/S1 assert the SYS RECOVERY exemption. Its twin -- TABLE BUFFER
//     refusing a SYS table -- lives in table_buffer.cpp behind shell_engine()
//     and is NOT exercised here; this target deliberately links no shell.

#include "cli/group_log.hpp"
#include "sqlsel/journal_diagnostic.hpp"
#include "cli/table_state.hpp"
#include "common/path_state.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"

#include <cstdio>
#include <chrono>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks   = 0;

// THE DECLARED TOTAL, hand-written on purpose.
//
// Every other number this file prints is derived from what ran, which is
// exactly why none of them can contradict what ran. This one is written down
// separately so it CAN disagree, and a disagreement is red.
//
// It catches the arm that stops running without failing: a guard that turned
// false, a block that returned early, a section someone commented out while
// chasing something else. Those do not print .F. -- they print nothing, and a
// count derived from what happened would happily report the smaller number as
// a pass. Marker-count discipline says count first and read verdicts second;
// this makes the binary do it.
//
// IT DOES NOT DETECT A STALE BINARY. A binary built from older source carries
// the older markers AND the older total, and the two agree. Nothing inside a
// program can tell that it is the wrong program -- that is the build's job,
// and build.ps1 now derives its test-target list from src/tests for it.
//
// Adding a marker means editing this number. That cost is paid in the file
// being edited, and forgetting it fails loudly rather than quietly.
constexpr int kDeclaredMarkers = 121;  // 44 reader + 12 writer (W0-W3) + 8 teardown (D0-D3)
                                       // + 16 AIF-169 P3b (N0-N6)
                                       // + 21 AIF-178 M1 owner (L0-L5) + 1 F-1 (R0)
                                       // + 19 WM-1 structured refusals (2 vanished-lock race)

void check(bool condition, const std::string& marker, const std::string& detail) {
    ++g_checks;
    std::cout << marker << ":" << (condition ? ".T." : ".F.") << "\n";
    if (!condition) {
        std::cerr << "FAIL: " << marker << " -- " << detail << "\n";
        ++g_failures;
    }
}

std::string hex_of(const std::string& raw) {
    static const char* const H = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : raw) {
        out.push_back(H[(c >> 4) & 0xF]);
        out.push_back(H[c & 0xF]);
    }
    return out;
}

bool make_table(const std::filesystem::path& path, std::string& err) {
    xbase::dbf_create::FieldSpec id;
    id.name = "ID";   id.type = 'N'; id.len = 6; id.dec = 0;
    xbase::dbf_create::FieldSpec mark;
    mark.name = "MARK"; mark.type = 'C'; mark.len = 8; mark.dec = 0;
    return xbase::dbf_create::create_dbf(
        path.string(), std::vector<xbase::dbf_create::FieldSpec>{id, mark},
        xbase::dbf_create::Flavor::X64, err);
}

void write_text(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
}

// One row, MARK = "BEFORE".
bool open_area(xbase::DbArea& a, const std::filesystem::path& dbf) {
    try {
        a.open(dbf.string());
    } catch (...) {
        return false;
    }
    return a.isOpen();
}

bool seed_row(const std::filesystem::path& dbf) {
    xbase::DbArea a;
    if (!open_area(a, dbf)) return false;
    if (!a.appendBlank() || !a.readCurrent()) { a.close(); return false; }
    const bool ok = a.set(1, "1") && a.set(2, "BEFORE") && a.writeCurrent();
    a.close();
    return ok;
}

std::string read_mark(const std::filesystem::path& dbf) {
    xbase::DbArea a;
    if (!open_area(a, dbf)) return "<unopened>";
    std::string value = "<unread>";
    if (a.gotoRec64(1) && a.readCurrent()) value = a.get(2);
    a.close();
    return value;
}

// A log whose only variable is its first line. Everything after it is a valid,
// committed TBJ1 body that WOULD replay -- which is what makes the version the
// single thing each arm changes.
std::string forged_log(const std::string& header_line) {
    return header_line + "\n"
         + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
         + "C 1\n";
}

// Returns true iff recovery replayed. `present_after` reports whether the log
// survived, which is the half that separates refuse-and-preserve from discard.
bool recover(const std::filesystem::path& dbf, bool& present_after) {
    xbase::DbArea a;
    const bool replayed =
        open_area(a, dbf) && dottalk::table::recover_table_buffer_journal(a);
    if (a.isOpen()) a.close();
    present_after = std::filesystem::exists(dbf.string() + ".tbj");
    return replayed;
}

// ---- AIF-169 P3b fixtures: a table whose MARK is declared NULL ------------
bool make_null_table(const std::filesystem::path& path, std::string& err) {
    xbase::dbf_create::FieldSpec id;
    id.name = "ID";   id.type = 'N'; id.len = 6; id.dec = 0;
    xbase::dbf_create::FieldSpec mark;
    mark.name = "MARK"; mark.type = 'C'; mark.len = 8; mark.dec = 0;
    mark.nullable = true;
    return xbase::dbf_create::create_dbf(
        path.string(), std::vector<xbase::dbf_create::FieldSpec>{id, mark},
        xbase::dbf_create::Flavor::X64, err);
}

// One row: ID 1, MARK "BEFORE", or MARK NULL when seed_null.
bool seed_null_row(const std::filesystem::path& dbf, bool seed_null) {
    xbase::DbArea a;
    if (!open_area(a, dbf)) return false;
    if (!a.appendBlank() || !a.readCurrent()) { a.close(); return false; }
    bool ok = a.set(1, "1");
    if (ok) ok = seed_null ? a.setFieldNull(2, true) : a.set(2, "BEFORE");
    if (ok) ok = a.writeCurrent();
    a.close();
    return ok;
}

// "NULL", "<value>", or a diagnostic for row `recno`'s MARK.
std::string read_mark_or_null(const std::filesystem::path& dbf, std::uint64_t recno = 1) {
    xbase::DbArea a;
    if (!open_area(a, dbf)) return "<unopened>";
    std::string value = "<unread>";
    if (a.gotoRec64(recno) && a.readCurrent()) {
        value = a.fieldIsNullFromBuffer(2) ? std::string("NULL") : a.get(2);
    }
    a.close();
    return value;
}

std::uint64_t row_count(const std::filesystem::path& dbf) {
    xbase::DbArea a;
    if (!open_area(a, dbf)) return 0;
    const std::uint64_t n = a.recCount64();
    a.close();
    return n;
}

// AIF-178 L4: the resolver the shell installs, standing in for the engine.
std::string g_resolved_table;
std::string resolve_for_test(int) { return g_resolved_table; }

std::string slurp(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string first_line_of(const std::filesystem::path& path, std::string* body = nullptr) {
    std::ifstream in(path, std::ios::binary);
    std::string header, line;
    std::getline(in, header);
    if (body) while (std::getline(in, line)) *body += line + "\n";
    return header;
}

// A real second process publishes its lock before signalling ready. Its
// bounded wait guarantees a failed parent assertion cannot leave it alive.
bool wait_for_path(const std::filesystem::path& path) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline) {
        if (std::filesystem::exists(path)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

int hold_journal_lock(const std::string& log) {
    const auto owner = xbase::locks::new_owner();
    if (!xbase::locks::try_lock_path(log + ".lock", owner)) return 2;
    write_text(log + ".ready", "ready");
    const bool released = wait_for_path(log + ".release");
    const bool unlocked = xbase::locks::unlock_path(log + ".lock", owner);
    return released && unlocked ? 0 : 3;
}

// WM-1 vanished-lock race: lock and unlock as fast as possible until the
// parent writes <log>.release, so the parent's exists-then-open window keeps
// landing on a lock that has just been released. Unlock may fail while the
// parent holds a read handle; the next lock is re-entrant, so keep going.
int churn_journal_lock(const std::string& log) {
    const auto owner = xbase::locks::new_owner();
    write_text(log + ".ready", "ready");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!std::filesystem::exists(log + ".release") &&
           std::chrono::steady_clock::now() < deadline) {
        if (xbase::locks::try_lock_path(log + ".lock", owner))
            (void)xbase::locks::unlock_path(log + ".lock", owner);
    }
    for (int i = 0; i < 100; ++i) {
        if (!std::filesystem::exists(log + ".lock") ||
            xbase::locks::unlock_path(log + ".lock", owner)) return 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return 3;
}

struct JournalLockChild {
#ifdef _WIN32
    PROCESS_INFORMATION info{};
#else
    pid_t pid = -1;
#endif
    bool start(const std::string& exe, const std::string& log,
               const std::string& mode = "--hold-journal-lock") {
#ifdef _WIN32
        std::string command = "\"" + exe + "\" " + mode + " \"" + log + "\"";
        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        return ::CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info) != FALSE;
#else
        pid = ::fork();
        if (pid == 0) {
            ::execl(exe.c_str(), exe.c_str(), mode.c_str(), log.c_str(),
                    static_cast<char*>(nullptr));
            _exit(127);
        }
        return pid > 0;
#endif
    }
    bool finish() {
#ifdef _WIN32
        const DWORD waited = ::WaitForSingleObject(info.hProcess, 15000);
        DWORD code = 1;
        const bool ok = waited == WAIT_OBJECT_0 &&
            ::GetExitCodeProcess(info.hProcess, &code) && code == 0;
        if (waited != WAIT_OBJECT_0) {
            ::TerminateProcess(info.hProcess, 4);
            ::WaitForSingleObject(info.hProcess, 5000);
        }
        ::CloseHandle(info.hThread);
        ::CloseHandle(info.hProcess);
        return ok;
#else
        int status = 0;
        return ::waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
    }
};

} // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--hold-journal-lock")
        return hold_journal_lock(argv[2]);
    if (argc == 3 && std::string(argv[1]) == "--churn-journal-lock")
        return churn_journal_lock(argv[2]);
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "dottalkpp_tbjver";
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    // ---- G0: the detector. A TBJ1 log of this exact shape MUST replay. ------
    {
        const fs::path dbf = root / "G0.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: G0 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj", forged_log("TBJ1 G0"));

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(replayed,                       "JVG_G0_a_current_version_log_replays",
              "a TBJ1 log with a C marker did not replay -- every arm below is blind");
        check(read_mark(dbf) == "AFTER",      "JVG_G0_the_replay_reached_the_row",
              "MARK is '" + read_mark(dbf) + "', expected 'AFTER'");
        check(!present,                       "JVG_G0_a_replayed_log_is_removed",
              "the log survived a successful replay");
    }

    // ---- T1: a version from the future. Refuse, and KEEP. -------------------
    {
        const fs::path dbf = root / "T1.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: T1 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj", forged_log("TBJ9 T1"));

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                      "JVG_T1_a_newer_version_is_refused",
              "a TBJ9 log was replayed by a build that reads TBJ1");
        check(read_mark(dbf) == "BEFORE",     "JVG_T1_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
        check(present,                        "JVG_T1_the_refused_log_was_preserved",
              "the log was DELETED -- a commit a newer build could replay is now gone");
    }

    // ---- T2: a header this family never wrote. Refuse, and KEEP. ------------
    {
        const fs::path dbf = root / "T2.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: T2 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj", forged_log("NOTAHEADER"));

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                      "JVG_T2_an_unreadable_header_is_refused",
              "a log with no TBJ header was replayed");
        check(read_mark(dbf) == "BEFORE",     "JVG_T2_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
        check(present,                        "JVG_T2_the_refused_log_was_preserved",
              "the log was deleted rather than kept");
    }

    // ---- T3: an empty log is an aborted transaction, NOT a version problem. -
    // This arm guards against the gate's own regression: routing a zero-byte
    // .tbj through the refusal would warn on every USE, forever, about a file
    // that holds nothing and can never be recovered by anyone.
    {
        const fs::path dbf = root / "T3.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: T3 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj", "");

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(!replayed,                      "JVG_T3_an_empty_log_replays_nothing",
              "an empty log reported a replay");
        check(read_mark(dbf) == "BEFORE",     "JVG_T3_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
        check(!present,                       "JVG_T3_an_empty_log_is_discarded",
              "an empty log was PRESERVED -- it would warn on every USE forever");
    }

    // ---- U1: a record this build does not know, in a version it does -------
    // The version gate cannot see this one. The header says TBJ1, which this
    // build reads; the unknown record sits INSIDE the log. It is placed after a
    // valid U and before the C deliberately: a reader that validated lazily
    // would already have written the row by the time it met the record it
    // cannot read, and would then refuse a log it had half applied.
    {
        const fs::path dbf = root / "U1.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: U1 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ1 U1\n")
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "M 1 objid:7f devnull\n"
                 + "C 1\n");

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_U1_an_unknown_record_is_refused",
              "a log carrying an unknown record was replayed");
        check(read_mark(dbf) == "BEFORE", "JVG_U1_not_even_the_known_records_ran",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE' -- the log was"
              " half applied before it was refused");
        check(present,                    "JVG_U1_the_refused_log_was_preserved",
              "the log was DELETED -- a commit a newer build could replay is now gone");
    }

    // ---- U2: a tag is a TOKEN, and this is the arm that costs something -----
    // `UPD` is not a record. Against the one-byte match this reader shipped
    // with -- `ln[0] == 'I' || ln[0] == 'U'` -- it was not dropped, it was READ
    // AS AN UPDATE: the token became the tag, the next integer a recno, and the
    // `<n>:<hex>` pair a field to set. So the old reader writes WRONG into the
    // row. That is not a record ignored; it is a record misread, and it is the
    // reason the tag rule had to move out of the C test and into one place.
    {
        const fs::path dbf = root / "U2.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: U2 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ1 U2\n")
                 + "UPD 1 1 S 2:" + hex_of("WRONG   ") + "\n"
                 + "C 1\n");

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_U2_a_prefix_collision_is_refused",
              "'UPD' was accepted as a record by a build that knows only 'U'");
        check(read_mark(dbf) == "BEFORE", "JVG_U2_the_row_was_not_written",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE' -- 'UPD' was"
              " misread as an update and wrote a field");
        check(present,                    "JVG_U2_the_refused_log_was_preserved",
              "the log was DELETED");
    }

    // ---- U3: a blank line is not a record ----------------------------------
    // The control for U1 and U2. If the refusal fired on anything that is not
    // a known tag, an empty line would refuse too, and every arm above would be
    // green for the wrong reason.
    {
        const fs::path dbf = root / "U3.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: U3 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ1 U3\n")
                 + "\n"
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "\n"
                 + "C 1\n");

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(replayed,                   "JVG_U3_blank_lines_do_not_refuse",
              "a blank line was treated as an unknown record");
        check(read_mark(dbf) == "AFTER",  "JVG_U3_the_replay_reached_the_row",
              "MARK is '" + read_mark(dbf) + "', expected 'AFTER'");
    }

    // ---- U4: an UNCOMMITTED log with an unknown record is still DISCARDED ---
    // This pins the PLACEMENT, which is the part of the design that could
    // silently drift. The validation pass runs only for committed logs, because
    // this WAL fsyncs exactly once -- in journal_begin_commit, after the C
    // marker -- so a torn tail can only exist in a log with no C. Validating
    // those would convert every interrupted transaction into a permanent
    // warning about a file that is correctly deletable.
    {
        const fs::path dbf = root / "U4.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: U4 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ1 U4\n")
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "M 1 objid:7f devnull\n");   // no C marker

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_U4_an_uncommitted_log_replays_nothing",
              "an uncommitted log reported a replay");
        check(read_mark(dbf) == "BEFORE", "JVG_U4_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
        check(!present,                   "JVG_U4_an_uncommitted_log_is_still_discarded",
              "an uncommitted log was PRESERVED -- it would warn on every USE forever");
    }

    // ---- S0: the SYS predicate itself ---------------------------------------
    // AIF-160. Tables under the SYS slot are engine state: written directly,
    // never buffered, never recovered. The rule is LOCATION, so the predicate is
    // what everything else leans on and it is asserted before it is trusted.
    {
        const fs::path sys_root = root / "sys";
        fs::create_directories(sys_root, ec);
        fs::create_directories(root / "sysx", ec);
        dottalk::paths::set_slot(dottalk::paths::Slot::SYS, sys_root);

        check(dottalk::table::is_engine_state_file((sys_root / "GROUPS.dbf").string()),
              "JVG_S0_a_file_under_sys_is_engine_state",
              "a file directly under the SYS slot was not recognised");
        // The discriminator: a STRING prefix test passes this and must not.
        check(!dottalk::table::is_engine_state_file((root / "sysx" / "T.dbf").string()),
              "JVG_S0_a_sys_prefixed_sibling_is_not",
              "'sysx' matched the SYS slot -- the check is a string prefix, not "
              "component-wise, and any directory starting with the slot name is "
              "now silently exempt from recovery");
        check(!dottalk::table::is_engine_state_file((root / "G0.dbf").string()),
              "JVG_S0_an_ordinary_table_is_not",
              "an ordinary table outside SYS was treated as engine state -- "
              "recovery is now disabled for it");
    }

    // ---- S1: recovery SKIPS a SYS table, and leaves its log alone -----------
    // The fixture is G0's exactly -- a valid, committed TBJ1 log that WOULD
    // replay. Only the table's location differs, so a green here is the guard
    // and nothing else.
    {
        const fs::path sys_root = root / "sys";
        const fs::path dbf = sys_root / "S1.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: S1 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj", forged_log("TBJ1 S1"));

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_S1_recovery_skips_a_sys_table",
              "a committed journal under SYS was replayed -- engine state can now "
              "be recovered, and the group log could be asked to recover itself");
        check(read_mark(dbf) == "BEFORE", "JVG_S1_the_sys_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
        check(present,                    "JVG_S1_the_sys_log_was_left_alone",
              "the log was DELETED. A .tbj under SYS is a BUG TO BE FOUND, not a "
              "file to be quietly consumed -- recovery must neither replay it nor "
              "remove it");
    }

    // ---- P0: the DETECTOR for the prepare lane -----------------------------
    // AIF-160. A TBJ2 log carries `P <group-key> <n>` INSTEAD of a C marker:
    // this member prepared, and whether it committed is recorded in the group
    // log. Here the group IS decided, so the log must replay.
    //
    // Three of the four arms below assert that nothing happened. This one is
    // the reason they mean anything -- same log shape, same key spelling, the
    // only difference being that the decision row exists.
    {
        const fs::path sys_root = root / "sys";
        fs::create_directories(sys_root, ec);
        dottalk::paths::set_slot(dottalk::paths::Slot::SYS, sys_root);

        const std::string key = "testhost:1234:5678#1";
        std::string derr;
        if (!dottalk::group::decide_committed(key, 2, &derr)) {
            std::cerr << "FAIL: P0 fixture could not decide the group (" << derr << ")\n";
            return 1;
        }

        const fs::path dbf = root / "P0.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: P0 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ2 P0\n")
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "P " + key + " 2\n");

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(replayed,                   "JVG_P0_a_decided_group_replays_its_member",
              "a prepared log whose group IS committed did not replay -- every P arm"
              " below is blind");
        check(read_mark(dbf) == "AFTER",  "JVG_P0_the_replay_reached_the_row",
              "MARK is '" + read_mark(dbf) + "', expected 'AFTER'");
        check(!present,                   "JVG_P0_a_replayed_log_is_removed",
              "the log survived a successful replay");
    }

    // ---- P1: presumed abort. No decision row means it did not commit -------
    // The same shape as P0 with a key nobody decided. There is no abort row in
    // the group log by design -- absence IS the answer -- so this discards.
    {
        const fs::path dbf = root / "P1.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: P1 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ2 P1\n")
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "P testhost:1234:5678#99 2\n");

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_P1_an_undecided_group_does_not_replay",
              "a prepared log with NO decision row was replayed -- an aborted group"
              " just landed on disk");
        check(read_mark(dbf) == "BEFORE", "JVG_P1_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
        check(!present,                   "JVG_P1_a_presumed_abort_is_discarded",
              "the log was PRESERVED -- presumed abort must clear the file");
    }

    // ---- P2: the record set is VERSION-SCOPED ------------------------------
    // A TBJ1 header with a P record inside it. P exists in TBJ2 and not in
    // TBJ1, so this file's own header says it cannot contain one. Accepting it
    // because a LATER version defines the record would spend the version number
    // and then ignore it, which is how the gate above came to be needed.
    {
        const fs::path dbf = root / "P2.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: P2 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ1 P2\n")
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "P testhost:1234:5678#1 2\n");

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_P2_a_P_record_in_TBJ1_is_refused",
              "a TBJ1 log carrying a TBJ2 record was accepted");
        check(read_mark(dbf) == "BEFORE", "JVG_P2_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
        check(present,                    "JVG_P2_the_refused_log_was_preserved",
              "the log was DELETED -- and its key names a group that IS committed");
    }

    // ---- P3: C and P are alternatives, not a pair --------------------------
    // C says this transaction decided itself; P says a group log decided it.
    // No protocol here writes both, and picking the "most likely" one is the
    // guessing this reader is being taken out of. Note the key is the DECIDED
    // one, so a reader that preferred either marker would replay.
    {
        const fs::path dbf = root / "P3.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: P3 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ2 P3\n")
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "P testhost:1234:5678#1 2\n"
                 + "C 1\n");

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_P3_both_markers_is_refused",
              "a log claiming both C and P was replayed");
        check(read_mark(dbf) == "BEFORE", "JVG_P3_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
    }

    // ---- P4: a journal belongs to at most one group ------------------------
    // Two P records, the FIRST naming the decided group. A reader that took
    // the first it found would replay; one that took the last would discard.
    // Both are guesses and the fixture does not say which is preferable.
    {
        const fs::path dbf = root / "P4.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: P4 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ2 P4\n")
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "P testhost:1234:5678#1 2\n"
                 + "P testhost:1234:5678#99 2\n");

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_P4_two_prepare_markers_is_refused",
              "a log naming two groups was replayed");
        check(read_mark(dbf) == "BEFORE", "JVG_P4_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");
    }

    // ---- P5: a malformed P names no question -------------------------------
    // The record is `P <group-key> <members>`. With the member count missing
    // there is no reason to trust the key either, and a log we cannot read must
    // never be DISCARDED on the strength of something parsed out of it.
    {
        const fs::path dbf = root / "P5.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: P5 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   std::string("TBJ2 P5\n")
                 + "U 1 1 S 2:" + hex_of("AFTER   ") + "\n"
                 + "P testhost:1234:5678#1\n");

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed,                  "JVG_P5_a_malformed_prepare_is_refused",
              "a P record with no member count was accepted");
        check(present,                    "JVG_P5_the_malformed_log_was_preserved",
              "the log was DELETED -- it may name a group that committed");
    }

    // ======================================================================
    // W0-W4: THE WRITER. Everything above hand-wrote its log with write_text
    // and therefore graded the READER. journal_begin_prepare had, until this
    // block, never executed -- it compiled, linked, and was called from
    // nowhere, which a green build reports as success.
    //
    // These arms are the only place the two halves meet. P0 proves the reader
    // accepts a log of the right shape; W0 proves the writer PRODUCES that
    // shape. Either alone is a half-measure that passes.
    // ======================================================================

    // ---- W0: the round trip, and the detector for W1-W4 --------------------
    // A real buffered transaction: open a log, journal one redo record, prepare
    // it into a decided group, and recover. If this does not replay, the writer
    // and the reader disagree about the format and every arm below is blind.
    {
        const fs::path sys_root = root / "sys";
        fs::create_directories(sys_root, ec);
        dottalk::paths::set_slot(dottalk::paths::Slot::SYS, sys_root);

        const int area0 = 0;
        const std::string key = "testhost:1234:5678#W0";
        std::string derr;
        if (!dottalk::group::decide_committed(key, 1, &derr)) {
            std::cerr << "FAIL: W0 fixture could not decide the group (" << derr << ")\n";
            return 1;
        }

        const fs::path dbf = root / "W0.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: W0 fixture could not be built (" << err << ")\n";
            return 1;
        }

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        if (!dottalk::table::journal_note_buffer_on(area0, dbf.string())) {
            std::cerr << "FAIL: W0 could not open a journal\n";
            return 1;
        }

        dottalk::table::ChangeEntry entry;
        entry.recno       = 1;
        entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        entry.priority    = 1;
        entry.new_values[2] = "AFTER   ";
        if (!dottalk::table::journal_note_change(area0, entry)) {
            std::cerr << "FAIL: W0 could not journal a redo record\n";
            return 1;
        }

        const bool prepared =
            dottalk::table::journal_begin_prepare(area0, key, 1);
        // Close the handle WITHOUT deleting the log. journal_note_commit and
        // journal_note_rollback both remove the file; clear_journal_state is
        // the only exit that leaves it on disk, which is what recovery needs
        // to find -- and is exactly the state a crash between prepare and
        // apply leaves behind.
        dottalk::table::clear_journal_state(area0);

        check(prepared,                   "JVG_W0_the_writer_prepared",
              "journal_begin_prepare returned false on a well-formed group");

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(replayed,                   "JVG_W0_what_the_writer_wrote_replays",
              "the reader refused a log this build's own writer produced -- the"
              " writer and the reader disagree about TBJ2");
        check(read_mark(dbf) == "AFTER",  "JVG_W0_the_replay_reached_the_row",
              "MARK is '" + read_mark(dbf) + "', expected 'AFTER'");
        check(!present,                   "JVG_W0_a_replayed_log_is_removed",
              "the log survived a successful replay");
    }

    // ---- W1: the header was promoted, and nothing else was trampled --------
    // The promotion is a one-byte overwrite at offset 3 followed by a seek to
    // end. Byte 3 is asserted directly because that seek is the single most
    // fragile line in the writer, and the TABLE NAME is asserted because a
    // wrong offset would silently eat it and still leave a log that parses.
    {
        const int area0 = 0;
        const fs::path dbf = root / "W1.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: W1 fixture could not be built (" << err << ")\n";
            return 1;
        }

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::journal_note_buffer_on(area0, dbf.string());
        const bool prepared = dottalk::table::journal_begin_prepare(
            area0, "testhost:1234:5678#W1", 3);
        dottalk::table::clear_journal_state(area0);

        std::ifstream in(dbf.string() + ".tbj", std::ios::binary);
        std::string header, body, line;
        std::getline(in, header);
        while (std::getline(in, line)) body += line + "\n";
        in.close();

        check(prepared && header.rfind("TBJ2 ", 0) == 0,
              "JVG_W1_the_header_was_promoted_to_TBJ2",
              "header is '" + header + "', expected it to start 'TBJ2 '");
        check(header.find(dbf.filename().string()) != std::string::npos,
              "JVG_W1_the_promotion_left_the_table_name_intact",
              "header is '" + header + "' -- the seek overwrote more than the"
              " version digit");
        check(body.find("P testhost:1234:5678#W1 3\n") != std::string::npos,
              "JVG_W1_the_prepare_record_is_well_formed",
              "no 'P <key> <members>' record found; body was:\n" + body);

        fs::remove(dbf.string() + ".tbj", ec);
    }

    // ---- W2: A PLAIN COMMIT STILL WRITES TBJ1 ------------------------------
    // THE NEGATIVE ARM, and the whole argument for promoting per log instead of
    // moving kJournalVersionWritten. If an ordinary single-table commit starts
    // stamping TBJ2, every build that predates this lane refuses a log it could
    // have replayed perfectly, and keeps it forever. Nothing else in this file
    // would notice, because every other arm here is about logs that DO carry a
    // P record.
    {
        const int area0 = 0;
        const fs::path dbf = root / "W2.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: W2 fixture could not be built (" << err << ")\n";
            return 1;
        }

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::journal_note_buffer_on(area0, dbf.string());
        dottalk::table::journal_begin_commit(area0);
        dottalk::table::clear_journal_state(area0);

        std::ifstream in(dbf.string() + ".tbj", std::ios::binary);
        std::string header;
        std::getline(in, header);
        in.close();

        check(header.rfind("TBJ1 ", 0) == 0,
              "JVG_W2_an_ungrouped_commit_still_writes_TBJ1",
              "header is '" + header + "' -- a plain commit is stamping a"
              " version older builds refuse, for a record it does not contain");

        fs::remove(dbf.string() + ".tbj", ec);
    }

    // ---- W3: a key with whitespace is refused, and writes NOTHING ----------
    // The reader recovers the key with `is >> prepare_key`, so a key containing
    // a space reads back as its own PREFIX -- a different, almost certainly
    // absent, group -- and presumed abort then discards a committed
    // transaction with nothing to detect it. It is the one field in the record
    // whose corruption is invisible, so the writer refuses rather than encodes.
    //
    // The second arm matters as much as the first: a refusal that had already
    // promoted the header would leave a TBJ2 log with no P record in it.
    {
        const int area0 = 0;
        const fs::path dbf = root / "W3.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: W3 fixture could not be built (" << err << ")\n";
            return 1;
        }

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::journal_note_buffer_on(area0, dbf.string());
        const bool refused_space =
            !dottalk::table::journal_begin_prepare(area0, "host:1 2:3#1", 1);
        const bool refused_empty =
            !dottalk::table::journal_begin_prepare(area0, "", 1);
        const bool refused_members =
            !dottalk::table::journal_begin_prepare(area0, "testhost:1:1#W3", 0);
        dottalk::table::clear_journal_state(area0);

        std::ifstream in(dbf.string() + ".tbj", std::ios::binary);
        std::string header, body, line;
        std::getline(in, header);
        while (std::getline(in, line)) body += line + "\n";
        in.close();

        check(refused_space,   "JVG_W3_a_key_with_whitespace_is_refused",
              "a key containing a space was written -- recovery would read its"
              " prefix and discard a committed group");
        check(refused_empty,   "JVG_W3_an_empty_key_is_refused",
              "an empty group key was accepted");
        check(refused_members, "JVG_W3_a_zero_member_count_is_refused",
              "members=0 was accepted; the reader treats it as malformed");
        check(header.rfind("TBJ1 ", 0) == 0 && body.find("P ") == std::string::npos,
              "JVG_W3_a_refused_prepare_wrote_nothing_at_all",
              "header is '" + header + "' and body was:\n" + body
              + "-- a refusal promoted the header or left a partial record");

        fs::remove(dbf.string() + ".tbj", ec);
    }

    dottalk::table::set_persistence_mode(
        0, dottalk::table::BufferPersistenceMode::RamOnly);

    // ======================================================================
    // THE D LANE -- THE JOURNAL THAT MUST SURVIVE ITS OWN TEARDOWN
    //
    // AIF-160, 2026-09-11. Every other arm in this file asks what RECOVERY
    // does. These ask what happens BEFORE recovery ever runs, in the window
    // this lane created and nothing else in the tree had: a group has been
    // DECIDED and a member has not finished APPLYING.
    //
    // That member keeps its journal on purpose. The decision row exists, the P
    // record is on the platter, and the next USE replays it. But every teardown
    // path in the tree -- release_sql_transaction walking its enlistments,
    // commit_group's own abort, cmd_ROLLBACK's shared body -- reaches
    // journal_note_rollback, and journal_note_rollback std::removes that file.
    // A committed transaction, a decision row saying so, and its only copy of
    // the redo deleted by cleanup.
    //
    // BufferJournalInfo::decided is the guard, and until these arms existed
    // NOTHING WOULD HAVE GONE RED IF IT WERE DELETED. Every SQLSEL arm, every
    // ctest target and the whole P and W lane stayed green with the protection
    // in place and would have stayed green with it removed, because no fixture
    // ever asked a decided journal to roll back.
    //
    // D0 IS THE DETECTOR AND IT IS NOT A FORMALITY. D1 and D2 assert that a
    // file SURVIVES. A journal_note_rollback that had quietly stopped deleting
    // anything at all would satisfy both while measuring nothing. D0 is the
    // same sequence with the single difference that the group was never
    // decided, and it REQUIRES the deletion.
    // ======================================================================

    // ---- D0: the detector. Not decided -> rollback deletes, as it always has
    {
        const int area0 = 0;
        const fs::path dbf = root / "D0.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: D0 fixture could not be built (" << err << ")\n";
            return 1;
        }

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        if (!dottalk::table::journal_note_buffer_on(area0, dbf.string())) {
            std::cerr << "FAIL: D0 could not open a journal\n";
            return 1;
        }
        dottalk::table::ChangeEntry entry;
        entry.recno       = 1;
        entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        entry.priority    = 1;
        entry.new_values[2] = "AFTER   ";
        dottalk::table::journal_note_change(area0, entry);
        dottalk::table::journal_begin_prepare(area0, "testhost:1234:5678#D0", 1);

        // PREPARED BUT NOT DECIDED. Nothing has told this journal that a group
        // row names it, so it is still this transaction's to discard.
        const bool rolled = dottalk::table::journal_note_rollback(area0);
        const bool gone   = !fs::exists(dbf.string() + ".tbj");

        check(rolled, "JVG_D0_an_undecided_journal_rolls_back",
              "journal_note_rollback refused a journal no group had decided --"
              " the guard is firing on everything and D1/D2 measure nothing");
        check(gone,   "JVG_D0_and_the_log_is_deleted",
              "the log survived a rollback that reported success");
    }

    // ---- D1: decided -> rollback REFUSES, and changes nothing --------------
    {
        const int area0 = 0;
        const fs::path dbf = root / "D1.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: D1 fixture could not be built (" << err << ")\n";
            return 1;
        }

        const std::string key = "testhost:1234:5678#D1";
        std::string derr;
        if (!dottalk::group::decide_committed(key, 1, &derr)) {
            std::cerr << "FAIL: D1 fixture could not decide the group (" << derr << ")\n";
            return 1;
        }

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        if (!dottalk::table::journal_note_buffer_on(area0, dbf.string())) {
            std::cerr << "FAIL: D1 could not open a journal\n";
            return 1;
        }
        dottalk::table::ChangeEntry entry;
        entry.recno       = 1;
        entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        entry.priority    = 1;
        entry.new_values[2] = "AFTER   ";
        dottalk::table::journal_note_change(area0, entry);
        dottalk::table::journal_begin_prepare(area0, key, 1);

        // THE DECISION LANDED. From here the journal is not this transaction's
        // to delete -- it belongs to the group row.
        const bool marked = dottalk::table::journal_note_decided(area0);
        const bool rolled = dottalk::table::journal_note_rollback(area0);
        const bool still  = fs::exists(dbf.string() + ".tbj");

        check(marked && !rolled, "JVG_D1_a_decided_journal_refuses_rollback",
              "journal_note_rollback accepted a journal the group had already"
              " decided");
        check(still,             "JVG_D1_the_decided_log_was_preserved",
              "THE LOG WAS DELETED -- a committed transaction's only copy of its"
              " redo was removed by the teardown path");

        // Close the handle without touching the file, the way a process exit
        // would, so D2 can read what a crash would have left.
        dottalk::table::clear_journal_state(area0);
    }

    // ---- D2: and the surviving log REPLAYS -- the point of keeping it ------
    // Preserving a file is worth nothing if recovery cannot finish the
    // transaction from it. D1 proves the teardown did not delete it; this
    // proves what was kept is the thing that makes the member whole.
    {
        const fs::path dbf = root / "D1.dbf";
        bool present = true;
        const bool replayed = recover(dbf, present);

        check(replayed,                  "JVG_D2_the_preserved_log_replays",
              "the journal the guard saved did not replay -- keeping it bought"
              " nothing");
        check(read_mark(dbf) == "AFTER", "JVG_D2_the_replay_completed_the_member",
              "MARK is '" + read_mark(dbf) + "', expected 'AFTER'");
    }

    // ---- D3: one P record per log, refused rather than obeyed --------------
    // A second prepare would write a second P. The reader refuses a log naming
    // two groups -- correctly, since choosing between group keys is guessing --
    // and PRESERVES it, so obeying a second call produces a journal that can
    // never replay and never goes away. A second C marker is harmless; a second
    // P is terminal, which is why the guard is on prepare and not on commit.
    {
        const int area0 = 0;
        const fs::path dbf = root / "D3.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: D3 fixture could not be built (" << err << ")\n";
            return 1;
        }

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::journal_note_buffer_on(area0, dbf.string());
        const bool first  =
            dottalk::table::journal_begin_prepare(area0, "testhost:1234:5678#D3a", 1);
        const bool second =
            dottalk::table::journal_begin_prepare(area0, "testhost:1234:5678#D3b", 1);
        dottalk::table::clear_journal_state(area0);

        std::ifstream in(dbf.string() + ".tbj", std::ios::binary);
        std::string body, line;
        std::size_t p_records = 0;
        while (std::getline(in, line)) {
            if (line.rfind("P ", 0) == 0) ++p_records;
            body += line + "\n";
        }
        in.close();

        check(first && !second, "JVG_D3_a_second_prepare_is_refused",
              "journal_begin_prepare accepted a second group for one journal");
        check(p_records == 1,   "JVG_D3_the_log_carries_exactly_one_P",
              "the log holds " + std::to_string(p_records) + " P record(s);"
              " body was:\n" + body);

        fs::remove(dbf.string() + ".tbj", ec);
    }

    // ======================================================================
    // AIF-169 P3b -- THE NULL TOKEN (TBJ3) AND ONE INSERT KEY, ONE ROW
    // ======================================================================

    // ---- N0: the detector. A TBJ3 log carrying `2:~` replays as NULL. -------
    {
        const fs::path dbf = root / "N0.dbf";
        std::string err;
        if (!make_null_table(dbf, err) || !seed_null_row(dbf, false)) {
            std::cerr << "FAIL: N0 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj", "TBJ3 N0\nU 1 1 S 2:~\nC 1\n");
        bool present = true;
        const bool replayed = recover(dbf, present);
        check(replayed,                              "JVG_N0_a_TBJ3_null_log_replays",
              "a TBJ3 log carrying a NULL token did not replay -- N1-N6 are blind");
        check(read_mark_or_null(dbf) == "NULL",      "JVG_N0_the_replay_set_the_null_bit",
              "MARK reads '" + read_mark_or_null(dbf) + "', expected NULL");
        check(!present,                              "JVG_N0_a_replayed_log_is_removed",
              "the log survived a successful replay");
    }

    // ---- N1: a NULL token under a TBJ1 or TBJ2 header. Refuse, and KEEP. ----
    // A TBJ2-only build would decode the `~` pair as bad hex and SKIP it,
    // replaying the row with the NULL missing; the header is what stops it.
    for (const char* hdr : {"TBJ1 N1", "TBJ2 N1"}) {
        const fs::path dbf = root / "N1.dbf";
        fs::remove(dbf, ec);
        fs::remove(dbf.string() + ".tbj", ec);
        std::string err;
        if (!make_null_table(dbf, err) || !seed_null_row(dbf, false)) {
            std::cerr << "FAIL: N1 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj", std::string(hdr) + "\nU 1 1 S 2:~\nC 1\n");
        bool present = false;
        const bool replayed = recover(dbf, present);
        const std::string tag = std::string(hdr).substr(0, 4);
        check(!replayed && read_mark_or_null(dbf) == "BEFORE" && present,
              "JVG_N1_a_null_token_under_" + tag + "_is_refused_and_kept",
              "replayed=" + std::to_string(replayed) + " MARK='" + read_mark_or_null(dbf)
              + "' present=" + std::to_string(present));
    }

    // ---- N2: a VALUE replayed over a NULL cell clears the bit ---------------
    // The pre-existing defect: replay used DbArea::set(), which never touches
    // the null bit, so a committed value over a NULL cell read back as NULL.
    {
        const fs::path dbf = root / "N2.dbf";
        std::string err;
        if (!make_null_table(dbf, err) || !seed_null_row(dbf, true)) {
            std::cerr << "FAIL: N2 fixture could not be built (" << err << ")\n";
            return 1;
        }
        check(read_mark_or_null(dbf) == "NULL",      "JVG_N2_the_seed_row_is_null",
              "the fixture's MARK is '" + read_mark_or_null(dbf) + "', expected NULL");
        write_text(dbf.string() + ".tbj", forged_log("TBJ1 N2"));
        bool present = true;
        recover(dbf, present);
        check(read_mark_or_null(dbf) == "AFTER",     "JVG_N2_a_value_over_null_clears_the_bit",
              "MARK reads '" + read_mark_or_null(dbf) + "', expected AFTER (not NULL)");
    }

    // ---- N3: the writer promotes to TBJ3 on the first NULL, not before ------
    {
        const int area0 = 0;
        const fs::path dbf = root / "N3.dbf";
        std::string err;
        if (!make_null_table(dbf, err) || !seed_null_row(dbf, false)) {
            std::cerr << "FAIL: N3 fixture could not be built (" << err << ")\n";
            return 1;
        }
        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::journal_note_buffer_on(area0, dbf.string());

        dottalk::table::ChangeEntry value_entry;
        value_entry.recno = 1; value_entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        value_entry.priority = 1; value_entry.new_values[1] = "1";
        dottalk::table::journal_note_change(area0, value_entry);
        std::fflush(nullptr);
        const std::string before = first_line_of(dbf.string() + ".tbj");

        dottalk::table::ChangeEntry null_entry;
        null_entry.recno = 1; null_entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        null_entry.priority = 1; null_entry.new_values[2] = "";
        null_entry.null_fields.insert(2);
        const bool noted = dottalk::table::journal_note_change(area0, null_entry);
        const bool committed = dottalk::table::journal_begin_commit(area0);
        dottalk::table::clear_journal_state(area0);

        std::string body;
        const std::string after = first_line_of(dbf.string() + ".tbj", &body);
        check(before.rfind("TBJ1 ", 0) == 0,  "JVG_N3_a_value_only_log_stays_TBJ1",
              "header after a value record is '" + before + "'");
        check(noted && committed && after.rfind("TBJ3 ", 0) == 0,
              "JVG_N3_the_first_null_promotes_to_TBJ3",
              "header is '" + after + "', expected 'TBJ3 '");
        check(body.find(" 2:~\n") != std::string::npos, "JVG_N3_the_null_token_is_written",
              "no ' 2:~' pair found; body was:\n" + body);

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(replayed && read_mark_or_null(dbf) == "NULL",
              "JVG_N3_what_the_writer_wrote_replays_as_null",
              "replayed=" + std::to_string(replayed) + " MARK='" + read_mark_or_null(dbf) + "'");
    }

    // ---- N4: a P record never DEMOTES a TBJ3 log ----------------------------
    {
        const int area0 = 0;
        const fs::path dbf = root / "N4.dbf";
        std::string err;
        if (!make_null_table(dbf, err) || !seed_null_row(dbf, false)) {
            std::cerr << "FAIL: N4 fixture could not be built (" << err << ")\n";
            return 1;
        }
        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::journal_note_buffer_on(area0, dbf.string());
        dottalk::table::ChangeEntry null_entry;
        null_entry.recno = 1; null_entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        null_entry.priority = 1; null_entry.new_values[2] = "";
        null_entry.null_fields.insert(2);
        dottalk::table::journal_note_change(area0, null_entry);
        const bool prepared =
            dottalk::table::journal_begin_prepare(area0, "testhost:1234:5678#N4", 1);
        dottalk::table::clear_journal_state(area0);
        const std::string header = first_line_of(dbf.string() + ".tbj");
        check(prepared && header.rfind("TBJ3 ", 0) == 0,
              "JVG_N4_a_prepare_keeps_a_TBJ3_log_at_TBJ3",
              "header is '" + header + "' -- the P record demoted a log that carries"
              " NULL tokens");
        fs::remove(dbf.string() + ".tbj", ec);
    }

    // ---- N5: one insert key, one row ----------------------------------------
    // SQLSEL INSERT journals one I line per column under the same buffer key.
    // The replay used to append once per line.
    {
        const fs::path dbf = root / "N5.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: N5 fixture could not be built (" << err << ")\n";
            return 1;
        }
        write_text(dbf.string() + ".tbj",
                   "TBJ1 N5\nI 9 1 S 1:" + hex_of("7") + "\nI 9 1 S 2:" + hex_of("ROW2") +
                   "\nC 2\n");
        bool present = true;
        recover(dbf, present);
        xbase::DbArea a;
        std::string id, mark;
        if (open_area(a, dbf) && a.gotoRec64(2) && a.readCurrent()) {
            id = a.get(1); mark = a.get(2);
        }
        if (a.isOpen()) a.close();
        check(row_count(dbf) == 2, "JVG_N5_two_I_lines_for_one_key_append_one_row",
              "the table has " + std::to_string(row_count(dbf)) + " rows, expected 2");
        check(id.find('7') != std::string::npos && mark.rfind("ROW2", 0) == 0,
              "JVG_N5_both_columns_land_on_that_row",
              "row 2 reads ID='" + id + "' MARK='" + mark + "'");
    }

    // ---- N6: a U for an inserted key lands on the appended row --------------
    {
        const fs::path dbf = root / "N6.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: N6 fixture could not be built (" << err << ")\n";
            return 1;
        }
        // Key 1 collides on purpose with the live seed row's recno: the U
        // must follow the INSERT it names, not the address its number spells.
        write_text(dbf.string() + ".tbj",
                   "TBJ1 N6\nI 1 1 S 2:" + hex_of("NEW") + "\nU 1 2 S 2:" + hex_of("NEWER") +
                   "\nC 2\n");
        bool present = true;
        recover(dbf, present);
        check(row_count(dbf) == 2 && read_mark(dbf) == "BEFORE",
              "JVG_N6_the_update_did_not_touch_the_live_row",
              "rows=" + std::to_string(row_count(dbf)) + " row 1 MARK='" + read_mark(dbf) + "'");
        check(read_mark_or_null(dbf, 2).rfind("NEWER", 0) == 0,
              "JVG_N6_the_update_followed_its_insert",
              "row 2 MARK='" + read_mark_or_null(dbf, 2) + "', expected NEWER");
    }

    // ======================================================================
    // AIF-178 M1: WHOSE LOG IS THIS?
    //
    // A journal now carries an owner lock, <dbf>.tbj.lock, taken when the
    // transaction opens its log and given back when the log is removed or
    // abandoned to recovery. Recovery takes the same lock before it reads, so
    // it never discards or replays a log whose writer is alive. And a new
    // transaction refuses to truncate a log that still holds a commit marker.
    //
    // A FOREIGN LIVE OWNER is forged with new_owner(): a token distinct from
    // this process's own, carrying this process's pid, so the stale rule
    // finds it alive. That is exactly what another session looks like.
    // ======================================================================

    // ---- L0: the detector. The lock comes and goes with the transaction ---
    {
        const int area0 = 0;
        const fs::path dbf = root / "L0.dbf";
        const std::string log = dbf.string() + ".tbj";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: L0 fixture could not be built (" << err << ")\n";
            return 1;
        }
        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        const bool opened = dottalk::table::journal_note_buffer_on(area0, dbf.string());
        check(opened && fs::exists(log + ".lock"), "JVG_L0_buffer_on_takes_the_owner_lock",
              "opened=" + std::string(opened ? "yes" : "no") + ", lock present="
              + (fs::exists(log + ".lock") ? "yes" : "no"));
        dottalk::table::journal_note_rollback(area0);
        check(!fs::exists(log) && !fs::exists(log + ".lock"),
              "JVG_L0_rollback_removes_the_log_and_the_lock",
              "log present=" + std::string(fs::exists(log) ? "yes" : "no") + ", lock present="
              + (fs::exists(log + ".lock") ? "yes" : "no"));
    }

    // ---- L1: another session's live log is not ours to write or remove ----
    {
        const int area0 = 0;
        const fs::path dbf = root / "L1.dbf";
        const std::string log = dbf.string() + ".tbj";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: L1 fixture could not be built (" << err << ")\n";
            return 1;
        }
        // The other session's open, uncommitted transaction.
        const std::string theirs = "TBJ1 L1\nU 1 1 S 2:" + hex_of("THEIRS  ") + "\n";
        write_text(log, theirs);
        const xbase::locks::Owner other = xbase::locks::new_owner();
        std::string lerr;
        if (!xbase::locks::try_lock_path(log + ".lock", other, &lerr)) {
            std::cerr << "FAIL: L1 could not forge the foreign lock (" << lerr << ")\n";
            return 1;
        }

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::JournalOpenRefusal refusal;
        const bool opened = dottalk::table::journal_note_buffer_on(area0, dbf.string(), &refusal);
        const auto diagnostic = sqlsel::journal_open_diagnostic(refusal);
        check(refusal.cause == dottalk::table::JournalOpenCause::ForeignOwner &&
              diagnostic && diagnostic->text == refusal.reason && !refusal.reason.empty() &&
              std::string(diagnostic->sqlstate()) == "40001",
              "JVG_WM1_L1_structured_refusal", "wrong cause, reason or SQLSTATE");
        check(!opened, "JVG_L1_buffer_on_refuses_a_log_another_session_owns",
              "journal_note_buffer_on opened a log a live foreign owner holds");

        dottalk::table::ChangeEntry entry;
        entry.recno = 1; entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        entry.priority = 1; entry.new_values[2] = "MINE    ";
        check(!dottalk::table::journal_note_change(area0, entry),
              "JVG_L1_a_refused_open_stays_refused_for_changes",
              "journal_note_change retried the open and journaled a partial transaction");
        check(!dottalk::table::journal_begin_commit(area0),
              "JVG_L1_a_refused_open_refuses_commit",
              "journal_begin_commit let COMMIT proceed with no write-ahead log");
        dottalk::table::journal_note_rollback(area0);
        check(slurp(log) == theirs, "JVG_L1_teardown_did_not_touch_their_log",
              "the foreign log was removed or rewritten; it now reads '" + slurp(log) + "'");
        dottalk::table::clear_journal_state(area0);

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed && present, "JVG_L1_recovery_skips_a_live_foreign_log",
              "replayed=" + std::string(replayed ? "yes" : "no") + ", log present="
              + (present ? "yes" : "no"));
        check(read_mark(dbf) == "BEFORE", "JVG_L1_the_row_was_not_touched",
              "MARK is '" + read_mark(dbf) + "', expected 'BEFORE'");

        (void)xbase::locks::unlock_path(log + ".lock", other, &lerr);
        present = true;
        (void)recover(dbf, present);
        check(!present && !fs::exists(log + ".lock"),
              "JVG_L1_once_the_owner_is_gone_recovery_proceeds",
              "the uncommitted log survived recovery after its owner released it");
    }

    // ---- L2: a KEPT committed log is not truncated by the next transaction -
    // This is the bound AIF-161 left open in cmd_commit.cpp: a log kept
    // because the table sync failed was eaten by the next buffer-on's "wb".
    {
        const int area0 = 0;
        const fs::path dbf = root / "L2.dbf";
        const std::string log = dbf.string() + ".tbj";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: L2 fixture could not be built (" << err << ")\n";
            return 1;
        }
        const std::string kept = forged_log("TBJ1 L2");
        write_text(log, kept);

        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::JournalOpenRefusal refusal;
        const bool opened = dottalk::table::journal_note_buffer_on(area0, dbf.string(), &refusal);
        const auto diagnostic = sqlsel::journal_open_diagnostic(refusal);
        check(refusal.cause == dottalk::table::JournalOpenCause::UnrecoveredCommit &&
              diagnostic && diagnostic->text == refusal.reason && !refusal.reason.empty() &&
              std::string(diagnostic->sqlstate()) == "HY000",
              "JVG_WM1_L2_structured_refusal", "wrong cause, reason or SQLSTATE");
        check(!opened, "JVG_L2_buffer_on_refuses_over_a_committed_log",
              "journal_note_buffer_on opened a log that still holds a C marker");
        check(slurp(log) == kept, "JVG_L2_the_committed_log_is_intact",
              "the kept log now reads '" + slurp(log) + "'");
        check(!fs::exists(log + ".lock"), "JVG_L2_the_refusal_left_no_lock_behind",
              "a refused open kept the owner lock, which would block recovery");
        dottalk::table::journal_note_rollback(area0);
        dottalk::table::clear_journal_state(area0);

        bool present = true;
        const bool replayed = recover(dbf, present);
        check(replayed && read_mark(dbf) == "AFTER", "JVG_L2_and_the_kept_log_still_replays",
              "replayed=" + std::string(replayed ? "yes" : "no") + ", MARK='"
              + read_mark(dbf) + "'");
    }

    // ---- L3: two areas of ONE session on one table ------------------------
    // Both share this process's owner token, so the lock alone would let the
    // second one in -- and its "wb" would truncate the first one's log.
    {
        const fs::path dbf = root / "L3.dbf";
        const std::string log = dbf.string() + ".tbj";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: L3 fixture could not be built (" << err << ")\n";
            return 1;
        }
        dottalk::table::set_persistence_mode(
            0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::set_persistence_mode(
            1, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::journal_note_buffer_on(0, dbf.string());
        dottalk::table::ChangeEntry entry;
        entry.recno = 1; entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        entry.priority = 1; entry.new_values[2] = "FIRST   ";
        dottalk::table::journal_note_change(0, entry);
        dottalk::table::JournalOpenRefusal refusal;
        const bool second = dottalk::table::journal_note_buffer_on(1, dbf.string(), &refusal);
        const auto diagnostic = sqlsel::journal_open_diagnostic(refusal);
        check(refusal.cause == dottalk::table::JournalOpenCause::SameProcessArea &&
              diagnostic && std::string(diagnostic->sqlstate()) == "40001",
              "JVG_WM1_L3_structured_refusal", "same-process contention lost");
        // The writer's stdio buffer is only pushed to disk at COMMIT (the C
        // marker and its durable sync), so commit area 0's log before reading
        // it back. Area 1 was refused before it touched the file.
        dottalk::table::journal_begin_commit(0);
        std::string body;
        first_line_of(log, &body);
        check(!second, "JVG_L3_a_second_area_is_refused",
              "area 1 opened the log area 0 is writing");
        check(body.find("U 1 1 S 2:" + hex_of("FIRST   ")) != std::string::npos,
              "JVG_L3_the_first_areas_record_survived",
              "area 0's record is gone; body was:\n" + body);
        dottalk::table::journal_note_rollback(1);
        dottalk::table::clear_journal_state(1);
        check(fs::exists(log), "JVG_L3_the_second_areas_teardown_left_it_alone",
              "area 1's rollback removed area 0's log");
        dottalk::table::journal_note_commit(0);
    }

    // ---- L4: the lazy reopen after a COMMIT finds the table's own log -----
    // Before the resolver it fell back to a cwd-relative "area<N>.tbj" that
    // recovery at USE never looks for.
    {
        const int area0 = 0;
        const fs::path dbf = root / "L4.dbf";
        const std::string log = dbf.string() + ".tbj";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: L4 fixture could not be built (" << err << ")\n";
            return 1;
        }
        g_resolved_table = dbf.string();
        dottalk::table::set_area_file_resolver(&resolve_for_test);
        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::clear_journal_state(area0);
        const bool opened = dottalk::table::journal_note_buffer_on(area0, std::string{});
        dottalk::table::journal_begin_commit(area0);   // flush the header to disk
        check(opened && fs::exists(log), "JVG_L4_the_lazy_open_uses_the_tables_sidecar",
              "opened=" + std::string(opened ? "yes" : "no") + ", " + log + " present="
              + (fs::exists(log) ? "yes" : "no"));
        check(first_line_of(log).find(dbf.string()) != std::string::npos,
              "JVG_L4_and_names_the_table_in_its_header",
              "header is '" + first_line_of(log) + "'");
        dottalk::table::journal_note_commit(area0);
        dottalk::table::set_area_file_resolver(nullptr);
        g_resolved_table.clear();
    }

    // ---- L5: recovery does not replay a log this session is still writing -
    {
        const int area0 = 0;
        const fs::path dbf = root / "L5.dbf";
        const std::string log = dbf.string() + ".tbj";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: L5 fixture could not be built (" << err << ")\n";
            return 1;
        }
        dottalk::table::set_persistence_mode(
            area0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::journal_note_buffer_on(area0, dbf.string());
        dottalk::table::ChangeEntry entry;
        entry.recno = 1; entry.dirty_flags = dottalk::table::CHANGE_UPDATE;
        entry.priority = 1; entry.new_values[2] = "AFTER   ";
        dottalk::table::journal_note_change(area0, entry);
        dottalk::table::journal_begin_commit(area0);   // C is on disk, apply not done

        bool present = false;
        const bool replayed = recover(dbf, present);
        check(!replayed && present, "JVG_L5_recovery_skips_this_sessions_open_log",
              "replayed=" + std::string(replayed ? "yes" : "no") + ", log present="
              + (present ? "yes" : "no"));
        check(read_mark(dbf) == "BEFORE", "JVG_L5_the_row_was_left_to_the_writer",
              "MARK is '" + read_mark(dbf) + "' -- recovery applied a live transaction");
        dottalk::table::journal_note_commit(area0);
        check(!fs::exists(log) && !fs::exists(log + ".lock"),
              "JVG_L5_the_writers_commit_still_cleans_up",
              "log or lock survived journal_note_commit");
    }

    // ---- R0: AIF-178 F-1. RECALL goes through the engine ------------------
    {
        const fs::path dbf = root / "R0.dbf";
        std::string err;
        if (!make_table(dbf, err) || !seed_row(dbf)) {
            std::cerr << "FAIL: R0 fixture could not be built (" << err << ")\n";
            return 1;
        }
        bool deleted_then = false, recalled = false, deleted_after = true;
        {
            xbase::DbArea a;
            if (open_area(a, dbf) && a.gotoRec64(1) && a.readCurrent() && a.deleteCurrent()) {
                deleted_then = a.isDeleted();
                recalled = a.recallCurrent();
            }
            if (a.isOpen()) a.close();
        }
        {
            xbase::DbArea a;
            if (open_area(a, dbf) && a.gotoRec64(1) && a.readCurrent()) {
                deleted_after = a.isDeleted();
            }
            if (a.isOpen()) a.close();
        }
        check(deleted_then && recalled && !deleted_after && read_mark(dbf) == "BEFORE",
              "JVG_R0_recallCurrent_clears_the_flag_on_disk",
              "deleted_then=" + std::string(deleted_then ? "yes" : "no") + " recalled="
              + (recalled ? "yes" : "no") + " deleted_after=" + (deleted_after ? "yes" : "no")
              + " MARK='" + read_mark(dbf) + "'");
    }

    // WM-1 R2: a separate live process must keep both files byte-identical.
    {
        const fs::path dbf = root / "WM1_process.dbf";
        std::string error;
        if (!make_table(dbf, error) || !seed_row(dbf)) return 1;
        const std::string log = dbf.string() + ".tbj";
        const std::string journal = "TBJ1 WM1_process\n";
        write_text(log, journal);
        const std::string before = slurp(dbf);
        JournalLockChild child;
        const bool started = child.start(fs::absolute(argv[0]).string(), log);
        const bool ready = started && wait_for_path(log + ".ready");
        check(ready, "JVG_WM1_second_process_ready", "child did not acquire journal lock");
        dottalk::table::set_persistence_mode(0, dottalk::table::BufferPersistenceMode::RamJournal);
        dottalk::table::JournalOpenRefusal refusal;
        const bool opened = ready && dottalk::table::journal_note_buffer_on(0, dbf.string(), &refusal);
        const auto diagnostic = sqlsel::journal_open_diagnostic(refusal);
        check(ready && !opened && refusal.cause == dottalk::table::JournalOpenCause::ForeignOwner &&
              diagnostic && std::string(diagnostic->sqlstate()) == "40001",
              "JVG_WM1_second_process_40001", refusal.reason);
        dottalk::table::journal_note_rollback(0);
        dottalk::table::clear_journal_state(0);
        check(ready && slurp(dbf) == before && slurp(log) == journal && fs::exists(log + ".lock"),
              "JVG_WM1_second_process_bytes_unchanged", "DBF, journal or foreign lock changed");
        write_text(log + ".release", "release");
        check(started && child.finish(), "JVG_WM1_second_process_exits", "child failed to release cleanly");
    }

    // WM-1: real filesystem failures, plus reset of caller-owned results.
    {
        using namespace dottalk::table;
        using xbase::locks::PathLockFailure;
        const auto owner = xbase::locks::current_owner();
        PathLockFailure failure = PathLockFailure::Contended;
        std::string error;
        check(!xbase::locks::try_lock_path("", owner, &error, &failure) &&
              failure == PathLockFailure::Io, "JVG_WM1_empty_path_is_io", error);
        const std::string missing = (root / "absent" / "test.dbf").string();
        check(!xbase::locks::try_lock_path(missing + ".tbj.lock", owner, &error, &failure) &&
              failure == PathLockFailure::Io, "JVG_WM1_missing_parent_is_io", error);
        JournalOpenRefusal refusal;
        set_persistence_mode(0, BufferPersistenceMode::RamJournal);
        const bool opened = journal_note_buffer_on(0, missing, &refusal);
        const auto diagnostic = sqlsel::journal_open_diagnostic(refusal);
        check(!opened && refusal.cause == JournalOpenCause::Io && diagnostic &&
              std::string(diagnostic->sqlstate()) == "HY000" &&
              diagnostic->text.find("Another session") == std::string::npos,
              "JVG_WM1_lock_io_is_not_contention", refusal.reason);
        clear_journal_state(0);
        // A directory at the journal pathname allows its lock to be created
        // but makes fopen(wb) fail, distinguishing it from lock creation I/O.
        const std::string dbf = (root / "WM1.dbf").string();
        fs::create_directory(dbf + ".tbj");
        check(!journal_note_buffer_on(0, dbf, &refusal) &&
              refusal.cause == JournalOpenCause::Io && !refusal.reason.empty() &&
              !fs::exists(dbf + ".tbj.lock"),
              "JVG_WM1_fopen_io_releases_lock", refusal.reason);
        clear_journal_state(0);
        set_persistence_mode(0, BufferPersistenceMode::RamOnly);
        check(journal_note_buffer_on(0, dbf, &refusal) &&
              refusal.cause == JournalOpenCause::None && refusal.reason.empty() &&
              !sqlsel::journal_open_diagnostic(refusal),
              "JVG_WM1_noop_clears_refusal", "stale refusal on no-op success");
        const std::string lock = (root / "WM1.lock").string();
        check(xbase::locks::try_lock_path(lock, owner, &error, &failure) &&
              failure == PathLockFailure::None,
              "JVG_WM1_lock_success_clears_failure", error);
        failure = PathLockFailure::Io;
        check(xbase::locks::try_lock_path(lock, owner, &error, &failure) &&
              failure == PathLockFailure::None,
              "JVG_WM1_reentrant_clears_failure", error);
        (void)xbase::locks::unlock_path(lock, owner);
        fs::create_directory(lock);
        check(!xbase::locks::try_lock_path(lock, owner, &error, &failure) &&
              failure == PathLockFailure::Io && fs::is_directory(lock),
              "JVG_WM1_lock_read_io", "unreadable lock was removed or reported as contention");
        fs::remove(lock);
        write_text(lock, "malformed owner\n");
        check(!xbase::locks::try_lock_path(lock, owner, &error, &failure) &&
              failure == PathLockFailure::Contended && slurp(lock) == "malformed owner\n",
              "JVG_WM1_malformed_owner_preserved", "unknown owner was reclaimed or misclassified");
        const std::string success_dbf = (root / "WM1_success.dbf").string();
        set_persistence_mode(0, BufferPersistenceMode::RamJournal);
        refusal = {JournalOpenCause::Io, "stale"};
        check(journal_note_buffer_on(0, success_dbf, &refusal) &&
              refusal.cause == JournalOpenCause::None && refusal.reason.empty(),
              "JVG_WM1_open_success_clears_refusal", "stale refusal after real journal open");
        journal_note_rollback(0);
    }

    // WM-1 owner ruling 2026-12-04: a lock released by its owner between our
    // exists check and our open is contention (40001, retry), never Io. A
    // second process churns the lock; every refusal we see must be Contended.
    // The race is timing-dependent, so the window is crossed many times, and
    // the test also requires that real contention was seen at least once.
    {
        using xbase::locks::PathLockFailure;
        const std::string log = (root / "WM1_churn.dbf.tbj").string();
        JournalLockChild child;
        const bool started = child.start(fs::absolute(argv[0]).string(), log,
                                         "--churn-journal-lock");
        const bool ready = started && wait_for_path(log + ".ready");
        int contended = 0, io = 0, acquired = 0;
        std::string last_io;
        const auto owner = xbase::locks::current_owner();
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        while (ready && std::chrono::steady_clock::now() < until) {
            std::string error;
            PathLockFailure failure = PathLockFailure::None;
            if (xbase::locks::try_lock_path(log + ".lock", owner, &error, &failure)) {
                ++acquired;
                // The child may be reading the sidecar at this instant, which makes the
                // delete fail; a lock left behind is ours, and the child cannot
                // release it, so it would exit nonzero (measured: 2 of 12 runs).
                for (int i = 0; i < 200 && !xbase::locks::unlock_path(log + ".lock", owner); ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            } else if (failure == PathLockFailure::Contended) {
                ++contended;
            } else {
                ++io;
                last_io = error;
            }
        }
        write_text(log + ".release", "release");
        check(ready && io == 0 && contended > 0, "JVG_WM1_vanished_lock_is_contention",
              "io=" + std::to_string(io) + " contended=" + std::to_string(contended)
              + " acquired=" + std::to_string(acquired) + " last_io='" + last_io + "'");
        check(started && child.finish(), "JVG_WM1_churn_child_exits",
              "churn child failed to release cleanly");
    }

    fs::remove_all(root, ec);

    if (g_checks != kDeclaredMarkers) {
        std::cerr << "FAIL: JVG_MARKER_COUNT -- ran " << g_checks
                  << " marker(s), this file declares " << kDeclaredMarkers
                  << ". An arm stopped running, or the declared total was not "
                     "updated when one was added.\n";
        ++g_failures;
    }

    std::cout << "JOURNAL VERSION GATE: " << (g_failures == 0 ? "PASS" : "FAIL")
              << " -- " << g_checks << " of " << kDeclaredMarkers
              << " marker(s), " << g_failures << " red.\n";
    return g_failures == 0 ? 0 : 1;
}
