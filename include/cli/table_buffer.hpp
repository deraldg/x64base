// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <sstream>
#include <cstddef>
#include <string>
#include <vector>   // AIF-160: commit_group takes N members
#include <iosfwd>   // WM-3c: CommitOptions::out

namespace xbase { class DbArea; }

// TABLE buffering (planned). Phase 0: command stubs + help.
// Now includes table_buffer support (auto-init on TABLE ON, COMMIT/ROLLBACK stubs)
void cmd_TABLE_BUFFER(xbase::DbArea& A, std::istringstream& in);
void cmd_COMMIT(xbase::DbArea& A, std::istringstream& in);
void cmd_ROLLBACK(xbase::DbArea& A, std::istringstream& in);
void cmd_SAVEPOINT(xbase::DbArea& A, std::istringstream& in);

// AIF-160. COMMIT ALL's atomic twin, and a SEPARATE VERB by decision 6.4:
// COMMIT and COMMIT ALL keep their exact behaviour. The contrast is the point --
// COMMIT ALL is a SEQUENCE of independent commits and a crash between two of its
// members leaves every part consistent and the whole wrong; GROUPCOMMIT is one
// decision across N journals.
void cmd_GROUPCOMMIT(xbase::DbArea& A, std::istringstream& in);

// ---------------------------------------------------------------------------
// AIF-159: a COMMIT verdict a caller can read.
//
// commit_one_area() inside cmd_commit.cpp has always produced a verdict. Only
// cmd_COMMIT ever saw it, and cmd_COMMIT returns void, so every other caller
// had to guess. SQLsel guessed by asking whether the table buffer was empty
// afterwards and calling that success -- a proxy that holds today only because
// every failing arm happens to retain the buffer. Retention is not part of the
// contract, so the day a failure path clears the buffer, SQLsel reports a
// commit that did not happen. Worse, the proxy names retention as the cause of
// every refusal, which is the wrong cause for a trigger veto.
//
// This is additive by design. cmd_COMMIT keeps its exact signature: it is a
// catalogued command (SYSCMD row CMD_COMMIT -> cmd_COMMIT), it is dispatched
// by function pointer, and TABLE BUFFER applications call it. Its observable
// behaviour is unchanged -- same messages, same SET TALK handling, same state.
// ---------------------------------------------------------------------------
namespace cli { namespace commit {

enum class Verdict {
    NoChanges,            // nothing was buffered; there was nothing to apply
    Complete,             // every buffered change is durable and de-buffered
    PartialRecordFailure, // some records applied; the rest stay buffered for retry
    FinalizeFailure,      // records applied, a finalize step failed, buffer restored
    RefusedByTrigger,     // a BEFORE trigger vetoed; nothing applied, nothing journaled
    RefusedByRule,        // a new row leaves a REQUIRED field without a value; nothing applied
    RefusedByConflict,    // a record was changed by somebody else since it was changed here; nothing applied
    AreaUnknown           // the work area could not be resolved; nothing attempted
};

struct Outcome {
    Verdict verdict{Verdict::NoChanges};
    int applied_ok{0};
    int applied_fail{0};

    bool complete()  const noexcept { return verdict == Verdict::Complete; }
    bool attempted() const noexcept { return verdict != Verdict::NoChanges; }

