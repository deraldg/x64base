// @dottalk.file v1
// subsystem: cli
// layer: core
// owns: the commit protocol -- prepare, write-ahead marker, apply -- for one area and for a group
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported
//
// WM-3e-2b (AIF-177). The body of COMMIT and GROUPCOMMIT, moved out of
// cmd_commit.cpp unchanged so the ODBC driver can compile it
// (cmake/X64baseSqlselCore.cmake). What it read from the shell is now an input:
// SET TALK and SET INDEXTXN arrive in CommitOptions, and its catalogue lines go
// through cli::coreout (include/cli/table_core_output.hpp), which the CLI points
// at cmdout so the console prints exactly what it did. Argument parsing, the
// work-area lookup and SET reads stay in cmd_commit.cpp. The design commentary
// below moved with the code it describes.
//
// The contract of COMMIT itself is at the top of cmd_commit.cpp.

#include "cli/foreign_keys.hpp"
#include "cli/key_index.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <thread>
#include <utility>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <cctype>
#include <cstdint>
#include <limits>
#include <tuple>
#include <vector>

#include "xbase.hpp"
#include "xbase_locks.hpp"
#include "cli/append_fence.hpp"
#include "cli/settings.hpp"        // SET COMMIT CHUNK (chunked COMMIT phase 1)
#include "xbase/trigger_hooks.hpp"   // AIF-087 M2b: BEFORE phase at commit entry
#include "xbase/durable.hpp"        // AIF-161: durable_sync before the log dies
#include "cli/group_log.hpp"        // AIF-160: one decision that spans N journals

#include <optional>                 // AIF-160: guards that outlive phase 1

#include "cli/table_core_output.hpp" // WM-3e-2b: catalogue lines without the shell
#include "cli/table_state.hpp"
#include "cli/table_row_locks.hpp"
#include "cli/new_row.hpp"       // AIF-184 RD1: DEFAULT and REQUIRED on a new row
#include "cli/row_key_plan.hpp"  // WM-11: the keys a new row is given
#include "cli/table_buffer.hpp"   // AIF-159: the verdict type this file fills in
#include "cli/order_state.hpp"
#include "memo/memo_manager.hpp"
#include "memo/memo_auto.hpp"        // AIF-178 M2: the bound memo backend, to sync it

#if DOTTALK_HAS_XINDEX
#if !defined(SQLSEL_CORE_ONLY)
// Legacy index rebuild commands. CDX/LMDB is not rebuilt by COMMIT.
// WM-8b: shell commands, so the core-only build (the ODBC driver) has none.
// It has no order state either, so nothing there reaches them.
void cmd_REINDEX(xbase::DbArea& A, std::istringstream& args);
void cmd_REBUILD(xbase::DbArea& A, std::istringstream& args);
#endif

// SET INDEXTXN (default ON since 2026-12-11): transactional in-COMMIT index maintenance.
#include "xindex/attach.hpp"          // xindex::ensure_manager
#include "xindex/index_manager.hpp"   // IndexManager::{isCdx,beginBulkWrite,commitBulkWrite,abortBulkWrite}
#include "xbase/index_hooks.hpp"      // xbase::index_hooks::{capture,apply_replace}
#if !defined(SQLSEL_CORE_ONLY)
#include "cli/order_hooks.hpp"        // orderhooks::reconcile_after_mutation
#endif
#endif
#include <cstdlib>   // WM-9: std::getenv, std::_Exit
#include <cstring>

// ---------------------------------------------------------------------------
// WM-9 (AIF-177, s10, s14 "Crash"): test-only fault points. Compiled only when
// X64BASE_TEST_CRASH_HOOKS is defined -- the ODBC inspection harness's build
// defines it; the CLI and the shipped driver do not, and there every call
// below is an empty inline. X64BASE_ODBC_TEST_CRASH_AT names one point:
//   prepare          before anything durable decides (a group: after every
//                    member's P record, before the decision row; one member:
//                    before its journal C marker)
//   decision         after the decision is durable (a group: the decision row;
//                    one member: the C marker), before any member applies
//   apply-1          after the first record of the first member is applied
//   chunk-before-checkpoint  chunked COMMIT: the first chunk is applied, nothing
//                    of it synced or claimed (recovery redoes it)
//   chunk-after-checkpoint   chunked COMMIT: the first K record is durable
//                    (recovery skips the chunk it covers)
//   fail-index-save  not a crash: the index save after the apply fails, so
//                    a decided commit does not finish (s7.3 rule 3)
// A crash is std::_Exit(86): no destructors, no stream flush, no lock release,
// which is what a killed process leaves behind.
namespace {
#if defined(X64BASE_TEST_CRASH_HOOKS)
bool test_point_armed(const char* name) {
    const char* at = std::getenv("X64BASE_ODBC_TEST_CRASH_AT");
    return at && std::strcmp(at, name) == 0;
}
void test_crash_point(const char* name) {
    if (test_point_armed(name)) std::_Exit(86);
}
#else
inline bool test_point_armed(const char*) { return false; }
inline void test_crash_point(const char*) {}
#endif
} // namespace

// ---------------------------------------------------------------------------
// WM-3c (AIF-177): where the commit's own lines go. Null means the CLI, which
// prints exactly as before: the catalogue lines through the CLI's host (cmdout),
// the rest to
// std::cout. A caller that passes CommitOptions::out gets every one of those
// lines on its stream instead. Per thread, because two connections may commit
// on two threads.
// ---------------------------------------------------------------------------
namespace {
thread_local std::ostream* t_commit_sink = nullptr;

struct CommitSinkScope {
    std::ostream* prior;
    explicit CommitSinkScope(std::ostream* out) : prior(t_commit_sink) {
        if (out) t_commit_sink = out;
    }
    ~CommitSinkScope() { t_commit_sink = prior; }
    CommitSinkScope(const CommitSinkScope&) = delete;
    CommitSinkScope& operator=(const CommitSinkScope&) = delete;
};



void commit_msg(const char* cmd, dottalk::helpdata::MessageId id,
                const std::unordered_map<std::string, std::string>& vars = {}) {
    cli::coreout::prefixed_message(t_commit_sink, cmd, id, vars);
}
} // namespace

namespace {

enum class CommitStatus {
    NoChanges,
    Complete,
    PartialRecordFailure,
    FinalizeFailure,
    RefusedByTrigger,   // AIF-087 M2b: a BEFORE trigger vetoed; nothing journaled
    RefusedByRule,      // AIF-184 RD1: a new row leaves a REQUIRED field empty
    RefusedByConflict,  // AIF-162: a record is no longer what it was when it was locked
};

struct CommitResult {
    CommitStatus status{CommitStatus::NoChanges};
    int applied_ok{0};
    int applied_fail{0};

    bool complete() const noexcept { return status == CommitStatus::Complete; }
    bool attempted() const noexcept { return status != CommitStatus::NoChanges; }
};


struct CursorRestore {
    xbase::DbArea* area = nullptr;
    std::uint64_t saved_recno = 0;
    bool active = false;
    bool on_new_row = false;
    std::uint64_t landed = 0;   // the record the cursor's new row became

    explicit CursorRestore(xbase::DbArea& A) : area(&A), on_new_row(A.onNewRow()) {
        try {
            saved_recno = A.recno64();
            active = on_new_row || (saved_recno >= 1 && saved_recno <= A.recCount64());
        } catch (...) {
            active = false;
        }
    }

    ~CursorRestore() {
        if (!active || !area) return;
        try {
            // AIF-184 RD2: a cursor on a staged new row follows it into the
            // file, or stays on it when the row was not written.
            if (landed != 0)     (void)area->gotoRec64(landed);
            else if (on_new_row) (void)area->gotoNewRow(saved_recno);
            else if (saved_recno <= area->recCount64()) (void)area->gotoRec64(saved_recno);
        } catch (...) {
            // best-effort only
        }
    }

    CursorRestore(const CursorRestore&) = delete;
    CursorRestore& operator=(const CursorRestore&) = delete;
};

// THE FENCE MOVED TO include/cli/append_fence.hpp (OI-043, 2026-09-19).
//
// It was file-local here and then TWO OTHER DOORS TURNED OUT TO NEED IT --
// cmd_sql_insert.cpp and cmd_import.cpp, both measured that day letting a
// write through a foreign table lock. Copying this struct twice more is how
// three hand-written copies of a lock protocol start disagreeing, so it is
// one definition now and this is an alias rather than a rename: the name
// below is load-bearing in the commentary at the top of commit_area().
using InsertTableLockGuard = cli::fence::TableFence;

struct Agg {
    std::uint64_t recno = 0;
    std::uint64_t flags = 0;
    // last-write-wins per field1
    std::unordered_map<int, std::string> field_values;
    // AIF-169 P3b: the fields whose winning write was a NULL.
    std::unordered_map<int, bool> field_null;
};

// Aggregate all ChangeEntry rows for the same recno into one view.
static Agg aggregate_for_recno(const dottalk::table::TableBuffer& tb, std::uint64_t recno) {
    Agg a;
    a.recno = recno;

    auto range = tb.changes.equal_range(recno);

    // For history mode, choose highest priority per field.
    std::unordered_map<int, std::uint64_t> best_prio;

    for (auto it = range.first; it != range.second; ++it) {
        const auto& e = it->second;
        a.flags |= e.dirty_flags;

        for (const auto& kv : e.new_values) {
            const int f1 = kv.first;
            const std::string& v = kv.second;

            if (!tb.history_enabled) {
                a.field_values[f1] = v;
                a.field_null[f1] = e.is_null(f1);
            } else {
                const std::uint64_t pr = e.priority;
                auto bp = best_prio.find(f1);
                if (bp == best_prio.end() || pr >= bp->second) {
                    best_prio[f1] = pr;
                    a.field_values[f1] = v;
                    a.field_null[f1] = e.is_null(f1);
                }
            }
        }
    }

    return a;
}

// The changed-field set for one folded record. ONE DERIVATION, used by the
// BEFORE pre-pass and the AFTER fire -- if each built its own, a change to the
// fold would silently give the two phases different views of the same write.
static std::vector<int> changed_fields_of(const Agg& agg)
{
    std::vector<int> fields;
    fields.reserve(agg.field_values.size());
    for (const auto& kv : agg.field_values) fields.push_back(kv.first);
    return fields;
}

// Stable event_kind literal for a buffered record write. DELETE dominates
// because apply_one_recno writes fields and THEN deletes, so a record both
// updated and deleted inside one transaction ends the transaction deleted.
//
// "record_update", NOT "field_replace". Every event from this path is a RECORD
// write that may carry N changed fields -- a MULTIREP of two fields reported
// kind=field_replace with field_count=2, so the label contradicted the count in
// the same struct. "field_replace" belongs to DbArea::replaceFieldStored, where
// one field genuinely is the whole write; reusing it here made the general case
// wear the degenerate case's name.
static const char* event_kind_for_flags(std::uint64_t flags) noexcept {
    if (flags & dottalk::table::CHANGE_DELETE) return "record_delete";
    if (flags & dottalk::table::CHANGE_INSERT) return "record_insert";
    return "record_update";
}

// AIF-160, 2026-09-11. THE RECORD LOCK GETS THE GUARD ITS SIBLING ALREADY HAD.
//
// InsertTableLockGuard above is RAII: the destructor returns the table lock on
// any scope exit. The per-record lock was a MANUAL PAIR -- try_lock_record at
// the top of apply_one_recno, unlock_record forty lines later -- with nothing
// structural between them.
//
// MEASURED BEFORE CHANGING IT, because the difference matters: there is NO
// EARLY RETURN between the two. Every ordinary failure path inside deliberately
// falls through to the unlock, so this is not a leak that has been happening.
// What it is, is a span with no defence: A.set(), A.writeCurrent() and the
// xbase::index_hooks capture/apply calls all sit inside it and NONE is noexcept,
// so a throw from any of them skips the release. Whether any of them actually
// throws was NOT swept, and this guard is written so that question stops
// mattering rather than being answered.
//
// The leak was survivable only by accident: DbArea::close() calls
// xbase::locks::release_held (AIF-113, wired the same morning for the unrelated
// reason that six leak routes converge there), so an escaped record lock came
// back when the area closed. A backstop found by accident is not a guard placed
// on purpose, and the owner's shape for this engine is that a record is held for
// "milliseconds, microseconds we hope" -- holding one until close is a different
// product.
//
// RELEASE IS EXPLICIT AND THE DESTRUCTOR IS THE BACKSTOP, never the other way
// round. The unlock point is LOAD-BEARING: the AIF-087 M3 AFTER trigger fires
// immediately after it, deliberately, because a trigger that touched this record
// while the lock was still held would deadlock against the write that notified
// it. Letting the guard run to end of scope would move the release PAST the
// trigger and reintroduce exactly that deadlock. So release() is called where
// the old unlock stood, and ~RecordLockGuard only ever fires on a path that
// never reached it.
struct RecordLockGuard {
    xbase::DbArea* area  = nullptr;
    std::uint64_t  recno = 0;
    bool           held  = false;
    bool           users = false;   // the user's own LOCK: stays until UNLOCK

