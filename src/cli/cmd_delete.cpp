// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_delete.cpp -- DELETE with implicit filesystem record locking
//
// Incremental indexing behavior:
// - Direct-write mode: if a CDX/LMDB or CNX backend is active, DELETE snapshots
//   all relevant tag keys for the current record before delete, then removes
//   that recno from all captured tags after delete succeeds.
// - Buffered/table mode: unchanged here; COMMIT remains responsible for rebuild.
//
// SET FILTER behavior:
// - DELETE honors active SET FILTER in ALL / REST / NEXT / FOR scans.
// - No-arg DELETE (current record) remains explicit on the current row.
//
// Traversal behavior:
// - DELETE snapshots target recnos first, then deletes by recno.
// - This avoids mutating an active index while simultaneously iterating it.
// - ALL / FOR use ordered snapshot traversal when an order is active.
// - REST / NEXT preserve current navigation semantics through the shared selector.
//
// Stabilization notes:
// - If index snapshot/apply fails while an order/index backend is active,
//   DELETE still succeeds at the data layer, but a warning is emitted that the
//   active index may now require rebuild.
// - After a successful delete, current navigation is refreshed best-effort.

// @dottalk.usage v1
// owner: DOT|DELETE
// command: DELETE
// category: data
// status: supported
// noargs: mutate
// effect: mutate
// mutates: table-data deletion-flag index stale-state cursor
// usage-access: DELETE USAGE
// summary:
//   Mark the current record or selected records deleted, honoring filters and
//   applying index delete snapshots in direct-write mode.
//
// usage:
//   DELETE USAGE
//   DELETE
//   DELETE ALL
//   DELETE REST
//   DELETE NEXT <n>
//   DELETE FOR <field> <op> <value>
//
// notes:
//   DELETE FOR refuses, before any row changes, when the FOR could not be
//   evaluated on some row (2026-12-15 PT; same check as COUNT). Spec WRITE_FOR_REFUSE.
//   DELETE with no arguments deletes the current record.
//   DELETE requires an open table except for DELETE USAGE.
//   DELETE honors active SET FILTER in ALL, REST, NEXT, and FOR scans.
//   DELETE snapshots target recnos before mutating to avoid active-index traversal mutation.
//   Direct-write mode captures index keys before delete and applies index delete snapshots after delete.
//   Buffered table mode leaves rebuild or final application to COMMIT.
//   DELETE marks fields stale best-effort and refreshes current navigation best-effort.
//   If index snapshot or apply fails, data delete may still succeed and a rebuild warning is emitted.
//
// risk:
//   marks_records_deleted: yes
//   record_locking: yes
//   writes_table_data: yes
//   updates_indexes: direct-write snapshot path when available
//   marks_stale_field: yes
//   cursor_movement: during selected deletes
//   cursor_restore: best effort
//   requires_open_table: yes except usage
//
// related:
//   RECALL
//   PACK
//   TABLE
//   COMMIT
//   COUNT
//   SET FILTER
//

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "textio.hpp"
#include "xbase.hpp"
#include "xbase_locks.hpp"
#include "cli/command_output.hpp"
#include "cli/command_registry.hpp"
#include "cli/table_state.hpp"
#include "cli/table_row_locks.hpp"
#include "cli/foreign_keys.hpp"
#include "cli/scan_selector.hpp"
#include "cli/expr/normalize_where.hpp"
#include "cli/nav_move.hpp"
#include "cli/order_state.hpp"
#include "xindex/index_manager.hpp"
#include "xindex/attach.hpp"

#include "workarea_util.hpp"
// Provided by the interactive shell.
extern "C" xbase::XBaseEngine* shell_engine(void);

using namespace std;

namespace {

struct CursorRestore {
    xbase::DbArea* area{nullptr};
    std::uint64_t saved{0};
    bool active{false};

    explicit CursorRestore(xbase::DbArea& a) : area(&a) {
        saved = a.recno64();
        active = saved >= 1 && a.hasRecno(saved);
    }