    // "Nothing is left unwritten." Complete wrote everything that was staged;
    // NoChanges had nothing staged to write. Both leave the table in the state
    // the caller asked for, which is the question a transaction needs answered.
    // Every other verdict leaves work undone.
    bool durable() const noexcept {
        return verdict == Verdict::Complete || verdict == Verdict::NoChanges;
    }
};

// One sentence naming what actually happened, for a caller that must report a
// refusal to a person. Never empty.
std::string describe(const Outcome& outcome);

// Commit the buffered changes of ONE area and report the verdict.
//
// This is the body a bare COMMIT runs, minus the argument parsing. It prints
// exactly what COMMIT prints and honours SET TALK the same way; the only
// difference is that the verdict comes back instead of being dropped.
void commit_area(xbase::DbArea& A, bool interactive_rebuild, Outcome& out);

// ---------------------------------------------------------------------------
// ONE DECISION THAT SPANS N JOURNALS (AIF-160).
//
// A NEW ENTRY POINT, per decision 6.4. COMMIT and COMMIT ALL are untouched:
// COMMIT ALL loops areas and is a SEQUENCE of independent commits, which is
// exactly the thing this exists to not be. A crash between two of its members
// leaves every part consistent and the whole wrong.
//
// EXPORTED SO IT CAN BE GRADED. It was static in cmd_commit.cpp's anonymous
// namespace, where MSVC reported C4505 -- "unreferenced function with internal
// linkage has been REMOVED" -- which is a compiler saying out loud that nothing
// had run a line of it. No test translation unit could reach it either, because
// the group protocol needs the whole CLI (message catalogue, trigger hooks,
// index manager) and every target in src/tests deliberately compiles two to
// four translation units. This declaration is the same split commit_area got,
// for the same reason: the body stays in cmd_commit.cpp (since WM-3e-2b,
// table_commit_core.cpp) and the caller that
// must prove it lives elsewhere.
struct GroupMember {
    xbase::DbArea* A     = nullptr;
    int            area0 = -1;
};

struct GroupCommitResult {
    // TRUE MEANS THE DECISION ROW LANDED, and nothing weaker. A member that
    // then failed to APPLY has not lost its transaction: its journal still
    // carries the P record and the decision exists, so the next USE replays it.
    bool        committed   = false;
    int         members     = 0;   // areas that actually carried changes
    int         applied_ok  = 0;
    int         applied_bad = 0;
    std::string error;
    // WM-4c (AIF-177): the group did not decide because a member's commit
    // table fence was refused -- another owner holds the table. Retryable, so a
    // SQL caller reports it as 40001; every other undecided group is not.
    bool        contention  = false;
    // AIF-184 RD1: a member's new row leaves a REQUIRED field without a value.
    // A SQL caller reports it as a constraint violation (23000).
    bool        rule_refused = false;
};

// Commit N areas as ONE decision. Two-pass: every BEFORE trigger fires before
// any area prepares, so a veto costs zero durable writes.
GroupCommitResult commit_group(const std::vector<GroupMember>& members,
                               bool talk,
                               bool interactive_rebuild);

// WM-3c (AIF-177): the same commit with its inputs stated instead of read from
// the CLI. `index_txn` replaces the SET INDEXTXN read; `out`, when set,
// receives every line the commit itself prints (COMMIT: ... and GROUPCOMMIT
// internals), so a caller with no console -- an ODBC connection -- can keep or
// drop them. Null `out` prints exactly as the CLI always has. The overload
// above is this one with talk/interactive_rebuild as given, index_txn from
// SET INDEXTXN, and out null.
//
// NOT YET ROUTED: an INX/CNX re-sort at commit runs the CLI's own REINDEX /
// REBUILD commands, which print through the CLI output router. The driver does
// not reach them until it links xindex (WM-8).
struct CommitOptions {
    bool          talk                = false;
    bool          interactive_rebuild = false;
    bool          index_txn           = false;
    std::ostream* out                 = nullptr;
};
GroupCommitResult commit_group(const std::vector<GroupMember>& members,
                               const CommitOptions& options);

// WM-3e-2b (AIF-177): ONE area, solo -- what COMMIT and each area of COMMIT
// ALL run, with SET TALK and SET INDEXTXN passed in and the lines routed as for
// commit_group. `area0` is the area's work-area slot (its table-state key).
// Defined in table_commit_core.cpp, which the ODBC driver also compiles.
Outcome commit_one(xbase::DbArea& A, int area0, const CommitOptions& options);

}} // namespace cli::commit

// ---------------------------------------------------------------------------
// AIF-159 section 7.6 -- the ROLLBACK twin of the above.
//
// cmd_ROLLBACK had the identical blindness: it never consulted
// sql_transaction_state, so a native ROLLBACK DISCARDED THE BUFFER and left the
// SQL scope open. Same shape as the COMMIT half, and worse in one respect --
// COMMIT at least wrote the data before leaking the scope; ROLLBACK throws the
// user's staged work away and still leaves them inside a transaction they never
// opened.
//
// It could not be guarded in place. rollback_sql_transaction calls cmd_ROLLBACK
// DIRECTLY, so a guard on the command would refuse the SQL path itself. Hence
// the same split commit_area() got: the body lives here and the SQL path calls
// it, while the command wraps it behind the guard.
// ---------------------------------------------------------------------------
namespace cli { namespace rollback {

struct Outcome {
    std::size_t discarded_changes{0};
    int areas_touched{0};
};

// Discard the buffered changes of ONE area and report what was thrown away.
//
// This is the body a bare ROLLBACK runs, minus the argument parsing. It prints
// exactly what ROLLBACK prints; the only difference is that the counts come
// back instead of being dropped.
void rollback_area(xbase::DbArea& A, Outcome& out);

// WM-3e-2b (AIF-177): the same discard with the work-area slot given instead of
// looked up in the shell, and its line sent to `sink` (null: the CLI console,
// as rollback_area prints). Defined in table_rollback_core.cpp, which the ODBC
// driver also compiles; rollback_area above is the CLI's lookup over it.
void rollback_slot(int area0, Outcome& out, std::ostream* sink);

// The discard alone, adding to the running totals; no line printed. ROLLBACK
// ALL loops it over every slot.
void discard_slot(int area0, std::size_t& total_changes, int& areas_touched);

}} // namespace cli::rollback