    // COVERED BY THE TABLE LOCK (owner choice 2026-12-15, "Yes, skip them").
    // When this process already holds the table lock, no other owner can take
    // ANY record lock on the table: try_lock_record() refuses a foreign table
    // lock before it publishes and again after (table_lock_allows_owner, both
    // sides of the publication race). A per-row lock file then protects
    // nothing and costs a create, an fsync, a link, a directory scan and an
    // unlink per row -- measured on cloud Linux, 2,008 fsyncs for a 2,000-row
    // SQLSEL INSERT, and the largest single cost of that commit on Windows.
    // So the guard takes no file and reports ok(); release() has nothing to do.
    bool covered = false;

    RecordLockGuard(xbase::DbArea& value, std::uint64_t rn, std::string* err,
                    bool table_lock_held = false)
        : area(&value), recno(rn)
    {
        if (table_lock_held) { covered = true; return; }
        users = xbase::locks::holds_record_lock(value, rn);
        held = xbase::locks::try_lock_record(value, rn, err);
    }

    ~RecordLockGuard() { release(); }

    // Idempotent: the normal path calls this, the destructor calls it again.
    void release()
    {
        if (!held) return;
        held = false;
        if (!users) xbase::locks::unlock_record(*area, recno);
    }

    bool ok() const noexcept { return held || covered; }

    RecordLockGuard(const RecordLockGuard&)            = delete;
    RecordLockGuard& operator=(const RecordLockGuard&) = delete;
};

// KEYS COUNTED FORWARD ACROSS ONE COMMIT (bulk-write lane PR 5, owner choice
// 2026-12-14 PT: "Key counter only").
//
// plan_new_row_keys() scans the whole table once per minted key field, and
// COMMIT called it for EVERY staged insert, so an INSERT of n rows into a
// table of m cost O(n*(m+n)) reads: measured 2026-12-14 on cloud Linux, 2,000
// rows took 1.2 s with no generated key and 3.4 s with SID. The writing itself
// is unchanged -- WAL marker, record lock, index snapshot, AFTER trigger and
// the crash points all stay per row.
//
// THE COUNTER IS THE SCAN'S ANSWER, NOT AN ESTIMATE. The first insert of the
// commit runs the real scan. Every later insert takes, for each minted field,
// one more than the highest value this commit has written to it so far (or the
// scan's answer, if higher). That is what the next scan would find, because
// commit_area holds the table fence for the whole apply when it has inserts,
// so nothing else can append, and every row this commit writes is folded in.
//
// IT FALLS BACK TO THE SCAN, rather than guess, when anything else could have
// written the table between two of its rows:
//   - the record count is not what this commit left it at (somebody appended,
//     for example an AFTER trigger in its own transaction);
//   - the table has an AFTER trigger at all (asked through
//     xbase::trigger_hooks::has_after_callback, the one registration seam; a
//     future user TRIGGER or SQL CREATE TRIGGER must register there too), since
//     one could also REWRITE a
//     key field on an existing row without changing the count;
//   - a written key value is not a whole number (the scan counts it as
//     unreadable and warns; the counter will not pretend to know better);
//   - DOTTALK_BULK=0.
// row_key_plan.cpp's note says "correct and slow beats fast and occasionally
// wrong"; these fallbacks are what keep this on the correct side of it.
static bool cli_bulk_switched_off() noexcept {
    const char* v = std::getenv("DOTTALK_BULK");
    return v != nullptr && std::string(v) == "0";
}

static bool parse_whole_number(const std::string& v, long long& out) {
    const auto b = v.find_first_not_of(' ');
    if (b == std::string::npos) return false;
    const auto e = v.find_last_not_of(' ');
    const std::string t = v.substr(b, e - b + 1);
    try {
        std::size_t used = 0;
        const long long n = std::stoll(t, &used);
        if (used != t.size()) return false;
        out = n;
        return true;
    } catch (...) {
        return false;
    }
}

struct CommitKeyCounter {
    bool primed = false;
    bool off = false;
    std::uint64_t expect_count = 0;
    std::vector<std::pair<int, long long>> next;   // field1 -> next key
    std::map<int, long long> step;                 // field1 -> its STEP, read once
    std::map<int, long long> written;              // field1 -> highest this commit wrote

    bool reserve = false;                          // planned anew: see reserve_rest

    // The rows of this commit still to come are counted forward in memory. Move
    // the stored counters past ALL of them now, before the first is appended. A
    // crash used to leave the counter behind the rows, and the last row, which
    // the next draw looks at (identity_next), can be the blank one the crash cut
    // off: another program that had the table open was then given a number a
    // committed row already had (measured 2026-12-31, 3 of 16 kill points).
    //
    // This walks the staged rows as the apply will, so a commit that ends well
    // leaves the counter exactly where it always did. A row that fails leaves a
    // gap in the numbers, never a number given twice.
    void reserve_rest(xbase::DbArea& A, const dottalk::table::TableBuffer& tb, std::uint64_t done_key) {
        reserve = false;
        if (off) return;
        for (const auto& [f1, first] : next) {
            const long long by = step[f1];
            long long nx = first;
            long long top = 0;
            bool any = false;
            if (const auto w = written.find(f1); w != written.end()) { top = w->second; any = true; }
            for (auto it = tb.changes.upper_bound(done_key); it != tb.changes.end();
                 it = tb.changes.upper_bound(it->first)) {
                const Agg agg = aggregate_for_recno(tb, it->first);
                if (!(agg.flags & dottalk::table::CHANGE_INSERT) || tb.landed.count(it->first)) continue;
                long long n = nx;
                const auto v = agg.field_values.find(f1);
                if (v != agg.field_values.end() && v->second.find_first_not_of(' ') != std::string::npos &&
                    !parse_whole_number(v->second, n)) break;   // the apply goes back to one draw a row here
                if (!any || n > top) top = n;
                any = true;
                if (n >= nx) nx = n + by;
            }
            if (any) dottalk::rowkeys::identity_written(A, f1, top);
        }
    }

    // Once per lock held, not once per row: each store is a flushed write to the
    // header. Normally reserve_rest has already moved them this far.
    void store(xbase::DbArea& A) {
        for (const auto& [f1, n] : written) dottalk::rowkeys::identity_written(A, f1, n);
        written.clear();
    }
};

static bool table_has_after_trigger(xbase::DbArea& A) noexcept {
    return xbase::trigger_hooks::has_after_callback(A);
}

static bool apply_one_recno(xbase::DbArea& A, const Agg& agg, bool talk,
                            bool maintain_index, CommitKeyCounter* kc = nullptr,
                            bool table_lock_held = false,
                            std::uint64_t landed_at = 0,
                            int compare_area0 = -1) {
    // THE STAGED NUMBER IS A BUFFER KEY, NOT AN ADDRESS (OWNER RULING 2026-09-19,
    // OI-043 option A). It orders the multimap and joins read-your-own-writes to
    // its row. It is NOT where the record goes.
    //
    // WHAT STOOD HERE UNTIL THIS RULING:
    //
    //     if (inserting && rn == A.recCount64() + 1) { appendBlank(); }
    //     else { if (rn > A.recCount64()) return false; gotoRec64(rn); }
    //
    // A BOUNDS CHECK WHERE A STALENESS CHECK BELONGED. The `else` asked only
    // whether the number was past the end of the file, never whether it was
    // still true -- so a table that GREW between the INSERT and this COMMIT
    // sent a staged insert down the else branch and wrote it over a live
    // record. Measured 2026-09-19, silently, on three arms: one intervening
    // APPEND destroyed the appended row; two staged rows plus one interloper
    // ate the interloper and reported applied_ok = 2; one staged row plus TWO
    // interlopers overwrote record 3 and left record 4 alone, which is the
    // bounds-not-staleness signature in one line.
    //
    // NO GUARD HERE COULD HAVE FIXED IT, and that is why the ruling is at this
    // level rather than on the comparison. A DBF record's identity IS its
    // physical position -- gotoRec64 is arithmetic plus a bounds test, with no
    // directory and no free list -- so record 211 cannot exist unless 201-210
    // do. A reservation that survives a window is a promise about a gap, and a
    // gap is representable in an allocator and NOT representable in the file.
    // The owner's case settles it: if A reserves 201-210 and B commits five,
    // "if student A commits the record number sequence is complete, if not
    // there is a gap."
    //
    // SO AN INSERT ALWAYS APPENDS, and the record number is minted HERE, at the
    // moment the row physically exists. `key` is what the buffer called it;
    // `rn` is what the file gave it, and every consumer below -- the record
    // lock, the index snapshot pair, the AFTER trigger's ev.recno -- takes
    // `rn`. Until this ruling the two could not differ on the append path, so
    // one name did both jobs; they can differ now, and a single name would put
    // index keys and trigger events on the wrong record.
    const std::uint64_t key = agg.recno;
    if (key == 0) return false;
    // landed_at: an earlier COMMIT of this same change already appended the row,
    // there, and then failed to finish. Appending it again would add it twice.
    const bool inserting = (agg.flags & dottalk::table::CHANGE_INSERT) != 0 && landed_at == 0;
    bool appended_now = false;
    std::uint64_t rn = 0;
    // Decided BEFORE the append: the counter is only trusted when the table
    // is exactly as this commit's previous row left it.
    const bool counter_ready = kc && kc->primed && !kc->off &&
                               A.recCount64() == kc->expect_count;
    if (inserting) {
        // Borrows the fence commit_area already holds (insert_lock). Routed
        // anyway so the gate sees ONE route rather than one route plus an
        // exception nobody re-checks.
        // table_lock_held: commit_apply_area proved once, before the row loop,
        // that this process holds the table lock, so the per-row borrow (a
        // dozen lock-file operations per row) is skipped.
        if (!cli::fence::append_fenced(A, nullptr, table_lock_held) || !A.readCurrent()) return false;
        appended_now = true;
        // appendBlank ends in gotoRec64(_rec_count64), so this IS the new row.
        rn = A.recno64();
        if (rn == 0) return false;
    } else {
        rn = landed_at ? landed_at : key;
        if (rn > A.recCount64() || !A.gotoRec64(rn) || !A.readCurrent()) return false;
    }

    // Lock at commit time (per-record), unless this process holds the table lock
    // (insert commit or an outer FLOCK), which already excludes every other owner.
    std::string lock_err;
    RecordLockGuard rec_lock(A, rn, &lock_err, table_lock_held);
    if (!rec_lock.ok()) {
        if (talk) commit_msg(
            "COMMIT", dottalk::helpdata::MessageId::CommitRecLockedText,
            {{"rn", std::to_string(rn)}, {"detail", lock_err}});
        return false;   // never acquired; the guard releases nothing
    }
    // OI-102: this row was read before its lock. Under the table lock nobody
    // else could have written it since.
    if (!table_lock_held && !appended_now && !A.readCurrent()) return false;

    // A chunked COMMIT gave the table lock back since its check: the same check
    // again, on the row just read, so another program's change is not wiped out.
    if (compare_area0 >= 0 && !dottalk::table::current_row_unchanged(A, compare_area0)) {
        commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitRecordChangedMeanwhile,
            {{"rn", std::to_string(rn)}});
        return false;
    }

#if DOTTALK_HAS_XINDEX
    // Pre-image key snapshot (all field-backed tags) BEFORE mutating field bytes.
    // Routes onto the open bulk txn via the installed index_hooks seam.
    xbase::index_hooks::Snapshot before_snap;
    if (maintain_index && !appended_now) before_snap = xbase::index_hooks::capture(A);
#else
    (void)maintain_index;
#endif

    bool ok = true;
    bool index_failed = false;

