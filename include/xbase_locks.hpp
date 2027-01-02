// @dottalk.file v1
// subsystem: include
// layer: header
// owns: cross-process cooperative locks (RLOCK/FLOCK/exclusive) via .lock sidecars
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include <string>
#include <cstdint>
#include <cstddef>
#include <vector>

namespace xbase { class DbArea; }

namespace xbase::locks {

// -------- Owner identity -----------------------------------------------------
// TWO FIELDS, AND ONLY ONE OF THEM IS COMPARED. AIF-144 stage 1.
//
// `id` is the LIVENESS token -- "host:pid:ms", minted once per process. It is
// what mutual exclusion and stale-lock reclamation are built on, and it is the
// ONLY thing operator== looks at. Classic xBase holds locks per workstation and
// that remains correct here; AIF-116/AIF-031 hardened the parse of this token
// after locale digit grouping made every live lock look stale.
//
// `member` is ATTRIBUTION and is NEVER compared. It answers "who is
// responsible", which the lock layer previously could not answer at all: LOCK
// WHO printed a pid at a person who asked who. Measured 2026-08-27, an AI
// member the RBAC layer annotates "must ask for limited permission" released a
// lock taken by the OWNER, and nothing could see it, because the member was
// nowhere in the record.
//
// WHY NOT FOLD IT INTO THE COMPARISON. Making equality mean "same member AND
// same process" sounds stricter and sets a trap: sudo to another member, take a
// lock, sudo back, and the principal can no longer release it -- deadlock by
// design. A refusal rule ("only the principal may release across a member
// switch") belongs ON TOP of this, as policy, not inside identity. Recording
// the member first is what makes that rule expressible at all.
struct Owner {
    std::string id;            // liveness token, e.g. "host:pid:nonce"
    std::string member;        // attribution only -- NEVER part of equality
    bool operator==(const Owner& o) const noexcept { return id == o.id; }
    bool operator!=(const Owner& o) const noexcept { return id != o.id; }
};

// Returns the process/session owner token (singleton per process) -- or, on a
// thread that has set an acting owner below, that owner.
const Owner& current_owner();

// WM-3e-3 (AIF-177): the owner THIS THREAD acts as, for every call that takes
// the default owner (try_lock_table(a), the commit's table fence and record
// locks, release_held). An ODBC connection's DML context sets its own owner
// while one of its statements runs, so the commit it drives fences and locks
// the tables as the connection that took them, not as the process. Null
// restores the process owner. Returns the prior value, for the caller to put
// back. The CLI never sets it.
const Owner* set_acting_owner(const Owner* owner) noexcept;

// Set the member recorded on this process's owner token.
//
// THE ENGINE DOES NOT RESOLVE MEMBERS AND MUST NOT LEARN HOW. This translation
// unit includes no identity header; the shell pushes the value in. That keeps
// the dependency pointing one way (identity -> xbase) and leaves `xbase`
// linkable by consumers that have no identity subsystem at all.
//
// KNOWN, AND DELIBERATE: this mutates a process-global, which is the same shape
// as the identity layer's own `g_acting`. It is not made worse here and it is
// not made better -- AIF-144 stage 2 is where identity acquires a SESSION scope
// and both stop being process globals. Recorded rather than discovered later.
//
// A SECOND KNOWN GAP, NAMED BECAUSE IT IS VISIBLE IN OUTPUT. The identity
// layer's acting member is initialised STATICALLY to the anonymous member and
// only reaches here when something CHANGES it -- login, logout, USER AS. So a
// session that takes a lock before any of those has happened records NO member,
// and LOCK WHO says "(no member recorded)".
//
// That is TRUE OF THE FILE and is not a lie; it just understates what the
// session knew. Closing it properly means either a startup contract nobody has
// today (identity bootstraps lazily, on first access) or inverting this to a
// provider the engine CALLS at lock time. The provider is the better design and
// is deliberately NOT taken here: it wants a place to be installed, and that
// place is the session object AIF-144 stage 2 creates. Fixing it now would mean
// inventing an init hook that stage 2 would immediately replace.
void set_current_member(std::string member);

// -------- Reading who holds a lock -------------------------------------------
// R6: "the writer recorded no member" and "the member is an empty string" are
// different facts and must not share a representation. `has_member` is the
// discriminator; an empty member is never written, so has_member==true always
// carries a real name. A lock file written by a build that predates AIF-144
// stage 1 yields has_member==false, which is CORRECT rather than degraded.
struct LockHolder {
    std::string owner_id;
    std::string member;
    bool        has_member{false};
    // WM-6 (AIF-177, OW4 option A). Table locks only: `intent` is a write-intent
    // lock (the body says kind=intent), `pending` means its owner has started
    // to commit (the `<table>.lock.pending` sidecar exists).
    bool        intent{false};
    bool        pending{false};
};

bool table_lock_holder (const DbArea& a, LockHolder* out);
// Does this work area hold the table lock? Answered from memory, so it can be
// asked for every record of a big job.
bool holds_table_lock  (const DbArea& a);
// Waiting changes of this work area stand on this program's table lock (true), or
// no longer do (false). While they do, unlock_table() from another work area
// on the same table leaves the lock, and it goes when nothing waits any more.
void table_lock_waits  (DbArea& a, bool waits);
// This work area only leaned on a table lock this program already had, for one
// write, and is done: it no longer counts as holding it. The lock itself stays.
void forget_table_borrow(DbArea& a);
bool record_lock_holder(const DbArea& a, std::uint64_t recno, LockHolder* out);

// Independent session identity, retaining this process's liveness metadata.
Owner new_owner(std::string member = {});
enum class ReadLockFailure { None, Conflict, Access };
// Balanced leases: each successful acquisition needs one release. Closing an
// area releases only its own leases, including leases with explicit owners.
bool try_lock_read(DbArea&, const Owner&, std::string* err = nullptr,
                   ReadLockFailure* failure = nullptr);
bool unlock_read(DbArea&, const Owner&, std::string* err = nullptr);
std::vector<LockHolder> reader_lock_holders(const DbArea&);

// -------- Path sidecar locks (AIF-178 M1) ------------------------------------
// A lock on an arbitrary SIDECAR PATH rather than on a table or a record. Same
// file body, same atomic create (CREATE_NEW / O_EXCL), same owner comparison
// and the same AIF-116 stale rule as the table lock: a lock whose recorded pid
// was parsed cleanly and is dead is reclaimed; an unreadable owner is presumed
// ALIVE and respected. Re-entrant for the same Owner.
//
// FIRST CONSUMER: the table-buffer journal. `<table>.dbf.tbj` had no owner, so
// recovery at USE could not tell a dead writer's log from a live one's and
// would delete or replay another session's live transaction. The journal now
// holds `<table>.dbf.tbj.lock` for as long as it owns the log.
//
// The name must NOT start with "<table>.dbf.lock." -- that prefix is the record
// and reader sidecar namespace scanned by the table fence, and a journal lock
// there would read as a foreign record lock.
// Optional structured cause; never infer contention from the human-readable err.
// Malformed owners remain fail-closed contention; filesystem read errors are Io,
// except a lock its owner releases mid-check (gone, or Windows delete-pending),
// which is Contended (WM-1 owner ruling 2026-12-04).
enum class PathLockFailure { None, Contended, Io };
bool try_lock_path(const std::string& lock_path, const Owner& owner,
                   std::string* err = nullptr, PathLockFailure* failure = nullptr);
bool unlock_path  (const std::string& lock_path, const Owner& owner, std::string* err = nullptr);
// Says something new of a lock that `owner` holds: its file gets one more
// member line, and the last one counts. The lock is never away meanwhile, and a
// reader that stops a release on Windows does not stop this. True only when the
// file, read back, says it.
bool set_path_lock_member(const std::string& lock_path, const Owner& owner, const std::string& member);
// True when the sidecar exists; `out` receives what the file records.
bool path_lock_holder(const std::string& lock_path, LockHolder* out);

// -------- The stale rule, for sweeps (WM-12, AIF-178 F-4) ---------------------
// True only when the sidecar is readable, was written on THIS host (by host id,
// or for an older writer by the host name in its owner token), and its pid is
// not alive here, or is alive with another start time than the lock records (the
// number was used again; 2027-01-01). A lock from another host (a network share),
// from another Linux PID namespace (a container), or one that cannot be read is
// never stale to this process. One from before this machine's last start is.
bool sidecar_owner_provably_dead(const std::string& lock_path);
// True when this process wrote the sidecar: this host, process space and pid, and
// not with another start time.
bool sidecar_from_this_process(const std::string& lock_path);

// -------- Table locks --------------------------------------------------------
// New owner-aware API:
bool try_lock_table(DbArea& a, const Owner& owner, std::string* err = nullptr);
bool unlock_table   (DbArea& a, const Owner& owner, std::string* err = nullptr);

// -------- The write-intent ladder (WM-6, AIF-177, OW4 option A) ---------------
// A SQL transaction's table lock. Toward WRITERS it is the table lock: another
// owner's table lock, record lock or intent lock is refused while it is held.
// Toward READERS it is new: reader leases (try_lock_read) may still be taken,
// so a transaction left open does not shut out every reader. Readers already
// present do not stop it either. Unlocked with unlock_table.
bool try_lock_table_intent(DbArea& a, const Owner& owner, std::string* err = nullptr);
// Commit step one, before any write-ahead marker. The owner must hold the
// table lock. Publishes `<table>.lock.pending` FIRST, so no new reader lease
// can be taken, THEN looks for foreign reader leases. Any found: the pending
// sidecar is removed again and the call fails (Conflict -- the commit is
// refused, 40001). Success means no foreign reader holds a lease and none can
// take one until clear_commit_pending or unlock_table. No waiting either way.
bool try_mark_commit_pending(DbArea& a, const Owner& owner, std::string* err = nullptr,
                             ReadLockFailure* failure = nullptr);
bool clear_commit_pending(DbArea& a, const Owner& owner, std::string* err = nullptr);

// -------- Record-level writers (owner ruling 2026-12-19 PT) -------------------
// "record level locks": several SQL transactions may write one table at once,
// each holding only the rows it staged. Scope: docs/maintenance/lanes/
// record_locks/RECORD_LOCKS_SCOPE_V1.md (RL-1: a clash refuses that edit only).
//
// try_lock_table_writer -- a writer's SHARED write intent,
//   "<table>.lock.w<owner hash>" (kind=writer). Any number of owners may hold
//   one. It refuses, and is refused by, a plain table lock (FLOCK, PACK) and
//   the exclusive try_lock_table_intent; it admits readers and other writers,
//   and opens beside another writer's commit fence. Re-entrant for the owner.
// try_lock_record_staged -- the row a transaction staged, kind=stage, held to
//   commit or rollback. Another owner's REPLACE, staged row or FLOCK on that
//   row is refused; readers are not (nothing is written until commit). Busy
//   means only that another owner's commit fence is up (milliseconds):
//   retrying is safe. Refused means the row (or the table) is held.
// try_lock_table_commit_fence -- the table lock, kind=fence, a writer takes
//   for its apply. It looks past other writers' shared intent and staged rows
//   (their rows are not this commit's rows) and refuses a foreign table lock,
//   fence, or short write lock (REPLACE). try_mark_commit_pending then works
//   as before; unlock_table releases it. While its owner holds it, that
//   owner's own try_lock_table (the commit's cli::fence borrow) looks past the
//   same sidecars the fence did.
// release_held (area close) drops all three with their recorded owners;
// release_user_locks (UNLOCK) keeps them.
bool try_lock_table_writer(DbArea& a, const Owner& owner, std::string* err = nullptr);
bool unlock_table_writer  (DbArea& a, const Owner& owner, std::string* err = nullptr);
bool holds_table_writer   (const DbArea& a, const Owner& owner);
enum class StageLockResult { Locked, Busy, Refused };
StageLockResult try_lock_record_staged(DbArea& a, std::uint64_t recno, const Owner& owner,
                                       std::string* err = nullptr);
bool holds_record_staged(const DbArea& a, std::uint64_t recno, const Owner& owner);
bool unlock_record_staged(DbArea& a, std::uint64_t recno, const Owner& owner,
                          std::string* err = nullptr);
// try_lock_record_staged, retried while the record or table is held, for up to
// write_wait_ms(). `err` says who holds it.
bool wait_lock_record_staged(DbArea& a, std::uint64_t recno, const Owner& owner,
                             std::string* err = nullptr);
std::size_t release_staged_records(DbArea& a, const Owner& owner);
enum class FenceFailure { None, Busy, Access };
bool try_lock_table_commit_fence(DbArea& a, const Owner& owner, std::string* err = nullptr,
                                 FenceFailure* failure = nullptr);
bool is_table_locked(const DbArea& a, std::string* owner_out); // owner string if locked

// Back-compat shims (behave as "current_owner"):
bool try_lock_table(DbArea& a, std::string* err = nullptr);
void unlock_table   (DbArea& a);                 // best-effort: ignores failures
bool is_table_locked(const DbArea& a);           // no owner info

// -------- Record locks -------------------------------------------------------
// ONE FILE, TWO REASONS (TABLE ON row locks, 2026-12-28 PT). The same process may
// hold a record both because the user typed LOCK and because a change to it is
// waiting (try_lock_record_staged). Letting go of one reason keeps the file while
// the other stands: unlock_record leaves a staged record locked, and
// unlock_record_staged leaves the user's LOCK.
// Record numbers are 64-bit (RECNO64 lane). Widening conversions from the
// classic 32-bit callers are implicit and lossless.
// New owner-aware API:
bool try_lock_record(DbArea& a, std::uint64_t recno, const Owner& owner, std::string* err = nullptr);
bool unlock_record  (DbArea& a, std::uint64_t recno, const Owner& owner, std::string* err = nullptr);
bool is_record_locked(const DbArea& a, std::uint64_t recno, std::string* owner_out); // owner string if locked
// Did this process take a plain record lock (LOCK, or a write in progress) here?
bool holds_record_lock(const DbArea& a, std::uint64_t recno);

// Back-compat shims:
bool try_lock_record(DbArea& a, std::uint64_t recno, std::string* err = nullptr);
void unlock_record  (DbArea& a, std::uint64_t recno); // best-effort
bool is_record_locked(const DbArea& a, std::uint64_t recno);

// -------- Admin / recovery (optional) ---------------------------------------
// Force unlock ignores ownership (use sparingly / logged by caller).
bool force_unlock_table (DbArea& a, std::string* err = nullptr);
bool force_unlock_record(DbArea& a, std::uint64_t recno, std::string* err = nullptr);

// Cleanup any locks created by this process for this area (best-effort)
void release_held(DbArea& a);

// -------- UNLOCK with no argument (owner card 2026-12-18 PT, "Approve the core
// change") -------------------------------------------------------------------
// Visual FoxPro's UNLOCK: release every lock THIS SESSION holds in this work
// area -- each of its record locks and its plain table lock (LOCK TABLE /
// FLOCK). Two things are kept on purpose: reader leases (a scan in progress)
// and a write-intent table lock, which belongs to an open SQLSEL/ODBC write
// transaction and is released by its COMMIT or ROLLBACK, not by UNLOCK.
// release_held() is the close-time sweep and drops all of these; this is the
// user-facing release and drops only what the user took.
struct UserLockRelease {
    std::size_t records{0};     // record locks released
    bool        table{false};   // the plain table lock was released
    bool        kept_intent{false}; // a write-intent table lock was left in place
    std::size_t kept_records{0};    // still locked: a waiting change needs them
};
// keep_table: leave the table lock (changes waiting for COMMIT stand on it).
UserLockRelease release_user_locks(DbArea& a, bool keep_table = false);

// -------- One record write (DQ-0075, owner ruling 2026-12-17 PT) --------------
// The lock a single-record write (REPLACE, DELETE, RECALL) takes around its
// write. Ruled by the owner 2026-12-17 PT ("Fix the bug and skip under LOCK
// TABLE"):
//
//   * A record lock this process ALREADY holds (LOCK / RLOCK) is used as is
//     and NOT released afterwards. Before this, the write's own unlock
//     removed the caller's lock: LOCK, REPLACE, LOCK STATUS read "unlocked".
//   * Under a plain table lock this process holds (LOCK TABLE / FLOCK), no
//     record lock file is made: the table lock already refuses every other
//     writer and reader (try_lock_record and try_lock_read refuse a foreign
//     table lock). This is the rule COMMIT follows since 2026-12-15 PT. A
//     write-intent lock (an open ODBC/SQLSEL write transaction) admits
//     readers, so it does not count: such a write takes its own record lock,
//     which checks the reader leases. The table
//     lock file is read once to confirm it is still ours (an admin
//     force-unlock takes it away); if it is not, the write falls back to a
//     record lock of its own.
//   * Otherwise the write locks the record and releases it afterwards, as
//     before.
//
// Measured 2026-12-17 PT (Process Monitor, Grimwood): the record lock cycle
// was 20 of the 104 file calls of a REPLACE, plus two folder listings of
// another ~21, and it ran under LOCK TABLE too.
// -------- The write wait (ruling C-k, owner 2026-12-17 PT: "default wait 1") ---
// A writer whose record lock is refused because ANOTHER session holds the
// record or the table (a chunked COMMIT holds it ~0.2 s per 10,000 rows on
// Grimwood) retries with short sleeps for up to this long, then refuses as
// before. I/O and read-only refusals are not retried. 0 = refuse at once (the
// behaviour before this ruling). Default 1000 ms; env DOTTALK_REPROCESS_MS
// (0..600000) seeds it; the CLI's SET REPROCESS TO <ms>|OFF sets it. Prior
// art: VFP SET REPROCESS. Process-wide, like the owner identity.
void          set_write_wait_ms(std::uint32_t ms);
std::uint32_t write_wait_ms();

// A PROGRAM KILLED IN THE MIDDLE OF A COMMIT (owner, 2027-01-01 PT). Its log,
// <table>.tbj, holds changes that are decided and may not all be in the table.
// Until USE has replayed it, no new lock for a write is given on that table:
// a row written now would be replayed over, or not, and the log cannot tell.
// Locks already held stay good; no row under them can be in that log.
//
// The probe answers for a table with a log beside it: true, and why, when the
// writer must be refused. table_state.cpp installs it; without one (a tool that
// links no journal) nothing is refused. `further`: the <n> of each <table>.tbj<n>
// seen too, so that the probe need not list the folder again (which could fail).
// interrupted_commit_waits() scans the
// table's directory; try_lock_record and try_lock_table use the scan they make
// anyway.
using InterruptedCommitProbe = bool (*)(const std::string& dbf_path, const std::vector<std::string>& further,
                                       std::string& why);
void set_interrupted_commit_probe(InterruptedCommitProbe probe);
bool interrupted_commit_waits(const DbArea& a, std::string* err = nullptr);

// -------- Row-lock escalation (record locks R5, owner 2026-12-21 PT) ------------
// A SQLSEL transaction whose staged-row locks on one table would reach this
// many rows takes the table's write intent instead (WM-6) and drops its row
// locks; 0 = never. Owner rulings: card "Escalate past a measured N", default
// "default 100" (Grimwood sweep: a row lock costs about 5.4 ms; 10,000 rows
// 55.3 s with row locks vs 0.85 s escalated), and "set yes" (a SET command).
// Which value counts: one set with SET LOCKESCALATE (set_row_lock_escalation)
// wins; otherwise env DOTTALK_ROW_LOCK_ESCALATE, read live at every call (the
// ODBC probe runner and the two-apps test set it per process); otherwise 100.
// clear_row_lock_escalation() (SET LOCKESCALATE TO DEFAULT) drops the SET
// value. Process-wide, like the write wait.
constexpr std::size_t kDefaultRowLockEscalation = 100;
constexpr std::size_t kMaxRowLockEscalation = 100000000;
void        set_row_lock_escalation(std::size_t rows);
void        clear_row_lock_escalation();
bool        row_lock_escalation_is_set();
std::size_t row_lock_escalation();

class RecordWriteLock {
public:
    enum class Mode { None, Acquired, AlreadyHeld, UnderTableLock };

