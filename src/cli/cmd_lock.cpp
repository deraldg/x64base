// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// cmd_lock.cpp -- owner-aware UI (works with the back-compat shims too)
// @dottalk.usage v1
// owner: DOT|LOCK
// command: LOCK
// category: concurrency
// status: supported
// noargs: mutate
// effect: lock
// mutates: lock-state
// usage-access: LOCK USAGE
// summary:
//   Acquire record or table locks for the current table and inspect lock status
//   or lock ownership.
//
// usage:
//   LOCK USAGE
//   LOCK
//   LOCK <n>
//   LOCK ALL
//   LOCK TABLE
//   LOCK STATUS
//   LOCK WHO [<n>|READERS]
//
// notes:
//   LOCK requires an open table except for LOCK USAGE.
//   LOCK with no arguments locks the current record.
//   LOCK <n> locks record n.
//   LOCK ALL and LOCK TABLE lock the entire table.
//   LOCK STATUS reports table and current-record lock state.
//   LOCK WHO <n> reports the owner of record n when a lock is recorded.
//   TABLE ON locks each changed record by itself; LOCK is not needed for that.
//   A LOCK the user takes stays after COMMIT and ROLLBACK, until UNLOCK.
//   A lock that is not granted is recorded as an error: STOP_ON_ERROR ERROR stops
//   the script there, and ERROR_STATE() reads ERROR.
//   LOCK mutates lock state but does not mutate table data.
//
// risk:
//   mutates_lock_state: yes
//   mutates_table_data: no
//   requires_open_table: yes except usage
//   uses_current_owner: yes
//
// related:
//   UNLOCK
//   DELETE
//   COMMIT
//

#include <sstream>
#include <iostream>
#include <string>
#include <cctype>

#include "cli/command_output.hpp"
#include "help/helpdata_messages.hpp"
#include "xbase.hpp"
#include "xbase_locks.hpp"
#include "cli/table_row_locks.hpp"
#include "workarea_util.hpp"
#include "textio.hpp"

static std::string read_rest(std::istringstream& iss) {
    std::string s; std::getline(iss >> std::ws, s); return textio::trim(s);
}
static std::string up(std::string s) {
    for (auto& c: s) c = (char)std::toupper((unsigned char)c);
    return s;
}

static void print_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::LockUsageText);
    std::cout << "  LOCK WHO [READERS] -- shared reader lease owners\n";
}

static std::string lock_state_text(bool locked) {
    return cli::cmdout::message_text(
        locked
            ? dottalk::helpdata::MessageId::LockStateLockedText
            : dottalk::helpdata::MessageId::LockStateUnlockedText);
}

// AIF-144 stage 1. Render a holder for a human.
//
// The two shapes are deliberately different sentences, not one sentence with a
// blank in it. R6: "no member was recorded" is a FACT about a lock taken by an
// older build, and it must not look like a member whose name is empty. LOCK WHO
// previously printed the process token alone -- a command named WHO answering
// with a pid -- and a blank would have been the same defect with more spaces.
static std::string holder_text(const xbase::locks::LockHolder& h) {
    if (h.has_member) return h.member + " (" + h.owner_id + ")";
    return h.owner_id + " (no member recorded)";
}

// WM-6 (AIF-177): where a table lock stands on the write-intent ladder. Empty
// for an ordinary table lock, so every existing line reads as before.
static std::string ladder_text(const xbase::locks::LockHolder& h) {
    if (h.intent && h.pending) return " -- write intent, commit pending";
    if (h.intent) return " -- write intent";
    if (h.pending) return " -- commit pending";
    return std::string();
}

static std::string lock_owner_clause(const std::string& owner) {
    if (owner.empty()) {
        return std::string();
    }
    return cli::cmdout::message_text(
        dottalk::helpdata::MessageId::LockOwnerClauseText,
        {{"owner", owner}});
}

static void show_status(xbase::DbArea& a) {
    if (!a.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::LockStatusNoTableOpenText);
        return;
    }
    xbase::locks::LockHolder th;
    const bool tlocked = xbase::locks::table_lock_holder(a, &th);
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::LockStatusTableLineText,
        {
            {"state", lock_state_text(tlocked)},
            {"owner_clause", tlocked ? lock_owner_clause(holder_text(th) + ladder_text(th)) : std::string()}
        });

    const std::uint64_t rn = a.recno64();
    if (rn > 0) {
        xbase::locks::LockHolder rh;
        const bool rlocked = xbase::locks::record_lock_holder(a, rn, &rh);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::LockStatusRecordLineText,
            {
                {"recno", std::to_string(rn)},
                {"state", lock_state_text(rlocked)},
                {"owner_clause", rlocked ? lock_owner_clause(holder_text(rh)) : std::string()}
            });
    }
}