    // WM-11 (AIF-177): a new row gets the keys the file mints -- its declared
    // PRIMARY field, a registered unique field, an AUTOINC field -- exactly as APPEND
    // gives them, where the staged row left that field out or blank. Minted
    // here, under the append fence, because only here does the row exist: a
    // value planned at staging would repeat across the rows of one
    // transaction. Measured before this: SQL INSERT omitting the PRIMARY field
    // stored it blank, CLI and ODBC alike, and the write funnel then refuses
    // every attempt to fill it.
    auto values = agg.field_values;
    std::vector<std::pair<int, std::string>> minted_here;   // XWP 1.3: what this row was given
    if (appended_now) {
        std::vector<std::pair<int, std::string>> plan;
        if (counter_ready) {
            for (const auto& [f1, nx] : kc->next) plan.emplace_back(f1, std::to_string(nx));
        } else {
            plan = dottalk::rowkeys::plan_new_row_keys(A, false);
            if (kc && !kc->off) {
                kc->next.clear();
                kc->primed = true;
                kc->reserve = true;
                for (const auto& [f1, minted] : plan) {
                    long long n = 0;
                    if (!parse_whole_number(minted, n)) { kc->off = true; break; }
                    kc->next.emplace_back(f1, n);
                    kc->step[f1] = dottalk::rowkeys::identity_step(A, f1);
                }
            }
        }
        for (auto& [f1, minted] : plan) {
            const auto staged = values.find(f1);
            if (staged == values.end() ||
                staged->second.find_first_not_of(' ') == std::string::npos) {
                values[f1] = minted;
                minted_here.emplace_back(f1, minted);
            }
        }
    }

    // The number the first attempt gave the row stays: a key it left blank then
    // is still blank among the staged values.
    if (landed_at) {
        const auto minted = dottalk::rowkeys::minted_field_names(A);
        for (auto it = values.begin(); it != values.end();) {
            std::string name = A.fields()[static_cast<std::size_t>(it->first - 1)].name;
            for (auto& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            const bool keep = it->second.find_first_not_of(' ') != std::string::npos ||
                              std::find(minted.begin(), minted.end(), name) == minted.end();
            it = keep ? std::next(it) : values.erase(it);
        }
    }

    if (agg.flags & (dottalk::table::CHANGE_INSERT |
                     dottalk::table::CHANGE_UPDATE)) {
        for (const auto& kv : values) {
            const int f1 = kv.first;
            const std::string& v = kv.second;
            // AIF-169 P3b: set() never touches the null bit, so a value
            // committed over a NULL cell read back as NULL. A value clears the
            // bit first; a staged NULL sets it. The rule is the one replay
            // uses (dottalk::table::apply_staged_field), written out here on
            // purpose: COMMIT is a tracked direct writer in
            // tools/staging/field_write_callers_baseline.txt, and moving its
            // set() into table_state.cpp -- exempt because REPLAY must not be
            // gated -- would hide this writer from that gate, not route it.
            const auto n = agg.field_null.find(f1);
            const bool make_null = n != agg.field_null.end() && n->second;
            bool nullable = false;
            try { nullable = A.fieldIsNullable(f1); } catch (...) { nullable = false; }
            if (make_null) {
                if (!nullable || !A.setFieldNull(f1, true)) {
                    ok = false;
                    break;
                }
                continue;
            }
            if (nullable) A.setFieldNull(f1, false);
            if (!A.set(f1, v)) {
                ok = false;
                break;
            }
        }
        if (ok) ok = A.writeCurrent();
    }

    if (ok && (agg.flags & dottalk::table::CHANGE_DELETE)) {
        ok = A.deleteCurrent();
    }

#if DOTTALK_HAS_XINDEX
    if (maintain_index && ok) {
        // Post-image after-snapshot (delete old / insert new per tag). Ruling
        // D1 (2026-12-17 PT): a DELETE keeps its keys like any other row, so a
        // staged DELETE uses the post-image too (its keys change only if the
        // same change also edited a keyed field).
        xbase::index_hooks::Snapshot after_snap;
        (void)A.readCurrent();
        after_snap = xbase::index_hooks::capture(A);
        if (landed_at) {
            // The first attempt may or may not have saved this row's keys, and an
            // unchanged key is left out of a replace: take them out, then add them.
            (void)xbase::index_hooks::apply_replace(A, before_snap, {}, rn);
            before_snap = {};
        }
        if (!xbase::index_hooks::apply_replace(A, before_snap, after_snap, rn)) {
            index_failed = true;
            if (talk) commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitIndexFinalizeFailedText);
        }
    }
#endif

    // Fold this row's key values into the counter: the next scan would see them.
    // A new row deleted before its COMMIT counts too: it is in the table and can
    // be recalled. Until 2026-12-31 the row after it was given the same number.
    if (ok && kc && kc->primed && !kc->off) {
        for (auto& [f1, nx] : kc->next) {
            const auto w = values.find(f1);
            if (w == values.end()) continue;
            long long n = 0;
            if (w->second.find_first_not_of(' ') == std::string::npos) continue;
            if (!parse_whole_number(w->second, n)) { kc->off = true; break; }
            if (n >= nx) nx = n + kc->step[f1];
            // AUTOINC plan: a counted-forward key moves the stored counter too,
            // in CommitKeyCounter::store().
            auto [at, fresh] = kc->written.emplace(f1, n);
            if (!fresh && n > at->second) at->second = n;
        }
    }

    // EXPLICIT, and the position is the contract -- see RecordLockGuard above.
    // The AFTER trigger below must run with this lock already gone.
    rec_lock.release();

    // AIF-087 M3: THE AFTER PHASE FIRES HERE -- per record, once that record's
    // apply has succeeded, and AFTER THE RECORD LOCK IS RELEASED.
    //
    // Per record and not per transaction, because partial_commit_possible is
    // yes: a per-transaction AFTER would fire for records that never landed.
    //
    // After the unlock, matching DbArea::replaceFieldStored, which unlocks at
    // dbarea.cpp:289 and fires at :330. That is not incidental -- Decision E 4.3
    // lets an AFTER trigger write in its own transaction, and a trigger that
    // touched this record while we still held its lock would deadlock against
    // the write that notified it.
    //
    // Silent when index maintenance failed, also matching replaceFieldStored
    // ("No fire when index maintenance failed"). The rule is arguable -- the
    // DATA is durable either way -- but ONE RULE ACROSS BOTH AFTER PATHS beats
    // a defensible second one. A divergence here would be the same claim with
    // two homes, which is the defect this lane keeps finding.
    //
    // RECOVERY CANNOT REACH THIS. recover_table_buffer_journal replays with
    // area.set + writeCurrent and never calls apply_one_recno, so replay does
    // not re-fire BY CONSTRUCTION rather than by a suppression flag. Anyone
    // refactoring replay to share this function reopens the double-fire defect,
    // and that refactor would look like tidiness.
    if (ok && !index_failed) {
        const std::vector<int> fields = changed_fields_of(agg);
        xbase::trigger_hooks::WriteEvent ev;
        ev.event_kind  = event_kind_for_flags(agg.flags);
        ev.recno       = rn;
        ev.fields      = fields.empty() ? nullptr : fields.data();
        ev.field_count = fields.size();
        xbase::trigger_hooks::fire_record_write(A, ev);
    }

    // XWP 1.3 (AIF-196): report what was minted to a caller that armed the
    // observer (row_key_plan.hpp). Reads only; after the row is written.
    if (ok && appended_now && dottalk::rowkeys::minted_rows_armed()) {
        dottalk::rowkeys::MintedRow m;
        m.table = A.logicalName();
        m.recno = rn;
        m.staged = key;
        m.path = A.filename();
        for (const auto& [f1, v] : minted_here)
            m.keys.emplace_back(A.fields()[static_cast<std::size_t>(f1 - 1)].name, v);
        dottalk::rowkeys::minted_rows_note(std::move(m));
    }

    // What this commit left the table at; a different count before the next
    // insert means someone else wrote it, and the counter steps aside.
    if (kc) kc->expect_count = A.recCount64();

    return ok;
}

static bool auto_reindex_if_needed(xbase::DbArea& A,
                                   int area0,
                                   bool talk,
                                   bool /*interactive_rebuild*/,
                                   bool index_maintained)
{
#if !DOTTALK_HAS_XINDEX
    (void)A; (void)area0; (void)talk; (void)index_maintained;
    return true;
#else
    if (area0 < 0) return true;
    if (!dottalk::table::is_stale(area0)) return true;

    // Current index contract:
    // - CDX/LMDB has a full runtime lifecycle. COMMIT must not call BUILDLMDB.
    // - CNX remains rebuild-based.
    // - INX/IDX remains reindex-based.
    // - No active order means no index rebuild.
    if (!orderstate::hasOrder(A)) {
        if (talk) commit_msg(
            "COMMIT", dottalk::helpdata::MessageId::CommitNoActiveOrderText);
        return true;
    }

    // Was the index ALREADY maintained, record by record, during this commit?
    // If so there is nothing to rebuild, and rebuilding would be redundant work
    // on an index that is already correct.
    //
    // NOTE THE PRECISE CONDITION. This asks whether maintenance HAPPENED, not
    // whether the backend COULD maintain. Those differ: in-COMMIT maintenance
    // is gated behind SET INDEXTXN, which defaults OFF. Skipping the rebuild
    // merely because a backend is capable would leave an INDEXTXN-off commit
    // neither maintained NOR rebuilt -- silently stale, and strictly worse than
    // the rebuild it replaced. Capability decides whether maintenance is
    // attempted (see the INDEXTXN gate above); only the outcome decides whether
    // the rebuild can be skipped.
    if (index_maintained) {
        return true;
    }

    if (orderstate::isCdx(A)) {
        if (talk) {
            const std::string tag = orderstate::activeTag(A);
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitCdxSkippedText,
                {{"tag", tag.empty() ? std::string() : (" (tag " + tag + ")")}});
        }
        return true;
    }

#if defined(SQLSEL_CORE_ONLY)
    // WM-8b: a frontend without the shell cannot run REBUILD or REINDEX. It
    // maintains per record instead (index_txn), so an active order that was
    // NOT maintained here is a stale index this build cannot repair: report
    // it as the finalize failure it is rather than claim success.
    commit_msg(
        "COMMIT", dottalk::helpdata::MessageId::CommitCnxNotClearedText);
    return false;
#else
    if (orderstate::isCnx(A)) {
        if (talk) commit_msg(
            "COMMIT", dottalk::helpdata::MessageId::CommitRebuildingCnxText);
        std::istringstream args("");
        cmd_REBUILD(A, args);
        if (dottalk::table::is_stale(area0)) {
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitCnxNotClearedText);
            return false;
        }
        return true;
    }

    if (talk) commit_msg(
        "COMMIT", dottalk::helpdata::MessageId::CommitReindexingText);
    std::istringstream args("");
    cmd_REINDEX(A, args);
    if (dottalk::table::is_stale(area0)) {
        commit_msg(
            "COMMIT", dottalk::helpdata::MessageId::CommitReindexNotClearedText);
        return false;
    }
    return true;
#endif
#endif
}

// ---------------------------------------------------------------------------
// THE COMMIT SEAM (AIF-160)
//
// This function used to run DECIDE-WHETHER and DO-IT in one body, which is
// correct for one area and impossible for a group. A multi-area commit needs
// the phases interleaved ACROSS areas:
//
//     pass 1   BEFORE triggers, every area        -- commit_prepare_area
//     pass 2   journal_begin_prepare, every area  -- N durable prepares
//     DECIDE   decide_committed, ONCE             -- the group becomes true
//     pass 3   apply + sync + note_commit, all    -- commit_apply_area
//
// SPLITTING IT IS NOT A MATTER OF CUTTING AT THE WRITE-AHEAD MARKER. The insert
// table lock and the cursor restore are RAII with FUNCTION SCOPE, and a group
// must hold every member's lock from ITS OWN prepare until the WHOLE group has
// applied. Cut the body in two and those guards release at the end of phase 1,
// between the prepare and the decision -- which is the exact window the group
// log exists to make safe. That is why this struct exists and why the two
// halves are not free functions.
//
// DESTRUCTION ORDER IS LOad-BEARING. Members destroy in reverse declaration
// order, so `restore` must be declared AFTER `insert_lock` to reproduce the
// order the original function's locals had: cursor first, table lock second.
//
// THE SINGLE-AREA PATH IS THE SAME CODE IN THE SAME ORDER. commit_one_area is
// now prepare-then-marker-then-apply, so every existing COMMIT arm exercises
// both halves. That is deliberate: a refactor whose only proof is a new test
// proves the new test.
struct AreaCommitContext {
    xbase::DbArea* A                   = nullptr;
    int            area0               = -1;
    bool           talk                = false;
    bool           interactive_rebuild = false;
    bool           index_txn           = false;   // WM-3c: SET INDEXTXN, as the caller passed it

    std::optional<InsertTableLockGuard> insert_lock;   // released LAST
    std::optional<CursorRestore>        restore;       // released FIRST