    ~CursorRestore() {
        if (!active || !area) return;
        try {
            (void)area->gotoRec64(saved);
            (void)area->readCurrent();
        } catch (...) {
        }
    }
};


static void print_delete_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::DeleteUsageText);
}

static bool is_delete_usage_request(const std::string& raw)
{
    std::string t = textio::up(textio::trim(raw));

    // Some dispatch paths pass the whole raw line ("DELETE USAGE")
    // instead of only the command tail ("USAGE"). Accept both.
    if (t.rfind("DELETE ", 0) == 0) {
        t = textio::up(textio::trim(t.substr(7)));
    }

    return t == "USAGE" || t == "HELP" || t == "?";
}

static void mark_all_fields_stale_best_effort(xbase::DbArea& A, int area0) {
    if (area0 < 0) return;
    try {
        const int n = A.fieldCount();
        for (int field1 = 1; field1 <= n; ++field1) {
            dottalk::table::mark_stale_field(area0, field1);
        }
    } catch (...) {
    }
}

static bool parse_for_clause(std::istringstream& iss,
                             std::string& fld, std::string& op, std::string& val)
{
    std::streampos pos = iss.tellg();
    std::string kw;
    if (!(iss >> kw)) { iss.clear(); iss.seekg(pos); return false; }
    if (textio::up(kw) != "FOR") { iss.clear(); iss.seekg(pos); return false; }
    if (!(iss >> fld)) { iss.clear(); iss.seekg(pos); return false; }
    if (!(iss >> op )) { iss.clear(); iss.seekg(pos); return false; }

    std::string rest;
    std::getline(iss, rest);
    val = textio::unquote(textio::trim(rest));

    return !fld.empty() && !op.empty();
}

static void refresh_after_delete_best_effort(xbase::DbArea& area)
{
    try {
        if (orderstate::hasOrder(area)) {
            cli::nav::refresh_current(area, "DELETE");
        }
    } catch (...) {
    }
}

// AIF-184 FK2: the rows may not leave while a row of another table names them.
// All of them are asked at once, so a refusal comes before the first is
// flagged. `holds` keeps the table locked until the caller has flagged them.
static bool foreign_keys_allow(xbase::DbArea& area, const std::vector<std::uint64_t>& recnos,
                               dottalk::fkeys::HoldsPtr& holds)
{
    std::string why;
    // Beside an interrupted COMMIT no row can be locked; say so, once.
    if (xbase::locks::interrupted_commit_waits(area, &why)) {
        cli::cmdout::print_line("DELETE: refused -- " + why + ".");
        return false;
    }
    if (dottalk::fkeys::check_delete(area, recnos, holds, why) == dottalk::fkeys::Verdict::Ok) return true;
    cli::cmdout::print_line("DELETE: refused -- " + why + ".");
    return false;
}

static bool delete_current_with_lock(xbase::DbArea& area)
{
    const std::uint64_t rn = area.recno64();
    if (rn == 0) return false;

    // DQ-0075 (owner 2026-12-17 PT): keeps a record lock the caller already
    // holds, and makes no record lock file under the caller's table lock.
    std::string err;
    xbase::locks::RecordWriteLock rec_lock;
    if (!rec_lock.acquire(area, rn, &err)) return false;

    bool ok = false;

    try {
        if (!area.readCurrent()) {
            ok = false;
        } else if (area.isDeleted()) {
            ok = true;
        } else {
            // Ruling D1 (owner 2026-12-17 PT, AIF-202): a deleted record STAYS
            // in every index order, as in dBASE / Clipper / VFP; SET DELETED
            // decides whether a reader sees it. So DELETE only sets the flag and
            // leaves the index keys alone. Before D1 this path and the buffered
            // COMMIT erased the keys, while BROWSE, SQL ERASE, CNX REBUILD and
            // REINDEX CDX kept them, so an order depended on how a row was
            // deleted.
            ok = area.deleteCurrent();
        }
    } catch (...) {
        ok = false;
    }

    rec_lock.release();

    if (ok) {
        const int area0 = cli::slot_of_area(&area);
        mark_all_fields_stale_best_effort(area, area0);
        refresh_after_delete_best_effort(area);
    }

    return ok;
}

