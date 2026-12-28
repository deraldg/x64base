// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_commit.cpp
//
// COMMIT [ALL] [MANUAL|INTERACTIVE|AUTO]
//
// Contract:
// - TABLE ON buffers changes; REPLACE/DELETE lock each record as they stage it
//   (AIF-162). COMMIT applies the changes under those locks, then releases them.
// - COMMIT refuses, and keeps the buffer, when a record changed anyway.
// - COMMIT is not an atomic transaction across DBF, memo, and index storage.
//   It reports staged failure precisely and retains retry information.
// - COMMIT ALL commits all open areas with buffered changes.
// - COMMIT does not rebuild CDX/LMDB. CDX/LMDB has a runtime lifecycle:
//   key-field mutations, append, delete, and recall are handled by mutation hooks.
// - Legacy index rebuild behavior remains only for legacy index families:
//     * INX/IDX -> REINDEX
//     * CNX     -> REBUILD
//
// Notes:
// - MANUAL / INTERACTIVE / AUTO are accepted for compatibility, but CDX/LMDB
//   rebuilds are intentionally ignored by COMMIT.
//
// @dottalk.usage v1
// owner: DOT|COMMIT
// command: COMMIT
// category: data
// status: supported
// noargs: mutate
// effect: commit
// mutates: table-data table-buffer memo stale-state index journal
// usage-access: COMMIT USAGE
// summary:
//   Apply buffered TABLE changes to the current area or all open buffered areas,
//   releasing the record locks they held and reporting persistence-stage failures.
// notes:
//   A BUFFERED INSERT IS ASSIGNED ITS RECORD NUMBER HERE, NOT WHEN IT WAS
//   STAGED (owner ruling 2026-09-19, OI-043). The number a staged insert
//   carries is a BUFFER KEY: it orders the changes and joins a statement to
//   its own uncommitted rows. COMMIT always APPENDS an insert and the record
//   number it lands on is minted at that moment, so a recno read back inside
//   the transaction may differ from the one the row ends up with. Nothing may
//   treat a pre-commit recno as an address.
//   THE OLD BEHAVIOUR WAS NOT A WEAKER PROMISE BUT A WRONG ONE. An insert
//   whose staged number was still in range was written OVER whatever record
//   already held it, so a table that grew between the INSERT and the COMMIT
//   lost a live row with no message. A DBF record's identity is its physical
//   position, so a reservation held across a window is a promise about a gap,
//   and a gap cannot exist in the file.
//   UPDATE and DELETE are unaffected: they name records that already exist.
//
// usage:
//   COMMIT USAGE
//   COMMIT
//   COMMIT ALL
//   COMMIT MANUAL
//   COMMIT INTERACTIVE
//   COMMIT AUTO
//   COMMIT ALL MANUAL
//   COMMIT ALL INTERACTIVE
//   COMMIT ALL AUTO
//
// notes:
//   COMMIT with no arguments applies buffered changes for the current area.
//   COMMIT ALL applies buffered changes for all open buffered areas.
//   TABLE ON buffers changes; COMMIT applies them under the record locks
//   taken when they were made, then releases those. The user's own LOCK stays.
//   COMMIT refuses, writes nothing and keeps the buffer when a record was
//   changed since by something that ignored its lock. ROLLBACK, then redo it.
//   MANUAL, INTERACTIVE, and AUTO are accepted for compatibility.
//   COMMIT does not rebuild CDX or LMDB containers.
//   Legacy INX/IDX and CNX rebuild behavior remains only for legacy index families.
//   COMMIT is a data mutation command when buffers contain changes.
//   COMMIT is write-ahead journaled: it durably records a redo log plus a COMMIT
//   marker before applying buffered changes to the DBF, and aborts the commit if
//   that durable sync fails. Committed journals are replayed on crash recovery at
//   open. THE BACK HALF IS ALSO SYNCED: the table's contents are forced to stable
//   media BEFORE the redo log is deleted, because writeCurrent reaches only the OS
//   page cache and a log removed ahead of the platter would leave a power cut with
//   neither copy. If that sync fails the log is KEPT and the area is marked stale;
//   replay is idempotent, so a surviving log costs one repeat and a deleted one
//   costs the transaction.
//   BOTH SYNCS ARE GATED ON TABLE BUFFER PERSISTENT. Under the default RamOnly
//   there is no journal at all, so COMMIT is NOT durable by default and never has
//   been -- said plainly here because the paragraph above describes a protocol a
//   reader could otherwise assume is always running.
//   Atomicity and durability are partial (ACID beta-1), not a full transaction.
//   A registered BEFORE trigger is asked, at commit entry, whether each buffered
//   record may be written, and may refuse. A refusal aborts the WHOLE area
//   transaction -- one COMMIT marker covers the area, so one record cannot be
//   refused while the rest commit durably. Nothing is journaled, the buffer is
//   retained for correction and retry, and the refusal is reported at ERROR
//   severity so STOP_ON_ERROR governs it.
//   No BEFORE trigger registered means no cost and no behaviour change.
//
// risk:
//   writes_dbf_records: yes when buffered changes exist
//   writes_memo: when buffered memo changes exist
//   record_locking: yes; from the buffered change until COMMIT or ROLLBACK
//   clears_table_buffer_changes: on successful commit
//   writes_write_ahead_journal: yes under PERSISTENT (durable redo log + COMMIT
//     marker before apply, and a durable sync of the table before the log is
//     deleted); no journal at all under the default RamOnly
//   partial_commit_possible: yes -- and this is a PER-AREA statement. COMMIT ALL
//     is a loop of independent per-area commits, so a group of areas has no
//     atomicity at all (AIF-160)
//   refusable_by_before_trigger: yes (whole transaction; nothing journaled)
//   cdx_lmdb_rebuild: no
//
// related:
//   TABLE
//   REPLACE
//   CALCWRITE
//   ROLLBACK
//   REINDEX
//   REBUILD
//