    // A later memo/index/journal failure must not make the pending operation
    // disappear; every finalize failure in phase 3 restores this.
    std::multimap<std::uint64_t, dottalk::table::ChangeEntry> pending_before;

    // AIF-184 RD1: why complete_new_rows refused, for the caller that reports it.
    std::string rule_refusal;

    // True only when phase 3 must run. False means the caller returns the
    // status it was given and writes NO write-ahead marker of any kind.
    bool prepared = false;

    // CHUNKED COMMIT phase 1 (owner rulings C-a..C-k, 2026-12-17 PT). Set by
    // commit_one_area ONLY, so group members and SQLSEL's one-phase path keep
    // applying as one chunk. 0 = not chunked.
    std::uint64_t chunk_rows  = 0;
    std::uint64_t chunk_bytes = 0;   // 0 = no byte cap (SET COMMIT CHUNK MB)

    // DQ-0149 K4: where the checked rows' keys move, applied to the key index
    // (or a no-LMDB build's in-memory copy) once the whole area is applied.
    std::vector<dottalk::keys::KeyChange> key_changes;
};

// Recovery could not tell who wrote such a row last, so nothing is written.
static std::string unread_row(std::uint64_t recno)
{
    return "record " + std::to_string(recno) + " could not be read";
}

// The phase-1 fence choice, shared by prepare and by each chunk boundary:
// an update-only commit of 2+ rows tries the table lock and falls back to
// per-row record locks when another session holds anything (DQ-0073).
//
// Beside other programs' waiting rows (AIF-162) it is taken only when every row
// written here is locked here; then none of theirs can be among them.
//
// When this program already holds the table for its changes (a big job, or LOCK
// TABLE), there is no falling back: readers may be in it, and record locks of
// one's own would not be asked for.
static bool holds_table_admitting_readers(const xbase::DbArea& A)
{
    xbase::locks::LockHolder h;
    return xbase::locks::table_lock_holder(A, &h) && h.intent && !h.pending &&
           h.owner_id == xbase::locks::current_owner().id;
}

static void take_table_fence(AreaCommitContext& ctx, bool wait)
{
    const bool beside = dottalk::table::waiting_rows_are_locked(ctx.area0);
    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(wait ? xbase::locks::write_wait_ms() : 0);
    for (;;) {
        ctx.insert_lock.reset();
        ctx.insert_lock.emplace(*ctx.A, true, beside);
        if (ctx.insert_lock->ready || std::chrono::steady_clock::now() >= deadline) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

static void take_update_fence(AreaCommitContext& ctx)
{
    const bool only_the_table = holds_table_admitting_readers(*ctx.A);
    take_table_fence(ctx, only_the_table);
    if (!ctx.insert_lock->ready && !only_the_table) {
        ctx.insert_lock.reset();
        ctx.insert_lock.emplace(*ctx.A, false);   // fall back: per-row locks
    }
}

// AIF-184 RD1 (RD-a): every staged insert is completed once, before the BEFORE
// triggers see it and before the write-ahead marker. DEFAULT fills the fields no
// writer gave, then REQUIRED is asked of the finished row. What it fills is
// staged and journaled like any other change, so apply and crash replay write
// the same row. All rows are checked before anything is staged: a refusal
// leaves the buffer as it was. A table with no such rule costs one rule lookup.
static bool complete_new_rows(AreaCommitContext& ctx, std::uint64_t& refused_key,
                              std::string& why, bool& staging_failed)
{
    staging_failed = false;
    xbase::DbArea& A = *ctx.A;
    const auto rules = dottalk::newrow::Rules::load(A);
    if (!rules.any()) return true;

    auto& tb = dottalk::table::get_tb(ctx.area0);
    std::vector<std::tuple<std::uint64_t, int, std::string>> to_stage;
    for (auto it = tb.changes.begin(); it != tb.changes.end();
         it = tb.changes.upper_bound(it->first)) {
        const std::uint64_t key = it->first;
        const Agg agg = aggregate_for_recno(tb, key);
        if (!(agg.flags & dottalk::table::CHANGE_INSERT) ||
            (agg.flags & dottalk::table::CHANGE_DELETE)) continue;
        dottalk::newrow::Row row;
        for (const auto& [f1, v] : agg.field_values) {
            const auto n = agg.field_null.find(f1);
            if (n != agg.field_null.end() && n->second) row.nulls.insert(f1);
            else row.values[f1] = v;
        }
        std::vector<int> filled;
        if (!rules.complete(row, filled, why)) { refused_key = key; return false; }
        for (const int f1 : filled) to_stage.emplace_back(key, f1, row.values[f1]);
    }

    for (const auto& [key, f1, value] : to_stage) {
        std::uint64_t bits[dottalk::table::kWords]{};
        bits[(f1 - 1) / 64] |= std::uint64_t{1} << ((f1 - 1) % 64);
        const auto priority = tb.add_change(key, dottalk::table::CHANGE_INSERT, bits, f1, value,
                                            false, /*capacity_prechecked=*/true);
        dottalk::table::ChangeEntry journal;
        journal.recno = key;
        journal.dirty_flags = dottalk::table::CHANGE_INSERT;
        journal.priority = priority;
        journal.new_values[f1] = value;
        if (priority == 0 || !dottalk::table::journal_note_change(ctx.area0, journal)) {
            refused_key = key;
            why = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitDefaultFailed);
            staging_failed = true;
            return false;
        }
        dottalk::table::mark_stale_field(ctx.area0, f1);
    }
    return true;
}

// PHASE 1. Locks, snapshot, BEFORE triggers. Stops immediately before the
// write-ahead marker -- which marker to write is the CALLER's decision, and is
// the only difference between a solo commit and a group member.
static CommitResult commit_prepare_area(AreaCommitContext& ctx)
{
    xbase::DbArea& A   = *ctx.A;
    const int      area0 = ctx.area0;
    const bool     talk  = ctx.talk;

    auto& tb = dottalk::table::get_tb(area0);

    if (tb.empty()) {
        tb.clear();   // savepoints end here too
        if (talk) commit_msg(
            "COMMIT", dottalk::helpdata::MessageId::CommitNoChangesText);
        return {};
    }

    const bool has_insert = std::any_of(tb.changes.begin(), tb.changes.end(),
        [](const auto& entry) {
            return (entry.second.dirty_flags & dottalk::table::CHANGE_INSERT) != 0;
        });
    // Constructed IN THE CONTEXT, not as a local: for a group these must stay
    // held across the decision. emplace builds in place, so neither guard needs
    // to be movable.
    if (has_insert) take_table_fence(ctx, /*wait=*/true);
    else ctx.insert_lock.emplace(A, false);

    // UPDATE-ONLY COMMITS TRY THE SAME FENCE (owner choice 2026-12-17 PT,
    // "Table lock, else per-row", DQ-0073). Without a table lock every row of
    // an update-only commit published, checked and removed its own record lock
    // file -- measured 2026-12-17 on Linux, 200 buffered REPLACEs committed in
    // ~10 ms against ~1.5 ms inside LOCK TABLE (12,982 vs 7,220 file calls);
    // the ~3 ms/row COMMIT on Grimwood. With the table lock held, RecordLockGuard
    // is covered (the 2026-12-15 ruling) and no per-row file is made.
    //
    // OPPORTUNISTIC, SO NOTHING CHANGES UNDER CONTENTION. If any other process
    // holds the table, a record or a reader lease, try_lock_table refuses and
    // the commit runs exactly as before: per-row record locks, a row locked
    // elsewhere failing alone. One-row commits keep the record lock: a table
    // lock costs the same and would fence readers for nothing.
    if (!has_insert && ctx.insert_lock->ready) {
        std::size_t rows = 0;
        for (auto it = tb.changes.begin(); it != tb.changes.end() && rows < 2;
             it = tb.changes.upper_bound(it->first)) ++rows;
        if (rows >= 2 || holds_table_admitting_readers(A)) take_update_fence(ctx);
    }

    if (!ctx.insert_lock->ready) {
        commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitInsertLock,
            {{"detail", ctx.insert_lock->error.empty() ? "" : " (" + ctx.insert_lock->error + ")"}});
        return {CommitStatus::PartialRecordFailure, 0, 1};
    }

    if (std::string why; has_insert && !dottalk::rowkeys::counter_ready(A, why)) {
        dottalk::table::set_dirty(area0, true);
        commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitRefusedKept, {{"detail", why}});
        return {CommitStatus::PartialRecordFailure, 0, 1};
    }

    // A lock just taken was refused already beside an interrupted COMMIT. One
    // held since before it was not, and recovery may move the table's end.
    if (std::string why; !ctx.insert_lock->acquired_here && xbase::locks::interrupted_commit_waits(A, &why)) {
        dottalk::table::set_dirty(area0, true);
        commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitRefusedKept, {{"detail", why}});
        return {CommitStatus::RefusedByConflict, 0, 0};
    }

    ctx.restore.emplace(A);

    // THE CHECK AT COMMIT (AIF-162, owner 2026-12-28 PT). The records have been
    // locked since they were changed here. A program that does not ask for the
    // lock can still have written one, and this commit would wipe that out.
    {
        std::uint64_t changed = 0;
        // The locks first, then the contents: a record locked by nobody could
        // be written between this check and our write (2026-12-31 PT).
        xbase::locks::LockHolder h;
        const bool ours = xbase::locks::table_lock_holder(A, &h) &&
                          h.owner_id == xbase::locks::current_owner().id;
        std::string why;
        if (!ctx.insert_lock->beside_others &&
            dottalk::table::table_lock_was_lost(area0, ctx.insert_lock->acquired_here))
            ctx.insert_lock->acquired_here = false;   // released with the changes, not between chunks
        if (!dottalk::table::hold_waiting_rows(A, area0, ours, ctx.insert_lock->beside_others,
                                               changed, &why)) {
            dottalk::table::set_dirty(area0, true);
            commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitRecLockedText,
                {{"rn", std::to_string(changed)}, {"detail", why}});
            return {CommitStatus::RefusedByConflict, 0, 0};
        }
        if (!dottalk::table::waiting_rows_unchanged(A, area0, changed)) {
            dottalk::table::set_dirty(area0, true);
            commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitRecordChanged,
                {{"rn", std::to_string(changed)}});
            return {CommitStatus::RefusedByConflict, 0, 0};
        }
    }

    // THE NEW-ROW CHECKS, IN ORDER (agreed with the composite keys plan). They
    // run with the insert lock held and before pending_before is taken, so a
    // retry carries the filled defaults. The key check follows below. The
    // foreign keys (FK2) are asked by commit_foreign_keys(), once every member
    // of the transaction is prepared: a parent and its child may both be in it.
    if (has_insert) {
        std::uint64_t key = 0;
        bool staging_failed = false;
        if (!complete_new_rows(ctx, key, ctx.rule_refusal, staging_failed)) {
            dottalk::table::set_dirty(area0, true);
            commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitRefusedByRuleText,
                       {{"rn", std::to_string(key)}, {"detail", ctx.rule_refusal}});
            if (staging_failed) { ctx.rule_refusal.clear(); return {CommitStatus::FinalizeFailure, 0, 1}; }
            return {CommitStatus::RefusedByRule, 0, 0};
        }
    }

    // DQ-0149 K3: no staged row may repeat a key, against the stored rows or
    // another staged row. Checked with the lock held, after the new rows are
    // complete and before anything is journaled; a refusal keeps the buffer.
    // The key indexes are not moved here: the commit changes the table, so the
    // next check finds them stale and rebuilds them.
    // K4 (2026-12-23 PT): the SQL core runs it too, so the ODBC driver and
    // x64base_sqld refuse a repeated key the way the CLI does. When the whole
    // area is applied the keys are moved in the index (commit_apply_area), so
    // the next write does not rebuild it.
    {
        std::vector<dottalk::keys::RowWrite> writes;
        for (auto it = tb.changes.begin(); it != tb.changes.end();
             it = tb.changes.upper_bound(it->first)) {
            const Agg agg = aggregate_for_recno(tb, it->first);
            if (agg.flags & dottalk::table::CHANGE_DELETE) continue;   // a deleted row keeps its key
            const auto landed = tb.landed.find(it->first);   // added by an unfinished COMMIT
            const bool insert = (agg.flags & dottalk::table::CHANGE_INSERT) != 0 &&
                                landed == tb.landed.end();
            dottalk::keys::RowWrite w;
            w.recno = insert ? 0 : landed != tb.landed.end() ? landed->second : it->first;
            w.new_recno = it->first;
            w.row.from_current = !insert;
            for (const auto& [f1, v] : agg.field_values) {
                const auto n = agg.field_null.find(f1);
                if (n != agg.field_null.end() && n->second) w.row.nulls.insert(f1);
                else w.row.values[f1] = v;
            }
            writes.push_back(std::move(w));
        }
        std::vector<dottalk::keys::KeyChange> key_changes;
        dottalk::keys::KeyRefusal refusal;
        std::string key_err;
        if (!dottalk::keys::check_writes(A, writes, key_changes, refusal, key_err,
                                         /*with_foreign_keys=*/false)) {
            dottalk::table::set_dirty(area0, true);
            ctx.rule_refusal = key_err.empty()
                ? refusal.message()
                : cli::coreout::message_text(dottalk::helpdata::MessageId::CommitKeyCheck,
                {{"detail", key_err}});
            commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitKeyRefusal,
                {{"detail", ctx.rule_refusal}});
            return {CommitStatus::RefusedByRule, 0, 0};
        }
        ctx.key_changes = std::move(key_changes);
    }

    // A later memo/index/journal failure must not make the pending operation
    // disappear. Inserts, updates, and deletes are idempotent at their reserved
    // record number and are safe to reapply on retry.
    ctx.pending_before = tb.changes;

    // AIF-087 M2b: THE BEFORE PHASE FIRES HERE -- after the locks are held and
    // pending_before is snapshotted, and BEFORE the WAL COMMIT marker below.
    //
    // Why here and not when the edit was staged: a change staged by REPLACE may
    // be discarded by ROLLBACK, so a validation that passed where the INTENTION
    // was expressed can be stale by the time the DECISION is made. Validate
    // where the decision is made.
    //
    // ALL OR NOTHING, and that is a property of the journal, not a shortcut.
    // journal_begin_commit writes ONE COMMIT marker for the whole area's
    // transaction, so there is no way to refuse one record and durably commit
    // the rest without writing a partial transaction. One refusal aborts the
    // whole commit with NOTHING journaled and the buffer intact -- which is what
    // the buffer is for: correct it and retry.
    //
    // Costs nothing when no trigger is registered: allow_record_write returns
    // true immediately for an area with no Before callback.
    {
        xbase::trigger_hooks::RefusalCode reason = xbase::trigger_hooks::kNoReason;
        std::uint64_t refused_recno = 0;
        bool refused = false;

        for (auto it = tb.changes.begin(); it != tb.changes.end(); ) {
            const std::uint64_t recno = it->first;
            const auto range = tb.changes.equal_range(recno);
            const Agg agg = aggregate_for_recno(tb, recno);

            // The changed-field set for THIS record, folded exactly as
            // apply_one_recno will fold it. One decision per physical write.
            const std::vector<int> fields = changed_fields_of(agg);

            xbase::trigger_hooks::WriteEvent ev;
            ev.event_kind  = event_kind_for_flags(agg.flags);
            ev.recno       = recno;
            ev.fields      = fields.empty() ? nullptr : fields.data();
            ev.field_count = fields.size();

            if (!xbase::trigger_hooks::allow_record_write(A, ev, &reason)) {
                refused = true;
                refused_recno = recno;
                break;
            }
            it = range.second;
        }

        if (refused) {
            dottalk::table::set_dirty(area0, true);
            // The refusal reaches STOP_ON_ERROR as a catalog MessageId at ERROR
            // severity, per Decision E 4.2 / AIF-036. NOT YET DONE: mapping the
            // callback's RefusalCode to a message OF ITS OWN. That needs a
            // validated code -> MessageId table, and an unvalidated uint32
            // would print an unrelated message, so the code is reported as
            // detail rather than trusted as an index.
            std::string detail;
            if (reason != xbase::trigger_hooks::kNoReason) {
                detail = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitReason,
                    {{"reason", std::to_string(reason)}});
            }
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitRefusedByTriggerText,
                {{"rn", std::to_string(refused_recno)}, {"detail", detail}});
            // Nothing applied and nothing attempted: the veto ran before any
            // record was touched, so 0/0 is the honest count.
            return {CommitStatus::RefusedByTrigger, 0, 0};
        }
    }

    // WM-10 (AIF-177, measured 2026-12-05). THE MEMO OBJECTS BEFORE THE
    // DECISION. A memo change is copy-on-write: the new object was appended to
    // the DTX when the value was staged, and the buffer carries only its id.
    // The marker the caller writes next makes the transaction TRUE, and replay
    // re-applies the row with that id -- so the object must already be on
    // durable media, or a power cut can leave a committed row that names an
    // object the store never kept. Measured: a torn tail is dropped without a
    // message on the next open, and the row's memo then reads blank
    // (labtalk/proofs/runs/20261205_aif177_wm10_measure/t1_*).
    //
    // A failure here costs nothing: no marker has been written, the buffer is
    // intact, and the orphaned object is the same residue a ROLLBACK leaves.
    // The post-apply sync in phase 3 stays: it is the AIF-178 M2 guard for
    // the RamOnly-off path and costs one no-op fsync here.
    if (dottalk::table::is_persistent_enabled(area0)) {
        if (auto* be = cli_memo::memo_backend_for(A)) {
            if (be->is_open()) {
                std::string memo_err;
                const auto fr = be->flush();
                if (!fr.ok) memo_err = fr.error.empty() ? cli::coreout::message_text(dottalk::helpdata::MessageId::CommitFlushFailed) : fr.error;
                if (memo_err.empty() && !xbase::durable_sync(be->path(), &memo_err)
                    && memo_err.empty()) {
                    memo_err = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitSyncFailed);
                }
                if (!memo_err.empty()) {
                    dottalk::table::set_dirty(area0, true);
                    commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitMemoRefusal,
                        {{"detail", memo_err}});
                    return {CommitStatus::FinalizeFailure, 0, 1};
                }
            }
        }
    }

    // ===================== THE SEAM ========================================
    // Everything above decided WHETHER. Everything below DOES IT. Between the
    // two sits exactly one act -- the write-ahead marker -- and which marker to
    // write is the only thing that distinguishes a solo commit from one member
    // of a group. The caller writes it.
    ctx.prepared = true;
    return {};
}