// Buffered delete: stage a CHANGE_DELETE in the table buffer and journal a D redo
// record, deferring the actual DBF/index mutation to COMMIT (or discard on
// ROLLBACK / crash recovery). Used only when TABLE BUFFER is enabled; the
// write-through path (with the Phase 1.3d batched index) remains the default.
static bool buffer_delete_recno(int area0, std::uint64_t recno) {
    if (recno == 0) return false;
    auto& tb = dottalk::table::get_tb(area0);
    const auto prio = tb.add_change(recno, dottalk::table::CHANGE_DELETE);
    if (prio == 0) {
        cli::cmdout::print_prefixed_message("DELETE", dottalk::helpdata::MessageId::DeleteBufferFull,
            {{"limit", std::to_string(dottalk::table::TableBuffer::kMaxChanges)}});
        return false;
    }
    if (dottalk::table::is_persistent_enabled(area0)) {
        dottalk::table::ChangeEntry je;
        je.recno = recno;
        je.dirty_flags = dottalk::table::CHANGE_DELETE;
        je.priority = prio;
        (void)dottalk::table::journal_note_change(area0, je);
    }
    if (!dottalk::table::is_dirty(area0)) dottalk::table::set_dirty(area0, true);
    return true;
}

// Single-record DELETE: buffer it when TABLE BUFFER is on, else write through.
static bool delete_current_buffered_or_through(xbase::DbArea& area) {
    const int area0 = cli::slot_of_area(&area);
    if (area0 >= 0 && dottalk::table::is_enabled(area0)) {
        std::string why;
        if (!dottalk::table::may_stage_current(area, area0, &why)) {
            cli::cmdout::print_info("DELETE", why + ".");
            return false;
        }
        dottalk::table::RowChange change(area, area0);
        if (!change.lock(&why)) {
            cli::cmdout::print_line("DELETE: " + why + ".");
            return false;
        }
        return buffer_delete_recno(area0, area.recno64());
    }
    dottalk::fkeys::HoldsPtr holds;
    if (!foreign_keys_allow(area, {area.recno64()}, holds)) return false;
    return delete_current_with_lock(area);
}

static std::uint64_t delete_targets_by_recno(xbase::DbArea& area,
                                       const std::vector<uint64_t>& targets)
{
    std::uint64_t cnt = 0;

    // Buffered mode: stage each delete + journal it; defer to COMMIT/ROLLBACK.
    {
        const int area0 = cli::slot_of_area(&area);
        if (area0 >= 0 && dottalk::table::is_enabled(area0)) {
            std::uint64_t refused = 0;   // every record, or none (AIF-162)
            std::string why;
            if (!dottalk::table::lock_rows_for_change(area, area0, targets, refused, &why)) {
                cli::cmdout::print_line("DELETE: refused -- record " + std::to_string(refused) +
                                        ": " + why + "; nothing was deleted.");
                return 0;
            }
            for (uint64_t rn : targets) {
                if (!area.gotoRec64(rn)) continue;
                if (!dottalk::table::may_stage_current(area, area0, nullptr)) continue;
                if (buffer_delete_recno(area0, rn)) { ++cnt; continue; }
                if (dottalk::table::get_tb(area0).record_count() >=
                    dottalk::table::TableBuffer::kMaxChanges) break;   // full: said once
            }
            for (uint64_t rn : targets) dottalk::table::release_row_if_unchanged(area0, rn);
            return cnt;
        }
    }

    dottalk::fkeys::HoldsPtr holds;
    if (!foreign_keys_allow(area, targets, holds)) return 0;

    // D1: DELETE writes no index keys, so there is no index batch to open.
    for (uint64_t rn : targets) {
        if (!area.gotoRec64(rn)) continue;
        if (!area.readCurrent()) continue;
        if (delete_current_with_lock(area)) ++cnt;
    }
    return cnt;
}

} // namespace