#include <algorithm>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <cctype>
#include <cstdint>
#include <limits>
#include <vector>

#include "xbase.hpp"
#include "xbase_locks.hpp"
#include "cli/append_fence.hpp"
#include "xbase/trigger_hooks.hpp"   // AIF-087 M2b: BEFORE phase at commit entry
#include "xbase/durable.hpp"        // AIF-161: durable_sync before the log dies
#include "cli/group_log.hpp"        // AIF-160: one decision that spans N journals

#include <optional>                 // AIF-160: guards that outlive phase 1

#include "cli/command_output.hpp"
#include "cli/table_core_output.hpp"   // WM-3e-2b: the core prints through this
#include "cli/settings.hpp"
#include "cli/table_state.hpp"
#include "cli/table_buffer.hpp"   // AIF-159: the verdict type this file fills in
#include "cli/order_state.hpp"
#include "memo/memo_manager.hpp"
#include "memo/memo_auto.hpp"        // AIF-178 M2: the bound memo backend, to sync it

#include "workarea_util.hpp"
#include "sqlsel_statement.hpp"   // AIF-159 s3: sqlsel::transaction_active()
#if DOTTALK_HAS_XINDEX
// Legacy index rebuild commands. CDX/LMDB is not rebuilt by COMMIT.
void cmd_REINDEX(xbase::DbArea& A, std::istringstream& args);
void cmd_REBUILD(xbase::DbArea& A, std::istringstream& args);

// SET INDEXTXN (default ON since 2026-12-11): transactional in-COMMIT index maintenance.
#include "xindex/attach.hpp"          // xindex::ensure_manager
#include "xindex/index_manager.hpp"   // IndexManager::{isCdx,beginBulkWrite,commitBulkWrite,abortBulkWrite}
#include "xbase/index_hooks.hpp"      // xbase::index_hooks::{capture,apply_replace}
#include "cli/order_hooks.hpp"        // orderhooks::reconcile_after_mutation
#endif

extern "C" xbase::XBaseEngine* shell_engine();

using cli::Settings;


// ---------------------------------------------------------------------------
// WM-3e-2b (AIF-177): the commit protocol now lives in table_commit_core.cpp,
// which the ODBC driver also compiles. What stays here is the shell: argument
// parsing, the work-area lookup, the SET TALK / SET INDEXTXN reads, and the
// console the core prints to -- registered below, so the CLI prints exactly
// what it printed before the move.
// ---------------------------------------------------------------------------
namespace {

const bool kCoreOutputHost = [] {
    cli::coreout::Host host;
    host.print_prefixed = &cli::cmdout::print_prefixed_message;
    host.message_text   = &cli::cmdout::message_text;
    cli::coreout::set_host(host);
    return true;
}();

static void print_commit_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::CommitUsageText);
}

} // namespace

namespace cli { namespace commit {

// The CLI's commit_group: SET INDEXTXN read here. The rest of the contract is
// at the definition, in table_commit_core.cpp.
GroupCommitResult commit_group(const std::vector<GroupMember>& members,
                               bool talk,
                               bool interactive_rebuild)
{
    CommitOptions options;
    options.talk                = talk;
    options.interactive_rebuild = interactive_rebuild;
    options.index_txn           = cli::Settings::indexTxnOn();
    return commit_group(members, options);
}

}} // namespace cli::commit