// PHASE 3. The write-ahead marker is already durable when this is entered:
// `C <count>` for a solo commit, or `P <key> <n>` PLUS a landed group decision
// row for a member. From here the two are identical, which is the property the
// whole lane rests on -- a group member applies exactly as a solo commit does,
// and recovery tells them apart by which marker it finds.
// The memo store, then the table, on the platter.
static bool commit_sync_rows(xbase::DbArea& A, std::string& why)
{
    if (auto* be = cli_memo::memo_backend_for(A)) {
        if (be->is_open()) {
            const auto fr = be->flush();
            if (!fr.ok) {
                why = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitMemoFlushStep, {{"detail", fr.error}});
                return false;
            }
            std::string e;
            if (!xbase::durable_sync(be->path(), &e)) {
                why = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitMemoSyncStep, {{"detail", e}});
                return false;
            }
        }
    }
    {
        std::string e;
        if (!xbase::durable_sync(A.filename(), &e)) {
            why = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitTableSyncStep, {{"detail", e}});
            return false;
        }
    }
    return true;
}

// CHUNKED COMMIT phase 1: MAKE ONE CHUNK DURABLE, THEN CLAIM IT. The order is
// the whole guarantee: memo store, then table, then index, then the K record.
// A durable K must never claim a row the platter does not hold; a crash before
// the K costs one repeated chunk, which update/delete redo makes harmless.
static bool commit_chunk_checkpoint(AreaCommitContext& ctx, bool maintain_index,
                                    std::uint64_t last_recno, std::string& why)
{
    xbase::DbArea& A = *ctx.A;
    if (!commit_sync_rows(A, why)) return false;
#if DOTTALK_HAS_XINDEX
    if (maintain_index) {
        auto& im = xindex::ensure_manager(A);
        std::string e;
        if (!im.commitBulkWrite(&e)) {
            why = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitIndexCommitStep, {{"detail", e}});
            return false;
        }
        if (!im.saveIndex(&e)) {
            why = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitIndexSaveStep, {{"detail", e}});
            return false;
        }
        if (!im.beginBulkWrite(&e)) {
            why = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitIndexReopenStep, {{"detail", e}});
            return false;
        }
    }
#else
    (void)maintain_index;
#endif
    if (!dottalk::table::journal_note_chunk_done(ctx.area0, last_recno)) {
        why = cli::coreout::message_text(dottalk::helpdata::MessageId::CommitJournalChunk);
        return false;
    }
    return true;
}

// The new rows an area has staged: distinct buffer keys, one row each.
static std::uint64_t staged_insert_count(int area0) {
    const auto& changes = dottalk::table::get_tb(area0).changes;
    std::uint64_t n = 0, last = 0;
    for (const auto& [key, entry] : changes) {
        if ((entry.dirty_flags & dottalk::table::CHANGE_INSERT) == 0 || (n != 0 && key == last)) continue;
        ++n;
        last = key;
    }
    return n;
}

// Before the C or P marker of a commit with new rows: tell the log where they
// will go (TBJ5, table_state.hpp), so that recovery writes each of them once.
// `ahead`: new rows of other members of this group that reach the same file first.
static bool note_insert_base(const AreaCommitContext& ctx, std::uint64_t ahead = 0) {
    if (staged_insert_count(ctx.area0) == 0) return true;
    // The rule appendBlank() numbers a new row by: the longer of the two counts.
    const std::uint64_t rows = std::max(ctx.A->recCount64(), ctx.A->fileRowCount64());
    return dottalk::table::journal_note_insert_base(ctx.area0, rows + ahead);
}

static CommitResult apply_area(AreaCommitContext& ctx, bool& covered)
{
    covered = false;
    xbase::DbArea& A     = *ctx.A;
    const int      area0 = ctx.area0;
    const bool     talk  = ctx.talk;
    const bool     interactive_rebuild = ctx.interactive_rebuild;

    auto& tb = dottalk::table::get_tb(area0);
    const auto& pending_before = ctx.pending_before;

    // The new rows this change already has in the table, by buffer key. When the
    // commit stops short of its end, those still buffered go back to the buffer,
    // and the next COMMIT finishes them there. The others are forgotten: a key
    // may be given to another new row later.
    struct Landed {
        dottalk::table::TableBuffer& tb;
        std::map<std::uint64_t, std::uint64_t> rows;
        ~Landed() {
            for (auto it = rows.begin(); it != rows.end();)
                it = tb.changes.count(it->first) ? std::next(it) : rows.erase(it);
            tb.landed = std::move(rows);
        }
    } landed{tb, std::move(tb.landed)};

    // The commit is decided: whatever stays buffered from here on is there to be
    // finished, not taken back, so ROLLBACK TO has nothing left to return to.
    tb.savepoints.clear();

    // SET INDEXTXN gate: maintain the index in-COMMIT only when the flag is ON
    // and the live backend can actually maintain itself. Default OFF reproduces
    // prior behavior.
    //
    // OPEN INDEX API (2026-08-01): this asks the backend what it CAN DO, not
    // what it IS. It previously read `im->isCdx()`, which had to be revisited
    // every time a backend was added or gained a capability -- and was already
    // wrong: CNX gained working upsert/erase in XIDX-TXN-02 M1 while this line
    // still excluded it, so a buffered CNX edit was never maintained here and
    // fell through to a full rebuild. Any backend that honestly reports
    // maintainsIncrementally() now participates, including a future SIX/SNX,
    // with no edit to this file.
    bool maintain_index = false;
#if DOTTALK_HAS_XINDEX
    xindex::IndexManager* im = nullptr;
    if (ctx.index_txn) {
        im = &xindex::ensure_manager(A);
        maintain_index = im->maintainsIncrementally();
    }
    if (maintain_index) {
        std::string berr;
        // OI-102: first take over what other programs saved to the index.
        if (!im->refreshIndex(&berr) || !im->beginBulkWrite(&berr)) {
            dottalk::table::set_dirty(area0, true);
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitIndexFinalizeFailedText);
            return {CommitStatus::FinalizeFailure, 0, 1};
        }
    }