void cmd_DELETE(xbase::DbArea& area, std::istringstream& iss)
{
    const std::string raw_args = iss.str();
    if (is_delete_usage_request(raw_args)) {
        print_delete_usage();
        return;
    }

    if (!area.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::DeleteNoTableOpenText);
        return;
    }

    // A dBASE II table (AIF-212): name the reason instead of counting zero.
    if (area.isReadOnly()) {
        cli::cmdout::print_prefixed_message("DELETE", dottalk::helpdata::MessageId::DeleteReadOnly);
        return;
    }

    CursorRestore restore(area);

    // No-arg (current record)
    std::string tok;
    std::streampos savepos = iss.tellg();
    if (!(iss >> tok)) {
        if (!area.readCurrent()) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::DeleteCountText, {{"count", "0"}});
            return;
        }
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::DeleteCountText,
            {{"count", std::to_string(delete_current_buffered_or_through(area) ? 1 : 0)}});
        return;
    }
    iss.clear();
    iss.seekg(savepos);

    // Mode: FOR ...
    std::string fld, op, val;
    if (parse_for_clause(iss, fld, op, val)) {
        cli::scan::SelectionSpec spec{};
        spec.scan_mode = cli::scan::ScanMode::All;
        spec.use_expr = true;

        std::string expr = fld + " " + op + " " + val;
        spec.expr = normalize_unquoted_rhs_literals(area, expr);

        spec.report_as = "DELETE";
        const auto sel = cli::scan::collect_selected_recnos(area, spec);
        // 2026-12-15 PT (owner ruling): a FOR that could not be evaluated on
        // some row REFUSES, before any row is flagged. Selection is complete
        // here and nothing has been written, so the refusal leaves the table
        // exactly as it was. It used to read those rows as non-matches and
        // print "0 deleted" for a predicate nobody could evaluate.
        if (sel.eval_error_rows > 0) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::DeleteForFailure,
                {{"detail", sel.eval_error}, {"count", std::to_string(sel.eval_error_rows)}});
            return;
        }
        const std::uint64_t cnt = delete_targets_by_recno(area, sel.recnos);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::DeleteCountText,
            {{"count", std::to_string(cnt)}});
        return;
    }

    // Modes: ALL | REST | NEXT n
    std::string mode;
    iss >> mode;
    const auto UM = textio::up(mode);

    if (UM == "ALL") {
        cli::scan::SelectionSpec spec{};
        spec.scan_mode = cli::scan::ScanMode::All;

        spec.report_as = "DELETE";
        const auto sel = cli::scan::collect_selected_recnos(area, spec);
        const std::uint64_t cnt = delete_targets_by_recno(area, sel.recnos);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::DeleteCountText,
            {{"count", std::to_string(cnt)}});
        return;
    }

    if (UM == "REST") {
        cli::scan::SelectionSpec spec{};
        spec.scan_mode = cli::scan::ScanMode::Rest;

        spec.report_as = "DELETE";
        const auto sel = cli::scan::collect_selected_recnos(area, spec);
        const std::uint64_t cnt = delete_targets_by_recno(area, sel.recnos);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::DeleteCountText,
            {{"count", std::to_string(cnt)}});
        return;
    }

    if (UM == "NEXT") {
        int n = 0;
        if (!(iss >> n) || n <= 0) {
            print_delete_usage();
            return;
        }

        cli::scan::SelectionSpec spec{};
        spec.scan_mode = cli::scan::ScanMode::NextN;
        spec.next_n = n;

        spec.report_as = "DELETE";
        const auto sel = cli::scan::collect_selected_recnos(area, spec);
        const std::uint64_t cnt = delete_targets_by_recno(area, sel.recnos);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::DeleteCountText,
            {{"count", std::to_string(cnt)}});
        return;
    }

    print_delete_usage();
}

static bool s_registered = [](){
    dli::registry().add("DELETE", &cmd_DELETE);
    return true;
}();
