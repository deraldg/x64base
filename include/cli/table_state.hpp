// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// cli/table_state.hpp
#pragma once

#include <cstdint>
#include <cstdio>
#include <vector>
#include <map>
#include <set>
#include <array>
#include <stdexcept>
#include <string>

#include "xbase.hpp"  // for xbase::MAX_AREA
#include <memory>     // WM-3d: TableStateStorePtr

namespace xbase { class DbArea; namespace locks { struct Owner; } }

namespace dottalk::table {

// ─────────────────────────────────────────────────────────────────────────────
// Constants & Types
// ─────────────────────────────────────────────────────────────────────────────

// Field cap derives from the one build-vector authority (AIF-044) instead of an
// independent literal, so the table-buffer bit-array width (kWords) can never silently
// disagree with xbase::MAX_FIELDS again. The static_assert enforces the invariant that
// was previously only a comment ("must always agree with xbase::MAX_FIELDS").
constexpr int kMaxFields = static_cast<int>(dottalk::build::max_fields);
constexpr int kWords     = (kMaxFields + 63) / 64;
static_assert(kMaxFields == static_cast<int>(xbase::MAX_FIELDS),
              "table-buffer kMaxFields must equal engine xbase::MAX_FIELDS (AIF-044)");

// Change operation bit flags
enum ChangeType : std::uint64_t {
    CHANGE_INSERT = 1ULL << 0,
    CHANGE_UPDATE = 1ULL << 1,
    CHANGE_DELETE = 1ULL << 2,
};

// Single change record
struct ChangeEntry {
    std::uint64_t              recno         = 0;   // RECNO64: 1-based; 0 = unset
    std::uint64_t              dirty_flags   = 0;
    std::uint64_t              priority      = 0;       // write sequence: higher = newer; 0 = unset (WM-4a)
    std::uint64_t              field_bits[kWords]{};
    std::map<int, std::string> new_values;              // field1 → new value
    // AIF-169 P3b: fields staged as SQL NULL. A field here ALSO has a
    // new_values entry holding "" -- so a consumer that predates NULL still
    // sees the field as changed and, at worst, a blank -- and a NULL-aware
    // consumer asks this set first. A later value write for the field
    // removes it; a later NULL write adds it back.
    std::set<int>              null_fields;
    bool is_null(int field1) const { return null_fields.count(field1) != 0; }
};

// Where the redo log of an area ended at one moment (see journal_mark below).
struct JournalMark {
    bool          valid {false};
    bool          journaling {false};
    long long     offset {0};
    std::uint64_t change_count {0};
    std::uint64_t log_id {0};       // which log the offset is in
};

// A named point in one area's waiting changes (SAVEPOINT; the rules are in
// cli/table_savepoint.hpp).
struct Savepoint {
    std::string   name {};          // upper case
    std::uint64_t mark {0};         // the first write sequence after it
    JournalMark   journal {};
};

// Per-area change buffer
class TableBuffer {
public:
    static constexpr size_t kMaxChanges = dottalk::build::table_buffer::max_changes; // AIF-044

    // The one refusal text when add_change returns 0 because the buffer holds
    // kMaxChanges distinct records. Callers must report it and fail the
    // command: a refused change that reports success is lost data.
    static std::string full_message() {
        return "table buffer is full (" + std::to_string(kMaxChanges) +
               " records); COMMIT, then continue";
    }

    bool                            history_enabled = false;  // true = keep full history, false = keep only latest
    std::multimap<std::uint64_t, ChangeEntry> changes;
    // Buffered new rows an unfinished COMMIT already appended: buffer key -> recno.
    // The next COMMIT writes them there instead of appending them again.
    std::map<std::uint64_t, std::uint64_t> landed;
    std::uint64_t                   next_priority = 0;   // next write sequence; never wraps (WM-4a)

    // SAVEPOINT, oldest first. A savepoint needs every write kept apart, so the
    // first one turns history on; history_for_savepoints remembers to turn it
    // off again when the buffer empties.
    std::vector<Savepoint>          savepoints;
    bool                            history_for_savepoints = false;

    bool empty() const { return changes.empty(); }

    void clear() {
        changes.clear();
        landed.clear();
        next_priority = 0;
        savepoints.clear();
        if (history_for_savepoints) history_enabled = false;
        history_for_savepoints = false;
    }