#endif

    // Iterate unique recnos in the multimap.
    int applied_ok = 0;
    int applied_fail = 0;

    CommitKeyCounter key_counter;
    key_counter.off = cli_bulk_switched_off() || table_has_after_trigger(A);

    // Asked ONCE, of the lock store, not inferred from has_insert: an insert
    // commit takes the fence in phase 1 (insert_lock), and a commit inside an
    // outer FLOCK borrows it; both answer here as "held by me". An update-only
    // commit of two or more rows tries the same fence in phase 1 (DQ-0073) and
    // keeps its per-row record locks only when that was refused.
    bool table_lock_held = false;
    {
        xbase::locks::LockHolder holder;
        table_lock_held = xbase::locks::table_lock_holder(A, &holder) &&
                          holder.owner_id == xbase::locks::current_owner().id;
    }

    // CHUNKED COMMIT phase 1. Rows and bytes in the current chunk; a boundary
    // is only taken while every row so far applied, because a K record claims
    // EVERY recno up to its last one and a failed row is not applied.
    std::uint64_t chunk_n = 0;
    std::uint64_t chunk_b = 0;
    bool after_gap = false;   // the table lock was given back since the check
    const std::uint64_t row_bytes =
        static_cast<std::uint64_t>(A.recLength() > 0 ? A.recLength() : 1);

    for (auto it = tb.changes.begin(); it != tb.changes.end(); ) {
        const std::uint64_t recno = it->first;
        const auto range = tb.changes.equal_range(recno);

        const Agg agg = aggregate_for_recno(tb, recno);
        const auto at = landed.rows.find(recno);
        const bool ok = apply_one_recno(A, agg, talk, maintain_index, &key_counter,
                                        table_lock_held, at == landed.rows.end() ? 0 : at->second,
                                        after_gap ? area0 : -1);

        if (ok) {
            ++applied_ok;
            if ((agg.flags & dottalk::table::CHANGE_INSERT) != 0) {
                landed.rows[recno] = A.recno64();
                dottalk::table::journal_note_landed(area0, recno, A.recno64());
            }
            if (recno == A.newRowKey()) {
                if (ctx.restore && ctx.restore->on_new_row) ctx.restore->landed = A.recno64();
                A.forgetNewRow();
            }
            test_crash_point("apply-1");   // WM-9: one record applied, the rest not
            if (key_counter.reserve) key_counter.reserve_rest(A, tb, recno);
            it = tb.changes.erase(range.first, range.second);
        } else {
            ++applied_fail;
            // Keep the entries so the user can retry COMMIT.
            it = range.second;
        }

        if (ctx.chunk_rows == 0 || applied_fail != 0) continue;
        ++chunk_n;
        chunk_b += row_bytes;
        const bool boundary = chunk_n >= ctx.chunk_rows ||
                              (ctx.chunk_bytes != 0 && chunk_b >= ctx.chunk_bytes);
        if (!boundary || it == tb.changes.end()) continue;

        key_counter.store(A);   // before the lock is given back below
        std::string why;
        test_crash_point("chunk-before-checkpoint");
        if (!commit_chunk_checkpoint(ctx, maintain_index, recno, why)) {
            // DECIDED, PARTLY APPLIED, AND RESUMABLE. The C marker and every
            // earlier K are durable; the rows not yet applied stay buffered,
            // and the log is kept, so COMMIT again or the next USE finishes.
            dottalk::table::set_dirty(area0, true);
            dottalk::table::set_stale(area0, true);
            commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitCheckpoint,
                {{"ok", std::to_string(applied_ok)}, {"detail", why}, {"left", std::to_string(tb.record_count())}});
            return {CommitStatus::FinalizeFailure, applied_ok, 1};
        }
        test_crash_point("chunk-after-checkpoint");
        chunk_n = 0;
        chunk_b = 0;

        // THE GAP (ruling C-d). Give the table lock back so other sessions get
        // a turn, then take it again exactly as phase 1 did: table lock, else
        // per-row record locks.
        after_gap = true;
        take_update_fence(ctx);
        if (!ctx.insert_lock->ready) {
            covered = true;   // by the K just written
            dottalk::table::set_dirty(area0, true);
            commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitPaused,
                {{"chunk", std::to_string(dottalk::table::journal_chunks_done(area0))}, {"detail", ctx.insert_lock->error.empty() ? "" : " (" + ctx.insert_lock->error + ")"}, {"left", std::to_string(tb.record_count())}});
            return {CommitStatus::PartialRecordFailure, applied_ok, 1};
        }
        {
            xbase::locks::LockHolder holder;
            table_lock_held = xbase::locks::table_lock_holder(A, &holder) &&
                              holder.owner_id == xbase::locks::current_owner().id;
        }
#if DOTTALK_HAS_XINDEX
        if (maintain_index) (void)im->refreshIndex();   // OI-102: others had a turn
#endif
    }

    key_counter.store(A);

    if (applied_fail != 0) {
#if DOTTALK_HAS_XINDEX
        // Partial: applied records are durable + de-buffered; persist their index
        // edits to stay consistent -> commit the bulk. On failure, mark stale.
        if (maintain_index) {
            std::string cerr;
            if (!im->commitBulkWrite(&cerr)) dottalk::table::set_stale(area0, true);
        }
#endif
        // The rows that did land are in the table for good: recovery must not
        // write them again over what anybody changes from now on.
        if (std::string why; dottalk::table::is_persistent_enabled(area0) && commit_sync_rows(A, why))
            covered = dottalk::table::journal_note_waiting(area0) && landed.rows.empty();   // a W is not for new rows
        // Keep dirty/stale; buffer still contains remaining failed recnos.
        dottalk::table::set_dirty(area0, true);
        if (talk) {
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitPartialRemainingText,
                {{"ok", std::to_string(applied_ok)}, {"fail", std::to_string(applied_fail)}});
        } else {
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitPartialText,
                {{"ok", std::to_string(applied_ok)}, {"fail", std::to_string(applied_fail)}});
        }
        return {CommitStatus::PartialRecordFailure, applied_ok, applied_fail};
    }

    if (auto* mm = A.memoManagerPtr()) {
        std::string memo_err;
        if (!mm->flush(&memo_err)) {
            // COMMIT failed during memo flush: buffer retained for retry. The
            // DBF writes are idempotent, so restoring the original pending set
            // is safer than clearing state after a partial finalize failure.
#if DOTTALK_HAS_XINDEX
            if (maintain_index) { im->abortBulkWrite(); dottalk::table::set_stale(area0, true); }
#endif
            tb.changes = pending_before;
            covered = landed.rows.empty();   // every changed row waits, locked, again
            dottalk::table::set_dirty(area0, true);
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitMemoFlushFailedText,
                {{"detail", memo_err.empty() ? std::string{} : std::string(" (" + memo_err + ")")}});
            return {CommitStatus::FinalizeFailure, applied_ok, 1};
        }
    }

    // Legacy rebuild commands refuse a dirty TABLE state. Temporarily expose
    // the already-applied record stage as clean, then restore dirty state if
    // the rebuild does not prove success by clearing stale state.
    dottalk::table::set_dirty(area0, false);
    if (!auto_reindex_if_needed(A, area0, talk, interactive_rebuild, maintain_index)) {
#if DOTTALK_HAS_XINDEX
        if (maintain_index) { im->abortBulkWrite(); dottalk::table::set_stale(area0, true); }
#endif
        tb.changes = pending_before;
        covered = landed.rows.empty();   // every changed row waits, locked, again
        dottalk::table::set_dirty(area0, true);
        commit_msg(
            "COMMIT", dottalk::helpdata::MessageId::CommitIndexFinalizeFailedText);
        return {CommitStatus::FinalizeFailure, applied_ok, 1};
    }

#if DOTTALK_HAS_XINDEX
    // Commit the index bulk BEFORE the journal commit marker. On failure the DBF
    // is already applied; mark stale so BUILDLMDB reconciles.
    if (maintain_index) {
        std::string cerr;
        if (!im->commitBulkWrite(&cerr)) {
            dottalk::table::set_stale(area0, true);
            tb.changes = pending_before;
            covered = landed.rows.empty();   // every changed row waits, locked, again
            dottalk::table::set_dirty(area0, true);
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitIndexFinalizeFailedText);
            return {CommitStatus::FinalizeFailure, applied_ok, 1};
        }
    }

    // DURABILITY (XIDX-TXN-02 M2). commitBulkWrite() closes the backend's own
    // transaction; for a backend that maintains IN MEMORY -- CNX -- that is not
    // yet a write to the container. saveIndex() is that write. It is a no-op
    // success for backends that already wrote through (CDX/LMDB), so this costs
    // nothing on the path that does not need it.
    //
    // BEFORE the journal commit marker, for the same reason the bulk commit is:
    // the marker must not claim a commit whose index side has not landed.
    // On failure the container keeps CNX_HDRF_DIRTY, so a later open rebuilds
    // rather than trusting a half-written ordering, and the buffer is retained
    // for retry exactly as the other finalize failures do.
    if (maintain_index) {
        std::string serr;
        if (test_point_armed("fail-index-save") || !im->saveIndex(&serr)) {
            dottalk::table::set_stale(area0, true);
            tb.changes = pending_before;
            covered = landed.rows.empty();   // every changed row waits, locked, again
            dottalk::table::set_dirty(area0, true);
            commit_msg(
                "COMMIT", dottalk::helpdata::MessageId::CommitIndexFinalizeFailedText);
            return {CommitStatus::FinalizeFailure, applied_ok, 1};
        }
    }
#endif

    // THE LAST MOMENT THE TRANSACTION EXISTS IN TWO PLACES.
    //
    // apply_one_recno ends at writeCurrent()/deleteCurrent(), which reach
    // io().flush() -- the OS page cache and NO FURTHER. journal_note_commit
    // below DELETES the redo log. Between those two facts sat a window in which
    // a power cut lost the rows AND the log that could have replayed them.
    //
    // THE COMMENT THAT USED TO DEFER THIS said std::fstream does not expose the
    // OS handle portably. That was true at AIF-023 (2026-07-19) and stopped
    // being binding on 2026-08-31: xbase::durable_sync opens a SECOND HANDLE BY
    // PATH, so the fstream is not in the way. See AIF-161 -- verifying that an
    // obstacle is still literally true is not verifying that it is still
    // binding.
    //
    // GATED ON PERSISTENCE, deliberately. This sync exists to protect the
    // LOG-DELETION invariant, and RamOnly has no log. The default path pays
    // nothing, exactly as AIF-023 left it.
    //
    // ON FAILURE: report, mark stale, and DO NOT DELETE THE LOG. The rows are
    // applied and correct; the log replays idempotently at the next USE, so a
    // surviving log costs one repeat and a deleted one costs the transaction.
    // KNOWN BOUND, CLOSED BY AIF-178 M1: journal_note_buffer_on used to open
    // with "wb", so the NEXT transaction on this area truncated the retained
    // log. It now refuses to start over a log that carries a commit or prepare
    // marker, and the refusal makes journal_begin_commit fail, so nothing can
    // commit until USE has replayed the kept log.
    //
    // std::cout rather than the catalogue matches the three shipped
    // durable_sync warnings in cmd_workspace.cpp.
    bool dbf_durable = true;
    if (dottalk::table::is_persistent_enabled(area0)) {
        // AIF-178 M2. THE MEMO STORE FIRST, THEN THE TABLE. The memo flush
        // above reaches the OS and no further, and nothing synced the sidecar
        // before the log was deleted -- so a power cut after this commit could
        // lose a memo object that a committed row names (the WAL carries only
        // the object id; AIF-061). include/xbase/durable.hpp states the order:
        // payload before row, or the row can reach the platter first. A failed
        // memo sync is handled exactly like a failed table sync: the log is
        // KEPT and replays at the next USE, which is idempotent.
        //
        // NOT CLAIMED: memo atomicity. Replay still cannot re-create a memo
        // object that never reached the store; that is AIF-061 M1 (an M
        // record), untouched here. This closes the window in which the object
        // DID reach the store and was lost anyway.
        //
        // WHICH FILE. The store a memo REPLACE writes is the backend memo_auto
        // binds to this area (cli_memo::memo_backend_for) -- the x64 DTX object
        // store. It is NOT DbArea::memoPath(), which names a co-located
        // .fpt/.dbt only, and NOT the area's MemoManager, whose backend pointer
        // is never set on the area-bound constructor (memo_manager.cpp), so the
        // mm->flush() above is a no-op for every area (recorded as F-3 in the
        // AIF-178 closeout, not changed here). Flush that backend to the OS,
        // then sync its file.
        {
            std::string mp;
            std::string memo_err;
            if (auto* be = cli_memo::memo_backend_for(A)) {
                if (be->is_open()) {
                    const auto fr = be->flush();
                    if (!fr.ok) memo_err = fr.error;
                    mp = be->path();
                }
            }
            if (!memo_err.empty()) {
                dbf_durable = false;
                dottalk::table::set_stale(area0, true);
                commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitFlushWarning,
                    {{"ok", std::to_string(applied_ok)}, {"detail", memo_err}});
                mp.clear();
            }
            if (!mp.empty() && !xbase::durable_sync(mp, &memo_err)) {
                dbf_durable = false;
                dottalk::table::set_stale(area0, true);
                commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitMemoSyncWarning,
                    {{"ok", std::to_string(applied_ok)}, {"detail", memo_err}});
            }
        }
        std::string sync_err;
        if (dbf_durable && !xbase::durable_sync(A.filename(), &sync_err)) {
            dbf_durable = false;
            dottalk::table::set_stale(area0, true);
            commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitTableSyncWarning,
                {{"ok", std::to_string(applied_ok)}, {"detail", sync_err}});
        }
    }

    // Persistent TABLE BUFFER stub hook. A future implementation must return
    // false when the durable journal cannot record/finalize the commit.
    if (dbf_durable && !dottalk::table::journal_note_commit(area0)) {
        tb.changes = pending_before;
        covered = landed.rows.empty();   // every changed row waits, locked, again
        dottalk::table::set_dirty(area0, true);
        commit_msg(
            "COMMIT", dottalk::helpdata::MessageId::CommitJournalFinalizeFailedText);
        return {CommitStatus::FinalizeFailure, applied_ok, 1};
    }
    if (!dbf_durable) dottalk::table::journal_leave_to_recovery(area0);