// ---------------------------------------------------------------------------
// AIF-159: hand the verdict out.
//
// commit_area() is the single-area body of cmd_COMMIT lifted verbatim, so the
// two cannot drift: cmd_COMMIT now calls it. Everything observable is the same
// -- slot_of_area first, the same CommitCannotDetermineAreaText on failure, the
// same SET TALK read, the same commit_one_area call. Only the return differs.
// ---------------------------------------------------------------------------
namespace cli { namespace commit {

std::string describe(const Outcome& outcome)
{
    switch (outcome.verdict) {
        case Verdict::Complete:
            return "the buffered changes are committed";
        case Verdict::NoChanges:
            return "there were no buffered changes to commit";
        case Verdict::PartialRecordFailure:
            return "COMMIT applied " + std::to_string(outcome.applied_ok) +
                   " record(s) and could not apply " + std::to_string(outcome.applied_fail) +
                   "; the unapplied changes are still buffered";
        case Verdict::FinalizeFailure:
            return "COMMIT applied the records but a finalize step failed "
                   "(memo, index, or journal); the buffered changes were restored";
        case Verdict::RefusedByTrigger:
            return "a BEFORE trigger refused the commit; nothing was applied and "
                   "the changes are still buffered";
        case Verdict::RefusedByRule:
            return "a new row leaves a REQUIRED field without a value; nothing was "
                   "applied and the changes are still buffered";
        case Verdict::RefusedByConflict:
            return "a record was changed by another program after it was changed "
                   "here; nothing was applied and the changes are still buffered";
        case Verdict::AreaUnknown:
            return "the work area holding the buffered changes could not be "
                   "determined; nothing was attempted";
    }
    return "COMMIT reported an unrecognized verdict";
}

void commit_area(xbase::DbArea& A, bool interactive_rebuild, Outcome& out)
{
    out = Outcome{};

    const int area0 = cli::slot_of_area(&A);
    if (area0 < 0) {
        cli::cmdout::print_prefixed_message(
            "COMMIT", dottalk::helpdata::MessageId::CommitCannotDetermineAreaText);
        out.verdict = Verdict::AreaUnknown;
        return;
    }

    CommitOptions options;
    options.talk                = Settings::instance().talk_on.load();
    options.interactive_rebuild = interactive_rebuild;
    options.index_txn           = cli::Settings::indexTxnOn();
    out = commit_one(A, area0, options);
}

}} // namespace cli::commit

void cmd_COMMIT(xbase::DbArea& A, std::istringstream& in) {
    auto* eng = shell_engine();
    if (!eng) {
        cli::cmdout::print_prefixed_message(
            "COMMIT", dottalk::helpdata::MessageId::CommitEngineUnavailableText);
        return;
    }

    bool all = false;
    bool interactive_rebuild = false;

    for (std::string tok; in >> tok; ) {
        std::string up = tok;
        for (auto& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

        if (up == "USAGE" || up == "HELP" || up == "?") {
            print_commit_usage();
            return;
        } else if (up == "ALL") {
            all = true;
        } else if (up == "MANUAL" || up == "INTERACTIVE") {
            interactive_rebuild = true;
        } else if (up == "AUTO") {
            interactive_rebuild = false;
        } else {
            print_commit_usage();
            return;
        }
    }


    // AIF-159 section 3 -- REFUSE A NATIVE COMMIT INSIDE A SQL TRANSACTION.
    //
    // The hazard: this command knows nothing about sql_transaction_state, so a
    // native COMMIT applies the buffer and leaves the SQL scope OPEN. Every
    // later autocommit DML then sees state.active and STAGES instead of
    // committing. The user opened no transaction, is now in one, and nothing
    // says so -- each statement reports success while the writes pile up
    // unapplied.
    //
    // Refuse rather than release, on the owner's ruling 2026-09-09, because
    // SET MODE already refuses on exactly this hazard: "SET MODE: COMMIT or
    // ROLLBACK the active SQL transaction first" (src/cli/cmd_set.cpp:730).
    // One policy for one hazard beats two answers in one codebase.
    //
    // THE GUARD IS ON THE COMMAND, NOT ON cli::commit::commit_area(). That
    // separation is the whole reason the earlier refactor was worth doing:
    // commit_sql_transaction calls the shared body, so a SQL-mode COMMIT still
    // reaches the buffer and cannot refuse itself here.
    //
    // Placed after the argument loop so COMMIT USAGE still prints, and before
    // both branches so COMMIT ALL is covered too -- ALL would otherwise walk
    // into the enlisted area from the side.
    if (sqlsel::transaction_active()) {
        std::cout << "COMMIT: a SQL transaction is active; end it with COMMIT or "
                     "ROLLBACK in SQL mode (SET MODE SQL). A native COMMIT would "
                     "apply the buffer and leave the transaction open.\n";
        return;
    }

    const bool talk = Settings::instance().talk_on.load();

    if (!all) {
        // AIF-159: same work, same output; the verdict is simply available now.
        cli::commit::Outcome outcome;
        cli::commit::commit_area(A, interactive_rebuild, outcome);
        return;
    }

    // COMMIT ALL
    int attempted = 0;
    int committed = 0;
    int failed = 0;
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        auto& Ai = eng->area(i);
        if (!Ai.isOpen()) continue;
        if (!dottalk::table::is_enabled(i)) continue;

        auto& tb = dottalk::table::get_tb(i);
        if (tb.empty()) continue;

        cli::commit::CommitOptions options;
        options.talk                = talk;
        options.interactive_rebuild = interactive_rebuild;
        options.index_txn           = cli::Settings::indexTxnOn();
        const cli::commit::Outcome result = cli::commit::commit_one(Ai, i, options);
        if (!result.attempted()) continue;
        ++attempted;
        if (result.complete()) ++committed;
        else                   ++failed;
    }

    if (attempted == 0) {
        cli::cmdout::print_prefixed_message(
            "COMMIT ALL", dottalk::helpdata::MessageId::CommitAllNoBufferedText);
    } else {
        cli::cmdout::print_prefixed_message(
            "COMMIT ALL", dottalk::helpdata::MessageId::CommitAllCompleteText,
            {{"committed", std::to_string(committed)}, {"failed", std::to_string(failed)}});
    }
}