    // Returns the priority assigned to the resulting entry: in history mode the
    // new per-write sequence (1, 2, 3, ... a 64-bit count that does not wrap;
    // WM-4a, AIF-177), in non-history mode 1. 0 means "not added"
    // (buffer full). Callers use this to journal full-fidelity retained edits.
    // make_null (AIF-169 P3b) stages field1 as SQL NULL; new_value is ignored.
    // capacity_prechecked: the caller has already proven, for its WHOLE
    // batch, that record_count() plus the batch's new records stays within
    // kMaxChanges (SQLSEL's stage_dml_rows_body does, before its first row).
    // The per-call check is then skipped. Without it, history mode re-counted
    // every distinct record (O(n)) on every new record once the ENTRY count
    // reached kMaxChanges: a 2-field INSERT went quadratic past 5,000 rows
    // (measured 2026-12-15 PT, Linux: 5,000 rows 44 ms, 6,000 264 ms,
    // 10,000 2.7 s).
    std::uint64_t add_change(std::uint64_t recno, std::uint64_t flags,
                   const std::uint64_t* source_field_bits = nullptr,
                   int field1 = 0, const std::string& new_value = "",
                   bool make_null = false,
                   bool capacity_prechecked = false);

    // WM-4b (AIF-177). The distinct records held: the capacity unit since WM-4a.
    std::size_t record_count() const;

    // WM-4b. One record's entries merged the way COMMIT folds them: flags and
    // field bits OR'd, and per field the newest write wins (a NULL write and a
    // value write displace each other). False when the record holds nothing.
    bool fold_record(std::uint64_t recno, ChangeEntry& out) const;

    // WM-4b statement savepoint. Drops every entry whose write sequence is at
    // or after `mark` (a value of next_priority read before the statement
    // staged anything). Meaningful in history mode only: snapshot entries all
    // carry 1. Returns the number of entries dropped.
    std::size_t drop_from(std::uint64_t mark);
};

// Per-area state
enum class BufferPersistenceMode {
    RamOnly = 0,
    RamJournal = 1,
};

struct BufferJournalInfo {
    BufferPersistenceMode mode {BufferPersistenceMode::RamOnly};
    std::string           path {};
    bool                  open {false};
    std::FILE*            fp {nullptr};       // append-only .tbj handle while open
    std::uint64_t         change_count {0};   // redo records since the log opened
    std::uint64_t         log_id {0};         // a new number each time a log is opened
    // The version the header on disk declares right now. A log is promoted in
    // place by what it comes to contain (P -> TBJ2, a NULL token -> TBJ3) and
    // is never demoted, so each promotion writes max(current, wanted).
    int                   header_version {1};