#if DOTTALK_HAS_XINDEX
    // Invalidate CLI order/nav caches so ordered browsers/relations rebuild from
    // the maintained index (DbTupleStream materializes from it). Best-effort.
#if !defined(SQLSEL_CORE_ONLY)
    if (maintain_index) orderhooks::reconcile_after_mutation(A);
#endif
#endif

    // DQ-0149 K4: the whole area is applied; the key index follows.
    dottalk::keys::index_after_write(A, ctx.key_changes);
    ctx.key_changes.clear();

    tb.clear();
    dottalk::table::set_dirty(area0, false);
    dottalk::table::set_stale(area0, false);
    dottalk::table::clear_stale_fields(area0);

    if (talk) commit_msg(
        "COMMIT", dottalk::helpdata::MessageId::CommitCompleteText,
        {{"ok", std::to_string(applied_ok)}});
    return {CommitStatus::Complete, applied_ok, 0};
}

// The locks of the rows that landed go when the command ends. If the log would
// still write such a row, it has to keep other programs out by itself.
static CommitResult commit_apply_area(AreaCommitContext& ctx)
{
    bool covered = false;   // recovery leaves the rows that landed alone, or they are still locked
    const CommitResult r = apply_area(ctx, covered);
    if (r.status != CommitStatus::Complete)
        dottalk::table::journal_note_unfinished(ctx.area0, !covered);
    return r;
}

// The solo path, unchanged in behaviour and now expressed as the same three
// steps a group takes with N=1: prepare, write the marker, apply. Every
// existing COMMIT arm runs through here, which is what makes those arms the
// regression net for the split rather than a separate test having to be it.
// C-j: a chunked COMMIT on a TABLE ON (RAM-only) area turns the redo journal
// on for the length of this commit, journals every buffered change, and lets
// the ordinary write-ahead path (C marker, syncs, delete-after-apply) do the
// rest. The mode goes back to RAM-only ONLY when the log is gone: a kept log
// is a decided transaction, and leaving the area journaled is what makes the
// next COMMIT finish it instead of committing past it.
struct CommitJournalBorrow {
    int  area0 = -1;
    bool borrowed = false;
    bool decided  = false;   // the C marker is durable (set by commit_one_area)

    bool begin(xbase::DbArea& A, int a0) {
        using dottalk::table::BufferPersistenceMode;
        if (dottalk::table::is_persistent_enabled(a0)) return true;   // already journaled
        dottalk::table::set_persistence_mode(a0, BufferPersistenceMode::RamJournal);
        area0 = a0;
        borrowed = true;
        bool ok = dottalk::table::journal_note_buffer_on(a0, A.filename());
        if (ok) {
            const auto& tb = dottalk::table::get_tb_const(a0);
            for (const auto& kv : tb.changes) {
                if (!dottalk::table::journal_note_change(a0, kv.second)) { ok = false; break; }
            }
        }
        if (!ok) {
            (void)dottalk::table::journal_note_rollback(a0);
            dottalk::table::set_persistence_mode(a0, BufferPersistenceMode::RamOnly);
            borrowed = false;
        }
        return ok;
    }
    ~CommitJournalBorrow() {
        if (!borrowed) return;
        if (!decided) {
            // Never reached the decision: the borrowed log holds nothing a
            // recovery should replay, so discard it as ROLLBACK would.
            (void)dottalk::table::journal_note_rollback(area0);
            dottalk::table::set_persistence_mode(area0,
                dottalk::table::BufferPersistenceMode::RamOnly);
            return;
        }
        if (dottalk::table::journal_path(area0).empty()) {
            dottalk::table::set_persistence_mode(area0,
                dottalk::table::BufferPersistenceMode::RamOnly);
        } else {
            commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitKeepJournal);
        }
    }
};

// AIF-184 FK2: the foreign keys of everything this transaction is about to
// write, asked after every member is prepared (locks held, new rows complete,
// BEFORE triggers done) and before any marker or journal decision. The members
// are looked at together, so a parent and its first child commit in one
// transaction, and so do the deletes of both. `holds` keeps the parent tables
// locked until the rows are applied. A table with no foreign key costs one
// look at its database's catalog.
static dottalk::fkeys::Verdict commit_foreign_keys(std::vector<AreaCommitContext*>& members,
                                                   dottalk::fkeys::HoldsPtr& holds,
                                                   std::string& why)
{
    std::vector<dottalk::fkeys::TableChange> group;
    for (const AreaCommitContext* ctx : members) {
        if (!dottalk::fkeys::governs(*ctx->A)) continue;
        dottalk::fkeys::TableChange t;
        t.A = ctx->A;
        const auto& tb = dottalk::table::get_tb_const(ctx->area0);
        for (auto it = tb.changes.begin(); it != tb.changes.end();
             it = tb.changes.upper_bound(it->first)) {
            const Agg agg = aggregate_for_recno(tb, it->first);
            dottalk::fkeys::RowChange r;
            r.insert = (agg.flags & dottalk::table::CHANGE_INSERT) != 0;
            r.deleted = (agg.flags & dottalk::table::CHANGE_DELETE) != 0;
            r.recno = r.insert ? 0 : it->first;
            r.row.from_current = !r.insert;
            for (const auto& [f1, v] : agg.field_values) {
                const auto n = agg.field_null.find(f1);
                if (n != agg.field_null.end() && n->second) r.row.nulls.insert(f1);
                else r.row.values[f1] = v;
            }
            t.rows.push_back(std::move(r));
        }
        group.push_back(std::move(t));
    }
    if (group.empty()) return dottalk::fkeys::Verdict::Ok;
    const auto v = dottalk::fkeys::check(group, holds, why);
    if (v == dottalk::fkeys::Verdict::Ok) return v;
    for (AreaCommitContext* ctx : members) {
        dottalk::table::set_dirty(ctx->area0, true);
        ctx->rule_refusal = why;
    }
    commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitRefusedKept, {{"detail", why}});
    return v;
}

// When a commit ends, however it ends, the records whose changes have left the
// buffer are let go; the ones still waiting stay locked (AIF-162).
struct RowLockSettle {
    explicit RowLockSettle(std::vector<int> value) : slots(std::move(value)), committing(slots) {}
    ~RowLockSettle() {
        for (const int slot : slots) {
            try { dottalk::table::settle_row_locks(slot); } catch (...) {}
        }
    }
    RowLockSettle(const RowLockSettle&) = delete;
    RowLockSettle& operator=(const RowLockSettle&) = delete;
    std::vector<int> slots;
    dottalk::table::CommittingScope committing;
};

static CommitResult commit_one_area(xbase::DbArea& A,
                                    int area0,
                                    bool talk,
                                    bool interactive_rebuild,
                                    bool index_txn)
{
    AreaCommitContext ctx;
    ctx.A                   = &A;
    ctx.area0               = area0;
    ctx.talk                = talk;
    ctx.interactive_rebuild = interactive_rebuild;
    ctx.index_txn           = index_txn;   // WM-3e-2b: SET INDEXTXN, read by the caller

    // CHUNKED COMMIT phase 1 (rulings C-a..C-k, 2026-12-17 PT). Only an
    // update/delete commit of ONE table with more rows than one chunk is
    // chunked; everything else applies exactly as before.
    CommitJournalBorrow borrow;
    {
        auto& tb = dottalk::table::get_tb(area0);
        const long rows_setting = cli::Settings::commitChunkRows();
        const bool has_insert = std::any_of(tb.changes.begin(), tb.changes.end(),
            [](const auto& e) {
                return (e.second.dirty_flags & dottalk::table::CHANGE_INSERT) != 0;
            });
        // A table with an enforced foreign key applies as one chunk: the lock
        // is given up between chunks, and the check's answer goes with it.
        if (rows_setting > 0 && !has_insert && !dottalk::table::journal_is_prepared(area0) &&
            !dottalk::fkeys::governs(A) &&
            tb.record_count() > static_cast<std::size_t>(rows_setting)) {
            // C-j: A CHUNKED COMMIT ALWAYS JOURNALS. A checkpoint with no
            // journal recovers nothing, and plain TABLE ON writes none.
            if (borrow.begin(A, area0)) {
                ctx.chunk_rows  = static_cast<std::uint64_t>(rows_setting);
                ctx.chunk_bytes = static_cast<std::uint64_t>(cli::Settings::commitChunkMb())
                                * 1024u * 1024u;
            } else if (talk) {
                commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitSingleChunk);
            }
        }
    }

    const CommitResult prep = commit_prepare_area(ctx);
    if (!ctx.prepared) return prep;

    dottalk::fkeys::HoldsPtr fkey_holds;
    {
        std::vector<AreaCommitContext*> self{&ctx};
        std::string why;
        const auto v = commit_foreign_keys(self, fkey_holds, why);
        if (v != dottalk::fkeys::Verdict::Ok) return {CommitStatus::RefusedByRule, 0, 0};
    }

    // Write-ahead: durably fsync the redo log + COMMIT marker BEFORE applying the
    // buffered changes to the DBF. If the durable sync fails, abort the commit and
    // keep the buffer intact (RamOnly mode returns true and is unaffected).
    std::uint64_t unread = 0;
    const bool checked = dottalk::table::journal_note_rows_before(A, area0, &unread);
    if (unread != 0) {
        dottalk::table::set_dirty(area0, true);
        commit_msg("COMMIT", dottalk::helpdata::MessageId::CommitRefusedKept, {{"detail", unread_row(unread)}});
        return {CommitStatus::FinalizeFailure, 0, 1};
    }
    if (!checked || !note_insert_base(ctx) ||
        !dottalk::table::journal_begin_commit(area0)) {
        dottalk::table::set_dirty(area0, true);
        commit_msg(
            "COMMIT", dottalk::helpdata::MessageId::CommitJournalFinalizeFailedText);
        return {CommitStatus::FinalizeFailure, 0, 1};
    }
    borrow.decided = true;

    return commit_apply_area(ctx);
}

} // namespace