    RecordWriteLock() = default;
    ~RecordWriteLock();
    RecordWriteLock(const RecordWriteLock&) = delete;
    RecordWriteLock& operator=(const RecordWriteLock&) = delete;

    // False when another owner holds the record or the table; `err` says why.
    bool acquire(DbArea& a, std::uint64_t recno, std::string* err = nullptr);
    // Idempotent. Releases only a lock acquire() made itself.
    void release();
    Mode mode() const noexcept { return mode_; }

private:
    DbArea*       area_{nullptr};
    std::uint64_t recno_{0};
    Mode          mode_{Mode::None};
};

// -------- Exclusive hold for file-replacing commands (MW3, AIF-177) -----------
// Ruled by the owner 2026-12-15 PT (X64BASE_ODBC_MEMO_WRITE_SCOPING_V1, MW3):
// a command that REPLACES a table's files -- PACK, ZAP, TURBO PACK, MODIFY
// STRUCTURE -- takes the table lock for the WHOLE operation, close, rewrite and
// rename included, and is refused, without waiting, when it cannot. Checking
// for lock files and then acting is not enough.
//
// The lock is try_lock_table's: it refuses another owner's table lock or
// write-intent lock (an open ODBC transaction), any foreign record lock, any
// foreign reader lease and a pending commit. That is VFP's EXCLUSIVE, readers
// included.
//
// WHY A SEPARATE TYPE. DbArea::close() calls release_held(), which drops the
// area's table lock. Every one of these commands closes the area BEFORE it
// swaps the files, so a plain try_lock_table would be released at exactly the
// moment it matters. The hold detaches the lock from the area's bookkeeping and
// owns it by path until release() or destruction. A table lock the caller
// already held (FLOCK before PACK) is handed back to the area afterwards, not
// removed. RAM-disk tables have no sidecars: acquire() succeeds and holds
// nothing.
class ExclusiveTableHold {
public:
    ExclusiveTableHold() = default;
    ~ExclusiveTableHold();
    ExclusiveTableHold(const ExclusiveTableHold&) = delete;
    ExclusiveTableHold& operator=(const ExclusiveTableHold&) = delete;

    // False when another owner holds the table in any way; `err` names how
    // ("table locked (held by ...)", "reader locked ...", "record locked ...").
    bool acquire(DbArea& a, std::string* err = nullptr);
    // Idempotent. Removes the lock file this hold created, or returns a lock
    // the caller already held to the area's bookkeeping.
    void release();
    bool held() const noexcept { return held_; }
    const std::string& lock_path() const noexcept { return path_; }

private:
    DbArea*     area_{nullptr};
    std::string path_;
    Owner       owner_;
    bool        held_{false};
    bool        was_held_{false};
};

} // namespace xbase::locks