    // ---- WHOSE TRANSACTION IS THIS, AND IS IT STILL OURS TO REVERSE? -------
    //
    // AIF-160. Two bits that turn this struct into a state machine, because a
    // grouped transaction has a state a single-table one never had: DECIDED BUT
    // NOT YET APPLIED.
    //
    //   prepared   a P record has been written. Set by journal_begin_prepare,
    //              which REFUSES a second call -- two P records in one log name
    //              two groups for one journal, the reader refuses such a log,
    //              and it then never replays and never goes away.
    //
    //   decided    the group log says this transaction COMMITTED. From this
    //              instant the journal is NOT THIS TRANSACTION'S TO DELETE.
    //              journal_note_rollback refuses while it is set.
    //
    // WHY THE SECOND ONE EXISTS AT ALL. After decide_committed lands, a member
    // whose APPLY then fails still holds its journal, on purpose: the decision
    // row exists and the P record is there, so the next USE replays it. Every
    // teardown path in the tree calls journal_note_rollback, which std::removes
    // that file. A committed transaction, a decision row saying so, and its
    // redo deleted by cleanup.
    //
    // THE ALTERNATIVE WAS A PARAMETER ON THE TEARDOWN and it was rejected: a
    // flag at the call site makes the deletion CONDITIONAL, correct only while
    // every present and future caller passes the right value, with a silently
    // lost commit as the price of one wrong one. Here the deletion is
    // IMPOSSIBLE instead, and the callers nobody has written yet are covered
    // by the same check.
    //
    // IN MEMORY, DELIBERATELY, AND THE CRASH CASE ARGUES FOR IT RATHER THAN
    // AGAINST. These only need to outlive the teardown, not the process. A
    // crash with `decided` set leaves the journal on disk with its P record and
    // the decision row in the group log, which is exactly the state recovery
    // knows how to finish. Writing the bit durably into each member's journal
    // would be a SECOND SPELLING of the decision, plus an fsync per member
    // after the group is already true.
    bool                  prepared {false};
    bool                  decided  {false};
    // A durable `C <count>` marker is on the platter (journal_begin_commit
    // succeeded). Read ONLY by journal_note_decided, so that a one-member
    // group committed one-phase (owner ruling 2026-12-15) can hand its log to
    // recovery exactly as a decided P does. Plain COMMIT never reads it.
    bool                  commit_marked {false};
    bool                  unfinished {false};   // journal_note_unfinished
    // A record was written in part and could not be cut off again: nothing may
    // be added, or the next record would run into it.
    bool                  torn {false};
    // A lock that could neither be given back nor say that its log is not
    // finished: other programs take it for a COMMIT that holds its rows, so this
    // one goes on holding them (journal_rows_uncovered).
    std::string           mute_lock {};
    // CHUNKED COMMIT (phase 1, owner rulings 2026-12-17 PT). How many
    // `K <chunk> <last-recno>` chunk-done records this log carries. Each one is
    // durable before the table lock is released for the next chunk, and
    // recovery skips the update/delete records it covers ("last good chunk").
    std::uint64_t         chunks_done {0};
    // New rows an unfinished apply of this transaction already put in the table,
    // as (buffer key, recno). The next B record carries them (TBJ5).
    std::vector<std::pair<std::uint64_t, std::uint64_t>> landed {};

    // ---- WHOSE LOG IS IT, ACROSS PROCESSES? (AIF-178 M1) -------------------
    //
    // `<table>.dbf.tbj` used to have no owner. USE runs recovery on any log it
    // finds and discards one with no marker, so another session's USE could
    // delete this session's LIVE uncommitted log, or replay a committed one
    // while this session was still applying it; and two areas buffering one
    // table truncated each other's log at buffer-on.
    //
    //   owns_log      this area opened the log and holds `<log>.lock` (an
    //                 xbase::locks path sidecar). Only an owning area removes
    //                 the log or releases the lock.
    //   open_refused  buffer-on was REFUSED for this transaction -- the log is
    //                 a live session's, or a kept committed log has not been
    //                 recovered yet. Sticky until the transaction ends
    //                 (clear_journal_state): journal_note_change does not retry
    //                 lazily, and journal_begin_commit / journal_begin_prepare
    //                 return false. Without it a refused open would let COMMIT
    //                 apply with no write-ahead at all, or let a later lazy
    //                 retry journal only the tail of the transaction.
    bool                  owns_log     {false};
    bool                  open_refused {false};
    std::string           lock_path    {};
};

// The locks behind this slot's waiting changes (cli/table_row_locks.hpp owns
// every rule; this is only where they are kept).
struct RowLocks {
    // Who the table lock belongs to, when changes stand on one: nobody (each
    // record has its own lock), the user's LOCK TABLE, or the changes
    // themselves (SET LOCKESCALATE, or LOCK TABLE followed by UNLOCK).
    enum class Table { None, User, Changes };

    xbase::DbArea* area {nullptr};
    std::string    path {};
    Table          table {Table::None};
    std::map<std::uint64_t, std::size_t> rows;   // record -> its contents when locked
    std::size_t    ask_again_at {0};             // rows at which to ask for the table again
    bool           compare {true};               // check contents at COMMIT
};

struct AreaState {
    bool        enabled    {false};
    bool        dirty      {false};
    bool        stale_any  {false};

    BufferJournalInfo journal{};

    std::uint64_t stale_bits[kWords]{};