namespace cli { namespace commit {

// ---------------------------------------------------------------------------
// ONE DECISION THAT SPANS N JOURNALS (AIF-160).
//
// DEFINED OUTSIDE THE ANONYMOUS NAMESPACE so something can prove it runs. The
// contract, and why it is exported at all, is in include/cli/table_buffer.hpp.
// It still uses the file-local halves above -- AreaCommitContext,
// commit_prepare_area, commit_apply_area -- which stay internal: the PHASES are
// this file's business, the DECISION is the lane's.
//
// TWO-PASS TRIGGERS, ruled 2026-09-11. Every BEFORE trigger fires in pass 1,
// before any area prepares, so a veto costs one pass and ZERO durable writes.
// Firing them at prepare would make a veto throw away prepares already synced
// to platter. This is cmd_commit.cpp's own all-or-nothing-per-area doctrine
// raised one level: all-or-nothing per GROUP.
//
// THE ONLY INSTANT THAT MATTERS is decide_committed below. Before it, N durable
// prepares are N nothings and every one of them is discarded by presumed abort.
// After it, the group is true and every member's apply is replayable from its
// own journal. There is no third state, which is the entire point.
//
// ABORT IS PERFORMED, NOT LEFT. Presumed abort is the RECOVERY rule, for a
// process killed between prepare and decide. This process holds every member
// open and knows the group failed, so it discards the prepared spans itself
// rather than leaving them for some future USE to notice.
GroupCommitResult commit_group(const std::vector<GroupMember>& members,
                               const CommitOptions& options)
{
    const bool talk                = options.talk;
    const bool interactive_rebuild = options.interactive_rebuild;
    const CommitSinkScope sink(options.out);
    GroupCommitResult out;
    std::vector<int> slots;
    for (const auto& m : members) slots.push_back(m.area0);
    const RowLockSettle settle(std::move(slots));   // after the table fences are gone

    // ---- PASS 1: locks, snapshots, and EVERY before-trigger ---------------
    std::vector<AreaCommitContext> ctxs(members.size());
    for (std::size_t i = 0; i < members.size(); ++i) {
        ctxs[i].A                   = members[i].A;
        ctxs[i].area0               = members[i].area0;
        ctxs[i].talk                = talk;
        ctxs[i].interactive_rebuild = interactive_rebuild;
        ctxs[i].index_txn           = options.index_txn;

        const CommitResult r = commit_prepare_area(ctxs[i]);
        if (ctxs[i].prepared) continue;

        // An EMPTY buffer is not a refusal. It contributes nothing and is
        // simply not a member -- dropping it is what keeps `members` equal to
        // the number of P records that will exist.
        if (r.status == CommitStatus::NoChanges) continue;

        // Anything else IS a refusal, and nothing has been written yet: no
        // journal marker, no member rows, no decision. The guards release as
        // ctxs unwinds.
        out.error = cli::coreout::message_text(dottalk::helpdata::MessageId::GroupCommitPassOne);
        // WM-4c: a refused commit fence is contention, the one retryable
        // pass-1 refusal. A trigger veto or a failed snapshot is not.
        out.contention = ctxs[i].insert_lock.has_value() && !ctxs[i].insert_lock->ready;
        if (r.status == CommitStatus::RefusedByRule) {
            out.rule_refused = true;
            out.error += " (" + ctxs[i].rule_refusal + ")";
        }
        return out;
    }

    std::vector<std::size_t> live;
    for (std::size_t i = 0; i < ctxs.size(); ++i)
        if (ctxs[i].prepared) live.push_back(i);

    out.members = static_cast<int>(live.size());
    if (live.empty()) { out.committed = true; return out; }   // nothing to do

    dottalk::fkeys::HoldsPtr fkey_holds;   // released once every member is applied
    {
        std::vector<AreaCommitContext*> all;
        for (const std::size_t i : live) all.push_back(&ctxs[i]);
        std::string why;
        const auto v = commit_foreign_keys(all, fkey_holds, why);
        if (v != dottalk::fkeys::Verdict::Ok) {
            out.error = "group aborted in pass 1 -- a member refused before any durable write (" + why + ")";
            out.contention = v == dottalk::fkeys::Verdict::Busy;
            out.rule_refused = !out.contention;
            return out;
        }
    }

    // ---- ONE MEMBER: ONE-PHASE COMMIT (owner ruling 2026-12-15) -----------
    //
    // A group of one needs no coordinator. Its own journal's `C <count>`
    // marker is already a single durable decision -- the one plain COMMIT has
    // always written -- so the P record, the members row and the decision row
    // would be a second and third spelling of a fact the journal states alone.
    // This is the standard one-phase optimisation of two-phase commit (X/Open
    // XA's TMONEPHASE). What it saves is measured, not argued: three fsyncs
    // and two SYS table locks per statement, and one permanent row in each of
    // sys/GROUPS and sys/GROUPMEM, which retention (ruled, not built) would
    // otherwise never reclaim. Two or more members still decide in the log.
    //
    // THE CRASH POINTS KEEP THEIR MEANING. "prepare" fires before anything
    // durable decides (presumed abort, as for a P with no decision row) and
    // "decision" fires after the C marker is durable and before apply
    // (recovery replays, as for a decided P).
    if (live.size() == 1) {
        const std::size_t i = live.front();
        test_crash_point("prepare");
        std::uint64_t unread = 0;
        if (!dottalk::table::journal_note_rows_before(*ctxs[i].A, ctxs[i].area0, &unread) || !note_insert_base(ctxs[i]) ||
            !dottalk::table::journal_begin_commit(ctxs[i].area0)) {
            dottalk::table::journal_note_rollback(ctxs[i].area0);
            dottalk::table::set_dirty(ctxs[i].area0, true);
            out.error = cli::coreout::message_text(dottalk::helpdata::MessageId::GroupCommitMarker);
            if (unread != 0) out.error += " (" + unread_row(unread) + ")";
            return out;
        }
        // The log now replays at the next USE if apply fails; teardown must
        // not delete it. Same ownership transfer as a decided P.
        (void)dottalk::table::journal_note_decided(ctxs[i].area0);
        test_crash_point("decision");

        out.committed = true;
        const CommitResult r = commit_apply_area(ctxs[i]);
        if (r.status == CommitStatus::FinalizeFailure && r.applied_ok > 0)
            dottalk::table::forget_row_contents(ctxs[i].area0);
        out.applied_ok  += r.applied_ok;
        out.applied_bad += r.applied_fail;
        if (r.status != CommitStatus::Complete) {
            out.error = cli::coreout::message_text(dottalk::helpdata::MessageId::GroupCommitReplay);
        }
        return out;
    }

    // ---- The group's identity, and the members table ----------------------
    const std::string key = dottalk::group::mint_group_key();
    std::vector<std::string> member_paths;
    member_paths.reserve(live.size());
    for (const std::size_t i : live) member_paths.push_back(ctxs[i].A->filename());

    // Written BEFORE any prepare and deliberately NOT synced -- it is off the
    // critical path. Losing it is safe by construction: with no member rows,
    // retirement cannot establish that this group settled, so it keeps the
    // decision row. The conservative direction without anything choosing it.
    std::string merr;
    (void)dottalk::group::record_members(key, member_paths, &merr);

    // ---- PASS 2: N durable prepares, still N nothings ---------------------
    std::size_t prepared_through = 0;
    bool all_prepared = true;
    std::uint64_t unread = 0;
    for (const std::size_t i : live) {
        // Two areas on one file: this one's new rows follow the earlier one's.
        std::uint64_t ahead = 0;
        bool past_it = false, shared_file = false;
        for (const std::size_t other : live) {
            if (other == i) { past_it = true; continue; }
            std::error_code ec;
            if (!std::filesystem::equivalent(ctxs[other].A->filename(), ctxs[i].A->filename(), ec) || ec) continue;
            shared_file = true;
            if (!past_it) ahead += staged_insert_count(ctxs[other].area0);
        }
        // Two areas on one file may change the same row, one after the other:
        // what it held before is then no test, and recovery replays both.
        if ((!shared_file && !dottalk::table::journal_note_rows_before(*ctxs[i].A, ctxs[i].area0, &unread)) ||
            !note_insert_base(ctxs[i], ahead) || !dottalk::table::journal_begin_prepare(
                ctxs[i].area0, key, static_cast<int>(live.size()))) {
            all_prepared = false;
            break;
        }
        ++prepared_through;
    }

    if (!all_prepared) {
        // NO DECISION ROW WAS WRITTEN, so every span above is already dead by
        // presumed abort. Discard them anyway -- see "abort is performed".
        //
        // INCLUSIVE OF THE ONE THAT FAILED, which is the whole reason for the
        // +1. prepared_through counts SUCCESSES, so live[prepared_through] is
        // the member whose prepare returned false -- and that member is the one
        // most likely to have left something on disk, not the least:
        // journal_begin_prepare can fail AFTER promoting the header, after the
        // seek back to end, on a partial fwrite of the marker, or in
        // wal_durable_sync. Stopping before it left the only residue anyone
        // would have to clean.
        //
        // The malformed-P residue is the expensive one. A torn P line is
        // "neither marker" and the reader discards it, which is fine; a
        // COMPLETE but unsynced P for a group that never decided is presumed
        // abort, also fine. But a P record that parses short -- key and no
        // member count -- is REFUSED AND PRESERVED, so it warns on every USE of
        // that table forever. That is the regression the empty-log branch was
        // added to avoid, in a different shape.
        //
        // It also restores the dirty flag for that member. Every other member
        // gets its buffer marked dirty again so the user can correct and retry;
        // the asymmetry was the tell that this index had been dropped rather
        // than excluded.
        //
        // journal_note_rollback is safe on an area whose journal never opened:
        // it removes a path that may not exist and clears state that may
        // already be clear.
        const std::size_t through = std::min(prepared_through + 1, live.size());
        for (std::size_t n = 0; n < through; ++n) {
            dottalk::table::journal_note_rollback(ctxs[live[n]].area0);
            dottalk::table::set_dirty(ctxs[live[n]].area0, true);
        }
        out.error = cli::coreout::message_text(dottalk::helpdata::MessageId::GroupCommitPassTwo);
        if (unread != 0) out.error += " (" + unread_row(unread) + ")";
        return out;
    }

    test_crash_point("prepare");   // WM-9: every P durable, no decision

    // ---- THE DECISION. One row, one fsync, one instant. -------------------
    std::string derr;
    if (!dottalk::group::decide_committed(key, static_cast<int>(live.size()), &derr)) {
        for (const std::size_t i : live) {
            dottalk::table::journal_note_rollback(ctxs[i].area0);
            dottalk::table::set_dirty(ctxs[i].area0, true);
        }
        out.error = cli::coreout::message_text(dottalk::helpdata::MessageId::GroupCommitDecision, {{"detail", derr}});
        return out;
    }

    // THE JOURNALS STOP BEING THIS TRANSACTION'S TO DELETE, HERE.
    //
    // One line per member, and it is the transfer of ownership described on
    // BufferJournalInfo::decided. A member whose apply fails below keeps its
    // journal ON PURPOSE -- the decision row exists, the P record is there, and
    // the next USE replays it -- and every teardown path in the tree reaches
    // journal_note_rollback, which would std::remove exactly that file.
    //
    // Marking is done in its own pass rather than inside the apply loop below,
    // because the apply loop can fail and this cannot be conditional on it: the
    // group is true for every member the instant decide_committed returned, not
    // member by member as each one finishes.
    for (const std::size_t i : live) {
        (void)dottalk::table::journal_note_decided(ctxs[i].area0);
    }
    test_crash_point("decision");   // WM-9: decided, nothing applied

    // ---- PASS 3: from here the group IS committed -------------------------
    // A failure below is a member that has not yet APPLIED a transaction that
    // has already COMMITTED. That is not a lost commit: the member's journal
    // still carries its P record and the decision row exists, so the next USE
    // of that table replays it. This is the one place where reporting a failure
    // and losing data are genuinely different things.
    out.committed = true;
    for (const std::size_t i : live) {
        const CommitResult r = commit_apply_area(ctxs[i]);
        if (r.status == CommitStatus::FinalizeFailure && r.applied_ok > 0)
            dottalk::table::forget_row_contents(ctxs[i].area0);
        out.applied_ok  += r.applied_ok;
        out.applied_bad += r.applied_fail;
        if (r.status != CommitStatus::Complete && out.error.empty()) {
            out.error = cli::coreout::message_text(dottalk::helpdata::MessageId::GroupCommitMemberReplay);
        }
    }
    return out;
}

}} // namespace cli::commit

namespace cli { namespace commit {

// WM-3e-2b (AIF-177): the solo commit with its inputs stated. cmd_COMMIT and
// COMMIT ALL call this with SET TALK and SET INDEXTXN as they read them; the
// verdict mapping is the one commit_area() always did.
Outcome commit_one(xbase::DbArea& A, int area0, const CommitOptions& options)
{
    const CommitSinkScope sink(options.out);
    const RowLockSettle settle({area0});
    const CommitResult result = commit_one_area(
        A, area0, options.talk, options.interactive_rebuild, options.index_txn);
    if (result.status == CommitStatus::FinalizeFailure && result.applied_ok > 0)
        dottalk::table::forget_row_contents(area0);

    Outcome out;
    out.applied_ok   = result.applied_ok;
    out.applied_fail = result.applied_fail;
    switch (result.status) {
        case CommitStatus::NoChanges:            out.verdict = Verdict::NoChanges;            break;
        case CommitStatus::Complete:             out.verdict = Verdict::Complete;             break;
        case CommitStatus::PartialRecordFailure: out.verdict = Verdict::PartialRecordFailure; break;
        case CommitStatus::FinalizeFailure:      out.verdict = Verdict::FinalizeFailure;      break;
        case CommitStatus::RefusedByTrigger:     out.verdict = Verdict::RefusedByTrigger;     break;
        case CommitStatus::RefusedByRule:        out.verdict = Verdict::RefusedByRule;        break;
        case CommitStatus::RefusedByConflict:    out.verdict = Verdict::RefusedByConflict;    break;
    }
    return out;
}

}} // namespace cli::commit