static void show_who(xbase::DbArea& a, std::uint64_t n) {
    xbase::locks::LockHolder h;
    if (!xbase::locks::record_lock_holder(a, n, &h)) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::LockWhoNoneText,
            {{"recno", std::to_string(n)}});
        return;
    }
    // The member rides in the existing {owner} placeholder, so the message
    // catalog is untouched and no new MessageId is minted -- the same technique
    // the GPS repair used for its state words on the same day.
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::LockWhoOwnedText,
        {{"recno", std::to_string(n)}, {"owner", holder_text(h)}});
}

void cmd_LOCK(xbase::DbArea& a, std::istringstream& iss) {
    std::string rest = up(read_rest(iss));
    if (rest.rfind("LOCK ", 0) == 0) {
        rest = textio::trim(rest.substr(5));
    } else if (rest == "LOCK") {
        rest.clear();
    }
    if (rest == "USAGE" || rest == "HELP" || rest == "?" ||
        rest == "LOCK USAGE" || rest == "LOCK HELP" || rest == "LOCK ?") {
        print_usage();
        return;
    }

    if (rest == "STATUS") { show_status(a); return; }

    if (!a.isOpen()) {
        cli::cmdout::emit_error(dottalk::helpdata::MessageId::LockNoTableOpenText, xbase::error::e_no_table_open());
        return;
    }
    const auto& me = xbase::locks::current_owner();

    if (rest.empty()) {
        const std::uint64_t rn = a.recno64();
        if (rn == 0) {
            cli::cmdout::emit_error(dottalk::helpdata::MessageId::LockNoCurrentRecordText, xbase::error::e_invalid_current_record());
            return;
        }
        std::string err;
        if (xbase::locks::try_lock_record(a, rn, me, &err)) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::LockRecordLockedText,
                {{"recno", std::to_string(rn)}});
        } else {
            cli::cmdout::emit_error(
                dottalk::helpdata::MessageId::LockFailedText,
                xbase::error::e_lock_refused(),
                {{"detail", err}});
        }
        return;
    }

    if (rest == "ALL" || rest == "TABLE") {
        std::string err;
        const bool held_already = xbase::locks::holds_table_lock(a);
        if (xbase::locks::try_lock_table(a, me, &err)) {
            // The lock of changes waiting in another work area ends with them too.
            xbase::locks::LockHolder h;
            const bool lent = !held_already && xbase::locks::table_lock_holder(a, &h) && h.intent;
            if (lent) xbase::locks::forget_table_borrow(a);
            if (lent || !dottalk::table::note_user_table_lock(cli::slot_of_area(&a))) {
                cli::cmdout::print_line("LOCK: the table is already locked by the waiting changes, "
                                        "until COMMIT or ROLLBACK.");
                return;
            }
            cli::cmdout::print_message(dottalk::helpdata::MessageId::LockTableLockedText);
        } else {
            cli::cmdout::emit_error(
                dottalk::helpdata::MessageId::LockFailedText,
                xbase::error::e_lock_refused(),
                {{"detail", err}});
        }
        return;
    }

    if (rest.rfind("WHO", 0) == 0) {
        std::istringstream tmp(rest);
        std::string who; tmp >> who; // WHO
        std::string nstr; std::getline(tmp >> std::ws, nstr);
        if (nstr.empty() || nstr == "READERS") {
            // WM-6: readers now share a table with a write-intent lock, so
            // name it beside them. An ordinary table lock admits no reader
            // and is reported by LOCK STATUS, as before.
            xbase::locks::LockHolder th;
            if (xbase::locks::table_lock_holder(a, &th) && (th.intent || th.pending))
                std::cout << "LOCK table: " << holder_text(th) << ladder_text(th) << "\n";
            for (const auto& holder : xbase::locks::reader_lock_holders(a))
                std::cout << "LOCK reader: " << holder_text(holder) << "\n";
            return;
        }
        try { show_who(a, std::stoull(nstr)); }
        catch (...) { print_usage(); }
        return;
    }

    // LOCK <n>
    try {
        std::uint64_t n = std::stoull(rest);
        std::string err;
        if (xbase::locks::try_lock_record(a, n, me, &err)) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::LockRecordLockedText,
                {{"recno", std::to_string(n)}});
        } else {
            cli::cmdout::emit_error(
                dottalk::helpdata::MessageId::LockFailedText,
                xbase::error::e_lock_refused(),
                {{"detail", err}});
        }
    } catch (...) {
        print_usage();
    }
}