    TableBuffer tb{};
    RowLocks    row_locks{};
    int         tx_depth{0};
};

// ─────────────────────────────────────────────────────────────────────────────
// Interface
// ─────────────────────────────────────────────────────────────────────────────

bool get_state(int area0, AreaState& out);
bool is_enabled(int area0);
bool is_dirty(int area0);
bool is_stale(int area0);

void set_enabled(int area0, bool value);
void set_dirty(int area0, bool value);
void set_stale(int area0, bool value);

void mark_stale_field(int area0, int field1);
void clear_stale_fields(int area0);

bool get_stale_fields(int area0, std::vector<int>& out_field1);

void set_enabled_all(bool value);
void clear_dirty_all();
void clear_stale_all();

int  count_enabled();
int  count_dirty();
int  count_stale();

void reset_all();

// Persistent buffer / write-ahead journal.
//
// NOT stubs. This is an implemented WAL: `<dbf>.tbj`, a per-transaction append-only
// redo log (format TBJ1; `U`/`D` records carrying priority + H/S retention mode, values
// hex-encoded), durably fsynced with a `C <count>` COMMIT marker BEFORE the buffered
// changes are applied to the DBF, and replayed idempotently on open by
// recover_table_buffer_journal(), which refuses a format version it does not
// understand rather than half-replaying it. See src/cli/table_state.cpp.
//
// SCOPE (AIF-061): the log covers DBF RECORD writes. It does NOT yet cover the memo
// store -- an x64 memo REPLACE converts text to a stored object-id and journals only
// that id, so a crash between the DBF apply and the memo write can leave a recovered
// record referencing an object the memo store never durably wrote. Record-level
// atomicity is real; whole-row atomicity for memo-bearing rows is not yet.
// Lane: docs/maintenance/AI_MEMO_WAL_ATOMICITY_LANE_V1.md
BufferPersistenceMode persistence_mode(int area0);
bool is_persistent_enabled(int area0);
void set_persistence_mode(int area0, BufferPersistenceMode mode);
std::string journal_path(int area0);
void set_journal_path(int area0, const std::string& path);
void clear_journal_state(int area0);

// AIF-178 M1. Where a lazily reopened journal belongs.
//
// After a COMMIT the journal state is cleared, and the next buffered change
// reopens the log lazily through journal_note_buffer_on(area0, "") -- which,
// with no table name, used to fall back to "area<N>.tbj" RELATIVE TO THE
// PROCESS CWD. Recovery looks only for `<dbf>.tbj`, so every transaction after
// the first under one TABLE BUFFER PERSISTENT was journaled where no recovery
// would ever find it. The shell installs a resolver from area slot to the open
// table's file so the lazy reopen names the right log. Unit tests that compile
// this file without the shell leave it unset and keep the old fallback.
using AreaFileResolver = std::string (*)(int area0);
void set_area_file_resolver(AreaFileResolver resolver);

// Implemented WAL hooks. Each is a no-op returning true when persistence mode is
// not RamJournal, so callers can invoke them unconditionally; when RamJournal is
// active they do real durable work. (These were placeholders once; they are not now.)
enum class JournalOpenCause { None, SameProcessArea, ForeignOwner, UnrecoveredCommit, Io };
struct JournalOpenRefusal {
    JournalOpenCause cause = JournalOpenCause::None;
    std::string reason;
};
// Optional structured refusal is reset on every call, including persistence-off.
// allow_slot (record-level writers, 2026-12-19 PT): when "<dbf>.tbj" belongs
// to another live writer, take the first free "<dbf>.tbj<n>" (n = 2 ..
// kMaxJournalSlots) instead of refusing. Off, the call is exactly as before.
bool journal_note_buffer_on(int area0, const std::string& table_name = std::string{},
                            JournalOpenRefusal* refusal = nullptr,
                            bool allow_slot = false);
inline constexpr int kMaxJournalSlots = 64;
std::string journal_slot_path(const std::string& dbf_path, int slot);
// The "<dbf>.tbj<n>" (n >= 2) files that exist now, in slot order.
// `listed` is false when the folder could not be listed to its end: one may be
// missing then, and that is not the same as none.
std::vector<std::string> journal_extra_slots(const std::string& dbf_path, bool* listed = nullptr);
bool journal_note_change(int area0, const ChangeEntry& entry);

// WM-4b (AIF-177) statement savepoint on the redo log. journal_mark records
// where the log ends now; journal_truncate_to cuts it back to that point, so a
// statement that failed half way leaves no redo line behind. Truncation is
// required, not tidiness: recovery replays every line under a decision.
//
// A mark on an area that is not journaling is valid and its truncation is a
// no-op. A mark is INVALID when the log is refused or its handle is not open:
// there is then no length to return to, and the caller must treat the
// statement's failure as the transaction's. Truncation refuses a prepared or
// decided log, and a log opened since the mark was taken (log_id): the offset
// belongs to a file that is gone. JournalMark is defined above TableBuffer,
// whose savepoints hold one.
JournalMark journal_mark(int area0);
bool journal_truncate_to(int area0, const JournalMark& mark);
// WHERE THE NEW ROWS WILL GO (TBJ5, 2026-12-31). Appends `B <base-rows>`: the
// table holds that many rows, and this transaction's inserts follow them, one
// behind the other in buffer-key order. Recovery needs it to tell the rows a
// killed COMMIT already wrote from the ones it did not.
//
// Call it just before the C or P marker, whose fsync covers it, and only with
// the table fence held from here until the rows are applied: that fence is what
// makes the rows contiguous. No-op (true) unless RamJournal is active.
bool journal_note_insert_base(int area0, std::uint64_t base_rows);
// WHAT EACH ROW HELD BEFORE THIS COMMIT (TBJ6, 2026-12-31). Appends one V record
// for every existing row with waiting changes. Recovery compares: a row that
// something else changed after the crash keeps that change. Call it with the rows
// locked and checked, just before the C or P marker. Moves the cursor. No-op
// (true) unless RamJournal is active.
// False too when a row cannot be read (`unread` names it): the COMMIT must stop.
bool journal_note_rows_before(xbase::DbArea& area, int area0, std::uint64_t* unread = nullptr);
// COMMIT stopped short: of everything logged so far, only the rows still in the
// buffer wait (a W record, synced). The caller has synced the table first.
bool journal_note_waiting(int area0);

// COMMIT stopped after its decision and may be given again here. Until then, or
// until this program ends and USE replays the log, the log would write rows whose
// locks are gone: `unfinished` refuses every other writer on the table.
void journal_note_unfinished(int area0, bool unfinished);

// True while the rows' locks must stay, because nothing else keeps other programs
// off rows that a log left behind would write again. Tries once more to say so.
bool journal_rows_uncovered(int area0);

// COMMIT is done, but its log has to be replayed (the table was not synced).
void journal_leave_to_recovery(int area0);

// The work areas a COMMIT runs for: their own unfinished log does not refuse it.
class CommittingScope {
public:
    explicit CommittingScope(const std::vector<int>& slots);
    ~CommittingScope();
    CommittingScope(const CommittingScope&) = delete;
    CommittingScope& operator=(const CommittingScope&) = delete;
private:
    std::vector<int> added_;
};
// A new row of this transaction is in the table at `recno`. In memory only; the
// next journal_note_insert_base writes it, so a retried COMMIT's B record does
// not count it among the rows still to come.
void journal_note_landed(int area0, std::uint64_t key, std::uint64_t recno);
// Write-ahead: append the COMMIT marker and durably fsync the redo log BEFORE the
// buffered changes are applied to the DBF. Returns false if the durable sync
// fails (caller must abort the commit). No-op (true) unless RamJournal is active.
bool journal_begin_commit(int area0);
// Write-ahead for one member of a MULTI-AREA GROUP (AIF-160). Appends
// `P <group-key> <members>` in place of the `C <count>` marker, promotes this
// log's header to TBJ2, and durably fsyncs -- all before the buffered changes
// reach the DBF, exactly as journal_begin_commit does.
//
// A PREPARED SPAN IS DURABLE AND UNDECIDED. It commits only when
// dottalk::group::decide_committed lands its single row; until then every
// reader discards it by presumed abort. False means this member did not
// prepare, and the caller must abort the WHOLE group.
//
// Never call this on an area that also gets journal_begin_commit: a log
// carrying both markers names two authorities for one question and recovery
// refuses it outright.
bool journal_begin_prepare(int area0, const std::string& group_key, int members);

// THE GROUP SAID YES. Called once per member the instant decide_committed
// returns true -- or, for a one-member group committed one-phase, the instant
// journal_begin_commit's C marker is durable -- and nothing else may call it: it is the transfer of ownership
// described on BufferJournalInfo::decided. After this, journal_note_rollback
// refuses this area's journal and only journal_note_commit can remove it.
//
// Returns false only for an out-of-range area or one with no journal, and the
// caller has nothing useful to do with that -- the group is already committed
// by the time this runs.
bool journal_note_decided(int area0);

// True when the log for this area already carries a durable P record -- that
// is, when this transaction is a member of a group and journal_begin_commit
// will REFUSE to write a C over it. Read-only, and safe on an area with no
// journal at all.
//
// THE REFUSAL IS THE GUARANTEE; THIS IS THE COURTESY. A caller that skips
// this still cannot produce a C-and-P log, it just reports the refusal in
// worse words.
bool journal_is_prepared(int area0);

// CHUNKED COMMIT (phase 1). After a chunk of a C-marked solo commit has been
// applied AND made durable (DBF, memo store, index), append
// `K <chunk> <last-recno>` and fsync: every update/delete record for a recno
// <= last-recno is applied, and recovery skips it. Promotes the header to TBJ4
// (an older build refuses and KEEPS the log). Refused (false) without a C
// marker, on a prepared (group) log, or with no journal open.
bool journal_note_chunk_done(int area0, std::uint64_t last_recno);
std::uint64_t journal_chunks_done(int area0);

bool journal_note_commit(int area0);

// DISCARD AN UNCOMMITTED TRANSACTION. REFUSES, AND CHANGES NOTHING, once the
// area has been marked decided -- see BufferJournalInfo::decided. Every caller
// in the tree ignores the return, which is the correct posture for all of them
// except a caller that genuinely means to destroy a committed transaction, and
// there is no such caller.
bool journal_note_rollback(int area0);

// Is this file engine-owned state under the SYS slot? (AIF-160)
//
// SYS holds tables that cannot be rebuilt from anything -- the multi-area commit
// group log first among them -- and two rules follow, both ENFORCED rather than
// documented: a SYS table is refused the table buffer, and it is skipped by
// journal recovery. The second is why the first exists: recovering a prepared
// span means asking the group log whether its group committed, so a group log
// that could carry a journal would have to be recovered by consulting itself.
//
// A RULE ABOUT LOCATION, not a registry of exempt paths -- a guard that depends
// on something registering at startup is off whenever registration is missed.
bool is_engine_state_file(const std::string& file_path);

// Crash recovery: on table open, if a `<dbf>.tbj` redo log exists, replay it into
// the DBF when it carries a COMMIT marker (idempotent) or discard it otherwise,
// then remove the log. Returns true iff a committed log was replayed. Safe to
// call on every USE (a quick no-op when no log is present).
//
// THE VERSION IS CHECKED FIRST (2026-09-11), and it was not before. The header
// this WAL has always written was never read: the reader scanned for a `C`
// marker, replayed `I`/`U`/`D`, and skipped anything else with no default
// branch. A log from a NEWER build was therefore half replayed -- commit marker
// honoured, unknown records dropped in silence -- which for AIF-061's memo
// records means recovered rows referencing objects the memo store never wrote.
//
// A version this build does not understand is now REFUSED AND PRESERVED: no
// replay, and the log is deliberately NOT deleted, because it may be a
// committed transaction a newer build can still replay. The refusal prints and
// this function returns false; the table is open and usable either way. An
// EMPTY log is not a version problem -- it is a transaction that died before
// its header -- and is discarded as it always was.
//
// This build still WRITES TBJ1. The gate ships BEFORE the TBJ2 bump on purpose:
// a rule nothing enforces is not a compatibility rule, and adding the check
// afterwards leaves binaries in the field that half-replay silently.
// Graded by src/tests/test_journal_version_gate.cpp, whose G0 control proves
// the fixture can replay at all before the refusal arms are believed.
// WHAT A REPLAY ACTUALLY DID (OI-044, 2026-09-19).
//
// The bool below means "a log was found and processed" and has never meant
// "the rows landed". Measured 2026-09-19: a replay whose only redo record was
// skipped returned true, printed the same success sentence as a replay that
// applied everything, and DELETED ITS OWN LOG on the way out -- removing the
// only durable evidence that a committed row had existed. Three arms and one
// total loss were indistinguishable to the caller because nothing counted.
//
// Callers that pass `out` can tell those apart. The bool is unchanged so the
// version-gate test and every existing caller keep compiling.
struct RecoverStats {
    int  applied = 0;   // redo records written to the table
    int  skipped = 0;   // redo records the replay could not place
    int  chunk_skipped = 0;   // redo records a K or W record covers: already in the table
    int  conflicts = 0;   // rows something else has changed since: left as they are
    int  unusable = 0;   // rows with a value this table cannot take: nothing of them was written
    std::string set_aside;   // where a log with such rows went
    std::uint64_t chunk_done_recno = 0;   // highest last-recno of a K record
    bool log_kept = false;
    int  again = 0;      // what a later USE may still do: a row was held, or a write failed
};

bool recover_table_buffer_journal(xbase::DbArea& area, RecoverStats* out = nullptr);

// WM-7c (AIF-177, s10). What an opener that must not replay (a read-only ODBC
// connection) needs to know about `<dbf>.tbj`, without replaying or removing
// it. The journal's owner lock is taken and given back to test liveness, as
// recovery does; nothing else is written.
//   None           no log, or one that never reached a decision (no C, or a P
//                  the group log did not decide): the DBF holds committed truth
//   InProgress     the log's writer is alive (this process or another): its
//                  transaction is still staging or applying, and readers are
//                  governed by the table locks (WM-6), not by this log
//   NeedsRecovery  a decided transaction that no live writer will finish (or
//                  a log this build cannot judge): the DBF may be stale
enum class JournalOnOpen { None, InProgress, NeedsRecovery };
JournalOnOpen inspect_table_buffer_journal(const std::string& dbf_path);
// True when a journal slot of this table OTHER than `except_log` holds a
// decided transaction no live writer will finish (inspect: NeedsRecovery). A
// record-level writer checks this under its commit fence: a crashed writer's
// committed rows must be replayed before anyone writes over them.
bool other_journal_needs_recovery(const std::string& dbf_path, const std::string& except_log);

// Write one staged field into the CURRENT record of `area` (AIF-169 P3b). The
// rule WAL replay uses (COMMIT writes the same rule out inline in
// cmd_commit.cpp, so the field-write gate still sees COMMIT's own set(); this
// file is exempt from that gate because replay must not be gated): a value
// clears the field's null bit
// when the field is nullable (DbArea::set() never touches it, so a value
// committed over a NULL cell used to read back as NULL), and make_null sets
// it. Returns false -- writing nothing -- for NULL on a field that is not
// nullable. The caller still owns writeCurrent().
bool apply_staged_field(xbase::DbArea& area, int field1,
                        const std::string& value, bool make_null);

// History mode control
bool is_history_enabled(int area0);
void set_history_enabled(int area0, bool value);

// Table buffer access
TableBuffer&       get_tb(int area0);
const TableBuffer& get_tb_const(int area0);
RowLocks&          row_locks(int area0);   // area0 must be in range

// THE BUFFER KEY FOR A STAGED INSERT -- ONE PRODUCER, NOT TWO (OI-043, 2026-09-20).
//
// Under owner ruling (A) an INSERT always appends and the number a staged row
// carries is a BUFFER KEY, never an address: it orders the multimap and joins a
// read-your-own-writes lookup, and record identity is minted at COMMIT by the
// file. The key must still be UNIQUE and ASCENDING within the buffer, because
// COMMIT walks the multimap in key order and that order is the order the rows
// are appended in.
//
// The rule -- start past the last physical record, then past the highest key
// already staged as an insert -- lived inline in execute_insert_statement and
// nowhere else, which was fine while SQLSEL was the only verb that staged an
// insert. The legacy bare INSERT verb becoming a buffered citizen makes that
// two, and two copies of the rule that decides record identity is the shape
// this tree has now consolidated three times in two days (three hand-written
// copies of the table-lock protocol, 2026-09-19).
//
// `rec_count` is passed rather than read, because the caller already has the
// area and this header must not depend on DbArea's definition.
std::uint64_t next_insert_key(int area0, std::uint64_t rec_count);

// ---- A staged new row and the cursor (AIF-184 RD2) --------------------------
//
// APPEND under TABLE ON and the native INSERT stage their row here: one insert
// under `key` holding `writes` (field1, stored text), journaled when the area
// journals. An empty list stages a blank row. DbArea::gotoNewRow() is what lets
// the cursor stand on it, so REPLACE, CALCWRITE and MULTIREP stage onto it the
// way they stage onto any record.
bool stage_new_row(int area0, std::uint64_t key,
                   const std::vector<std::pair<int, std::string>>& writes,
                   std::string& err);
// Is `key` a staged insert of this area?
bool holds_new_row(int area0, std::uint64_t key);
// Put the cursor on staged insert `key`, showing what is staged for it.
bool goto_new_row(xbase::DbArea& area, int area0, std::uint64_t key);
// Ask before staging a change for the current record. False with `err` when the
// cursor stands on a new row that is no longer staged, or on another writer's
// record whose number a waiting new row also uses: staging there would change
// the wrong row.
bool may_stage_current(const xbase::DbArea& area, int area0, std::string* err);
// While one of these stands, the current record shows this program's own waiting
// changes to it, so a second REPLACE A WITH A + 1 before COMMIT counts on from
// the first, as SQL UPDATE does in a transaction. Reading only: destroy it
// before anything is written.
class WaitingValuesShown {
public:
    WaitingValuesShown(xbase::DbArea& area, int area0);
    ~WaitingValuesShown();
    WaitingValuesShown(const WaitingValuesShown&) = delete;
    WaitingValuesShown& operator=(const WaitingValuesShown&) = delete;

private:
    struct Saved;
    std::unique_ptr<Saved> saved_;
};
// After staging a change for the current record: a new row shows it at once.
void note_new_row_field(xbase::DbArea& area, int field1, const std::string& stored,
                        bool make_null = false);
// After COMMIT, ROLLBACK or TABLE OFF: an area whose new row is no longer
// staged forgets it (a cursor still on it moves to the end of the file).
void settle_new_row(xbase::DbArea& area, int area0);

// Area index validation
inline bool in_range(int area0) {
    return area0 >= 0 && area0 < xbase::MAX_AREA;
}

// ---------------------------------------------------------------------------
// WM-3d (AIF-177): WHOSE buffers and journals.
//
// Every function above takes an area index and reads one store of AreaState.
// There used to be exactly one, so a second SQL connection in the same process
// would have staged into the CLI's work areas. Now there is a store per
// connection: the CLI's default store (indexes are its work-area slots, locks
// are taken as the process owner, exactly as before) and any number made by
// create_table_state_store(), each with its own lock owner and its own index
// space. TableStateStoreScope makes one current on this thread; with none, the
// default is current. Nothing that runs under the default store changes.
//
// Index meaning in a created store is the creator's: an ODBC connection hands
// out its own 0..MAX_AREA-1. The work-area resolver (set_area_file_resolver)
// is the CLI's and serves only the default store; a created store resolves a
// journal's table through the path journal_note_buffer_on was given.
class TableStateStore;
struct TableStateStoreDeleter {
    void operator()(TableStateStore* store) const noexcept;
};
using TableStateStorePtr = std::unique_ptr<TableStateStore, TableStateStoreDeleter>;

// A new, empty store whose journal locks are taken as `owner`.
TableStateStorePtr create_table_state_store(const xbase::locks::Owner& owner);

// The owner the CURRENT store locks its journals under: the process owner for
// the default store.
const xbase::locks::Owner& store_lock_owner();

// Makes `store` current on this thread (null = the default store). The
// low-level form of TableStateStoreScope, for a caller that keeps its own
// prior value (sqlsel::DmlContextScope).
void set_current_table_state_store(TableStateStore* store) noexcept;

class TableStateStoreScope {
public:
    explicit TableStateStoreScope(TableStateStore* store) noexcept;  // null = no change
    ~TableStateStoreScope();
    TableStateStoreScope(const TableStateStoreScope&) = delete;
    TableStateStoreScope& operator=(const TableStateStoreScope&) = delete;

private:
    TableStateStore* prior_;
};

// Debug helper
void test_add_change(int area0, std::uint64_t recno, std::uint64_t flags = CHANGE_UPDATE,
                     int field1 = 0, const std::string& new_value = "");

} // namespace dottalk::table