// ---------------------------------------------------------------------------
// GROUPCOMMIT -- COMMIT ALL's atomic twin (AIF-160)
//
// A SEPARATE VERB, per decision 6.4. COMMIT and COMMIT ALL are byte-for-byte
// unchanged, which AIF-159 spent four commits earning and this lane does not
// spend.
//
// THE CONTRAST IS THE WHOLE POINT, and the two commands sit next to each other
// so a reader sees it: COMMIT ALL loops areas and commits each independently,
// not stopping on failure. A crash between its second and third member leaves
// two tables written and one not, each of them perfectly consistent with its own
// journal, and the transaction the user meant torn in half. GROUPCOMMIT prepares
// every member, writes ONE durable decision, and only then applies. There is no
// instant at which some members are committed and others are not.
//
// STRAIGHT PROSE, NOT THE MESSAGE CATALOGUE. This verb is experimental and its
// output will change while the lane settles; minting catalogue MessageIds now
// would freeze wording that is not ready, and every one of them would need a
// locale row. std::cout matches how the durable_sync warnings in this file and
// in cmd_workspace.cpp already report.
// @dottalk.usage v1
// owner: DOT|GROUPCOMMIT
// command: GROUPCOMMIT
// category: data
// status: supported
// noargs: mutate
// effect: commit
// mutates: table-data table-buffer memo stale-state index journal group-log
// usage-access: GROUPCOMMIT USAGE
// summary:
//   Commit every buffered area as ONE atomic decision, so a crash leaves
//   either ALL members applied or NONE. COMMIT ALL's atomic twin.
// usage:
//   GROUPCOMMIT USAGE
//   GROUPCOMMIT
//   GROUPCOMMIT AUTO
//   GROUPCOMMIT MANUAL
// notes:
//   AUTO is the default. Arguments may appear in any order and the LAST of
//   AUTO/MANUAL wins; an unrecognized argument is REFUSED and nothing commits.
//   Refused outright while a SQL transaction is active.
//   Requires TABLE BUFFER ON PERSISTENT for the guarantee to survive a power
//   cut. TABLE BUFFER PERSISTENT alone sets the mode WITHOUT enabling the
//   buffer, so no journal is opened and there is nothing to recover.
//   If a member does not finish applying, the group has still COMMITTED and
//   that member's journal replays at the next USE. Its buffer is left holding
//   a copy of an ALREADY-COMMITTED transaction, so COMMIT is refused and
//   CLOSE, USE and QUIT each prompt and cancel. ROLLBACK is the exit: it
//   discards the stale buffer and KEEPS the journal.
// related:
//   COMMIT, ROLLBACK, TABLE BUFFER, USE
//
void cmd_GROUPCOMMIT(xbase::DbArea& A, std::istringstream& in) {
    (void)A;   // the group is gathered from the engine, not from the current area

    auto* eng = shell_engine();
    if (!eng) {
        std::cout << "GROUPCOMMIT: engine unavailable.\n";
        return;
    }

    bool interactive_rebuild = false;
    for (std::string tok; in >> tok; ) {
        std::string up = tok;
        for (auto& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

        if (up == "USAGE" || up == "HELP" || up == "?") {
            std::cout <<
                "GROUPCOMMIT -- commit every buffered area as ONE atomic decision.\n"
                "  GROUPCOMMIT              commit all dirty areas as one group\n"
                "  GROUPCOMMIT AUTO         rebuild indexes without prompting (default)\n"
                "  GROUPCOMMIT MANUAL       prompt on index rebuild\n"
                "  GROUPCOMMIT USAGE        this text\n"
                "\n"
                "Arguments may appear in any order; the LAST of AUTO/MANUAL wins. An\n"
                "unrecognized argument is REFUSED and nothing is committed.\n"
                "\n"
                "Unlike COMMIT ALL, which commits each area independently, a crash\n"
                "during GROUPCOMMIT leaves either ALL members applied or NONE.\n"
                "\n"
                "REQUIRES 'TABLE BUFFER ON PERSISTENT' for that guarantee to survive a\n"
                "power cut, and the ON is load-bearing: 'TABLE BUFFER PERSISTENT' alone\n"
                "sets the mode WITHOUT enabling the buffer, so no journal is opened and\n"
                "there is nothing to recover. Under the default RamOnly there is no log.\n"
                "\n"
                "IF A MEMBER DOES NOT FINISH APPLYING, the group has still COMMITTED and\n"
                "that member's journal replays at the next USE of its table. Its buffer\n"
                "is left holding a copy of a transaction that ALREADY committed, so\n"
                "COMMIT is refused and CLOSE, USE and QUIT each prompt and cancel.\n"
                "ROLLBACK is the exit: it discards the stale buffer and KEEPS the\n"
                "journal, which is what lets the next USE finish the transaction.\n";
            return;
        } else if (up == "MANUAL" || up == "INTERACTIVE") {
            interactive_rebuild = true;
        } else if (up == "AUTO") {
            interactive_rebuild = false;
        } else {
            std::cout << "GROUPCOMMIT: unrecognized argument '" << tok
                      << "'. GROUPCOMMIT USAGE for help.\n";
            return;
        }
    }

    // Same refusal as COMMIT, for the same reason (AIF-159 section 3): this
    // command knows nothing about sql_transaction_state, so it would apply the
    // buffer and leave the SQL scope open.
    if (sqlsel::transaction_active()) {
        std::cout << "GROUPCOMMIT: a SQL transaction is active; end it with COMMIT or "
                     "ROLLBACK in SQL mode (SET MODE SQL).\n";
        return;
    }

    std::vector<cli::commit::GroupMember> members;
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        auto& Ai = eng->area(i);
        if (!Ai.isOpen()) continue;
        if (!dottalk::table::is_enabled(i)) continue;
        if (dottalk::table::get_tb(i).empty()) continue;

        cli::commit::GroupMember m;
        m.A     = &Ai;
        m.area0 = i;
        members.push_back(m);
    }

    if (members.empty()) {
        std::cout << "GROUPCOMMIT: no buffered changes in any area.\n";
        return;
    }

    const bool talk = Settings::instance().talk_on.load();
    const cli::commit::GroupCommitResult r =
        cli::commit::commit_group(members, talk, interactive_rebuild);

    if (!r.committed) {
        std::cout << "GROUPCOMMIT: REFUSED -- " << r.error << ".\n"
                  << "  NOTHING was applied and no group decision was written."
                     " Every buffer is intact.\n";
        return;
    }

    std::cout << "GROUPCOMMIT: committed " << r.members << " table(s) as one group, "
              << r.applied_ok << " record(s) applied";
    if (r.applied_bad > 0) std::cout << ", " << r.applied_bad << " failed";
    std::cout << ".\n";

    // The group is COMMITTED. A member that did not finish applying has not lost
    // its transaction -- its journal still carries the P record and the decision
    // row exists, so the next USE of that table replays it. Saying so matters:
    // this is the one place where reporting a failure and losing data are
    // genuinely different things, and a reader who assumes the usual meaning of
    // "failed" would reach for a backup they do not need.
    if (!r.error.empty()) {
        std::cout << "  NOTE: " << r.error << ".\n";
    }
}
