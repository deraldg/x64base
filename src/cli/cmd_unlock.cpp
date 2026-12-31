// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|UNLOCK
// command: UNLOCK
// category: locking
// status: supported
// noargs: unlock-current-record
// effect: release-lock
// mutates: lock-state
// usage-access: UNLOCK USAGE
// summary:
//   Release every lock this session holds in the work area (VFP UNLOCK), one record lock, or the table lock.
//
// usage:
//   UNLOCK USAGE
//   UNLOCK
//   UNLOCK <recno>
//   UNLOCK ALL
//   UNLOCK TABLE
//
// examples:
//   UNLOCK
//   UNLOCK 10
//   UNLOCK ALL
//   UNLOCK TABLE
//
// notes:
//   UNLOCK USAGE returns before open-table checks.
//   UNLOCK with no arguments (and UNLOCK ALL) releases every lock this session
//   holds in the current work area: each record lock and the LOCK TABLE lock,
//   as Visual FoxPro's UNLOCK does (owner card 2026-12-18 PT). Before, it
//   released only the current record and LOCK TABLE stayed held. Kept: a
//   reader lease, and the table lock of an open SQLSEL/ODBC write transaction
//   (its COMMIT or ROLLBACK releases it).
//   UNLOCK <recno> releases one record lock; UNLOCK TABLE only the table lock.
//   A lock another session holds stays, and UNLOCK says who holds it.
//   A lock that protects a change waiting under TABLE ON stays until COMMIT or
//   ROLLBACK, and UNLOCK says so.
//
// risk:
//   requires_open_table: yes except usage
//   mutates_lock_state: yes
//   mutates_table_data: no
//
// related:
//   LOCK
//   RLOCK
//   FLOCK
//

#include <sstream>
#include <string>
#include <cctype>

#include "cli/command_output.hpp"
#include "help/helpdata_messages.hpp"
#include "xbase.hpp"
#include "xbase_locks.hpp"
#include "textio.hpp"
#include "cli/table_row_locks.hpp"
#include "workarea_util.hpp"

// Changes made under LOCK TABLE have no record locks of their own (AIF-162).
static constexpr const char* kTableStays =
    " The table lock stays until COMMIT or ROLLBACK: changes are waiting under it.";

static std::string read_rest(std::istringstream& iss) {
    std::string s; std::getline(iss >> std::ws, s); return textio::trim(s);
}
static std::string up(std::string s) { for (auto& c: s) c = (char)std::toupper((unsigned char)c); return s; }

// True, and said so, when what UNLOCK was asked to release belongs to another
// session: its lock stays, so "unlocked" would be false (2026-12-30).
static bool held_by_another(const std::string& what, const xbase::locks::LockHolder& h)
{
    if (h.owner_id.empty() || h.owner_id == xbase::locks::current_owner().id) return false;
    cli::cmdout::print_line("UNLOCK: nothing released. " + what + " is locked by " +
                            (h.has_member ? h.member + " (" + h.owner_id + ")" : h.owner_id) + ".");
    return true;
}

static void print_unlock_usage_contract()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::UnlockUsageText);
}
void cmd_UNLOCK(xbase::DbArea& a, std::istringstream& iss) {
    // UNLOCK_USAGE_CONTRACT_BRANCH
    {
        const std::streampos usage_pos = iss.tellg();
        std::string usage_tok;
        if (iss >> usage_tok) {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }

            const std::string u = up(usage_tok);
            if (u == "USAGE" || u == "HELP" || u == "?") {
                print_unlock_usage_contract();
                return;
            }
        } else {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }
        }
    }

    if (!a.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::UnlockNoTableOpenText);
        return;
    }

    std::string rest = up(read_rest(iss));
    if (rest.empty() || rest == "ALL") {
        // VFP UNLOCK: every lock this session holds in this area.
        const bool keep = dottalk::table::keep_table_lock_for_changes(cli::slot_of_area(&a));
        const auto r = xbase::locks::release_user_locks(a, keep);
        std::string msg = "UNLOCK: released " + std::to_string(r.records) + " record lock(s)";
        if (r.table) msg += " and the table lock";
        msg += ".";
        if (r.kept_intent) {
            msg += " The table lock of the open SQL write transaction stays until COMMIT or ROLLBACK.";
        }
        if (r.kept_records)
            msg += " " + std::to_string(r.kept_records) + " record(s) with waiting changes stay locked until COMMIT or ROLLBACK.";
        if (keep) msg += kTableStays;
        cli::cmdout::print_line(msg);
        return;
    }

    if (rest == "TABLE") {
        if (dottalk::table::keep_table_lock_for_changes(cli::slot_of_area(&a))) {
            cli::cmdout::print_line(std::string("UNLOCK:") + kTableStays);
            return;
        }
        xbase::locks::unlock_table(a);
        xbase::locks::LockHolder h;
        if (xbase::locks::table_lock_holder(a, &h)) {
            if (held_by_another("The table", h)) return;
            if (h.owner_id == xbase::locks::current_owner().id) {   // another work area needs it
                cli::cmdout::print_line(std::string("UNLOCK:") + kTableStays);
                return;
            }
        }
        cli::cmdout::print_message(dottalk::helpdata::MessageId::UnlockTableUnlockedText);
        return;
    }

    // UNLOCK <n>
    try {
        std::uint64_t n = std::stoull(rest);
        xbase::locks::unlock_record(a, n);
        xbase::locks::LockHolder h;
        if (xbase::locks::record_lock_holder(a, n, &h) &&
            held_by_another("Record " + std::to_string(n), h)) return;
        if (xbase::locks::holds_record_staged(a, n, xbase::locks::current_owner())) {
            cli::cmdout::print_line("UNLOCK: record " + std::to_string(n) +
                " has a waiting change and stays locked until COMMIT or ROLLBACK.");
            return;
        }
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::UnlockRecordUnlockedText,
            {{"recno", std::to_string(n)}});
    } catch (...) {
        print_unlock_usage_contract();
    }
}
