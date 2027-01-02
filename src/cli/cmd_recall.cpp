// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_recall.cpp -- RECALL using shared selector
//
// Incremental indexing behavior:
// - Direct-write mode: if a CDX/LMDB backend is active, RECALL rebuilds index
//   entries for all field-backed tags on the current record after the delete
//   flag is cleared successfully.
// - Buffered/table mode: unchanged here; COMMIT remains responsible for rebuild.
//
// Traversal behavior:
// - RECALL snapshots target recnos first, then recalls by recno.
// - This avoids mutating an active index while simultaneously iterating it.
// - RECALL target selection is explicitly deleted-only.
// - Deleted-only traversal must use physical records, because active indexes
//   normally contain only live records and would otherwise hide deleted rows.
// - REST / NEXT preserve physical-scope semantics through the shared selector.

// @dottalk.usage v1
// owner: DOT|RECALL
// command: RECALL
// aliases: UNDELETE
// category: table-mutation
// status: supported
// noargs: recall-current
// effect: undelete-records
// mutates: table-data delete-flags index-entries
// usage-access: RECALL USAGE; UNDELETE USAGE
// summary:
//   Clear deleted flags on the current record or selected deleted records.
//
// usage:
//   RECALL USAGE
//   RECALL
//   RECALL ALL
//   RECALL REST
//   RECALL NEXT <n>
//   RECALL FOR <expr>
//   UNDELETE
//
// examples:
//   RECALL
//   RECALL ALL
//   RECALL REST
//   RECALL NEXT 10
//   RECALL FOR LNAME = "SMITH"
//
// notes:
//   RECALL FOR refuses, before any row changes, when the FOR could not be
//   evaluated on some row (2026-12-15 PT; same check as COUNT). Spec WRITE_FOR_REFUSE.
//   RECALL USAGE prints usage before open-table checks.
//   RECALL with no arguments recalls the current record.
//   RECALL target selection is deleted-only.
//   RECALL rebuilds index entries for recalled records best-effort.
//   UNDELETE is the registered compatibility alias of RECALL.
//
// risk:
//   requires_open_table: yes except usage
//   mutates_table_data: yes
//   clears_deleted_flags: yes
//   mutates_index_entries: best-effort
//
// related:
//   ERASE
//   PACK
//   ZAP
//

#include <fstream>
#include <sstream>
#include <cstdint>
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
        } catch (...) {}
    }
};

static void mark_all_fields_stale_best_effort(xbase::DbArea& A, int area0) {
    if (area0 < 0) return;
    try {
        const int n = A.fieldCount();
        for (int field1 = 1; field1 <= n; ++field1) {
            dottalk::table::mark_stale_field(area0, field1);
        }
    } catch (...) {}
}

// --- FOR parser (same shape as DELETE)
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

// AIF-178 F-1. RECALL used to clear the flag here with its OWN std::fstream on
// the DBF path: offset computed from the classic 32-bit HeaderRec (data_start,
// cpr, num_of_recs), write one byte, flush. That bypassed DbArea::writeCurrent,
// the engine's record choke point -- the only write site the WAL snapshot
// design (docs/maintenance/X64BASE_WAL_SNAPSHOT_READS_SCOPING_V1.md) can hook --
// and read 16/32-bit geometry where an x64 table's authority is the 64-byte
// extension. Measured in docs/maintenance/X64BASE_WAL_S0_M3_M4_MEASUREMENTS_V1.md.
//
// It now goes through DbArea::recallCurrent(), the mirror of deleteCurrent().
// NOT CHANGED, stated so it is not assumed: RECALL is still UNBUFFERED. Under
// TABLE ON it writes at once, exactly as before; making it a buffered change
// is a semantics decision, not part of this fix.
static bool dbf_clear_delete_flag(xbase::DbArea& area)
{
    return area.recallCurrent();
}

static bool reindex_recalled_record_best_effort(xbase::DbArea& area, std::uint64_t rn)
{
#if DOTTALK_HAS_XINDEX
    try {
        auto& im = xindex::ensure_manager(area);
        if (!im.hasBackend()) return true; // no active index to maintain

        // Use the same multi-tag snapshot/apply path as APPEND. Despite the
        // historical name, capture_delete_snapshot_for_current_record() is the
        // current canonical helper for capturing the record's field-backed tag
        // keys across the active container. For RECALL, the delete flag has
        // already been cleared and readCurrent() has refreshed the row, so the
        // captured keys are the live keys that must be inserted back into the
        // index view.
        auto snap = im.capture_delete_snapshot_for_current_record();
        if (snap.empty()) return false;

        // Ruling D1 (2026-12-17 PT): a deleted record keeps its keys, so they
        // are normally still there. Erase-then-insert makes the re-insert
        // idempotent on every backend, and repairs an index built before D1
        // (which left deleted records out).
        (void)im.apply_delete_snapshot(snap, static_cast<xindex::RecNo>(rn));
        return im.apply_insert_snapshot(
            snap,
            static_cast<xindex::RecNo>(rn));
    } catch (...) {
        return false;
    }
#else
    (void)area;
    (void)rn;
    return true;
#endif
}

static void warn_recall_index_may_require_rebuild(const xbase::DbArea& area)
{
#if DOTTALK_HAS_XINDEX
    try {
        const auto* im = xindex::manager_if_attached(area);
        if (im && im->hasBackend()) {
            cli::cmdout::print_prefixed_message(
                "RECALL", dottalk::helpdata::MessageId::RecallIndexStaleWarningText);
        }
    } catch (...) {
    }
#else
    (void)area;
#endif
}

// AIF-184 FK2: a recalled row's references must still name live rows. All the
// rows are asked at once, before the first flag is cleared.
static bool foreign_keys_allow(xbase::DbArea& area, const std::vector<std::uint64_t>& recnos,
                               dottalk::fkeys::HoldsPtr& holds)
{
    std::string why;
    // Beside an interrupted COMMIT no row can be locked; say so, once.
    if (xbase::locks::interrupted_commit_waits(area, &why)) {
        cli::cmdout::print_line("RECALL: refused -- " + why + ".");
        return false;
    }
    if (dottalk::fkeys::check_recall(area, recnos, holds, why) == dottalk::fkeys::Verdict::Ok) return true;
    cli::cmdout::print_line("RECALL: refused -- " + why + ".");
    return false;
}

static bool recall_current_with_lock(xbase::DbArea& area)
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
        (void)area.readCurrent();

        if (!area.isDeleted()) {
            // Already live: RECALL is a no-op and should not be counted as
            // a recalled record or cause index reinsertion.
            ok = false;
        } else {
            ok = dbf_clear_delete_flag(area);
            if (ok) (void)area.readCurrent();

            if (ok) {
                const bool index_ok = reindex_recalled_record_best_effort(area, rn);
                if (!index_ok) {
                    warn_recall_index_may_require_rebuild(area);
                }
            }
        }
    } catch (...) {
        ok = false;
    }

    rec_lock.release();

    if (ok) {
        const int area0 = cli::slot_of_area(&area);
        mark_all_fields_stale_best_effort(area, area0);
        dottalk::table::note_row_written(area, area0);
    }

    return ok;
}

static std::uint64_t recall_targets(xbase::DbArea& area,
                              const std::vector<uint64_t>& recnos)
{
    std::uint64_t cnt = 0;
    dottalk::fkeys::HoldsPtr holds;
    if (!foreign_keys_allow(area, recnos, holds)) return 0;

#if DOTTALK_HAS_XINDEX
    // Batch the per-row index re-inserts into one LMDB transaction (chunked)
    // instead of one commit+fsync per recalled row. DBF flag clears stay per-row;
    // only the index writes batch. On error, abort and warn the index needs a
    // rebuild (the DBF recalls still stand).
    constexpr std::size_t kBulkChunk = 10000;
    xindex::IndexManager* im = nullptr;
    bool bulk = false;
    try {
        im = &xindex::ensure_manager(area);
        std::string berr;
        bulk = im->beginBulkWrite(&berr);
    } catch (...) { im = nullptr; bulk = false; }
    std::size_t since_commit = 0;

    try {
        for (uint64_t rn : recnos) {
            if (!area.gotoRec64(rn)) continue;
            if (!area.readCurrent()) continue;
            if (recall_current_with_lock(area)) {
                ++cnt;
                if (bulk && ++since_commit >= kBulkChunk) {
                    std::string ce;
                    if (!im->commitBulkWrite(&ce) || !im->beginBulkWrite(&ce)) {
                        bulk = false; // degrade to per-row writes (still correct)
                        warn_recall_index_may_require_rebuild(area);
                    }
                    since_commit = 0;
                }
            }
        }
    } catch (...) {
        if (bulk && im) {
            im->abortBulkWrite();
            warn_recall_index_may_require_rebuild(area);
        }
        throw;
    }

    if (bulk && im) {
        std::string ce;
        if (!im->commitBulkWrite(&ce)) {
            warn_recall_index_may_require_rebuild(area);
        }
    }
    return cnt;
#else
    for (uint64_t rn : recnos) {
        if (!area.gotoRec64(rn)) continue;
        if (!area.readCurrent()) continue;
        if (recall_current_with_lock(area)) ++cnt;
    }
    return cnt;
#endif
}

} // namespace

static void print_recall_usage_contract()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::RecallUsageText);
}
void cmd_RECALL(xbase::DbArea& area, std::istringstream& iss)
{
    // RECALL_USAGE_CONTRACT_BRANCH
    {
        const std::streampos usage_pos = iss.tellg();
        std::string usage_tok;
        if (iss >> usage_tok) {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }

            const std::string u = textio::up(usage_tok);
            if (u == "USAGE" || u == "HELP" || u == "?") {
                print_recall_usage_contract();
                return;
            }
        } else {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }
        }
    }

    if (!area.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::RecallNoTableOpenText);
        return;
    }

    // A dBASE II table (AIF-212): name the reason instead of counting zero.
    if (area.isReadOnly()) {
        cli::cmdout::print_prefixed_message("RECALL", dottalk::helpdata::MessageId::DeleteReadOnly);
        return;
    }

    CursorRestore restore(area);

    // no args = current
    std::string tok;
    std::streampos save = iss.tellg();
    if (!(iss >> tok)) {
        if (!area.readCurrent()) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::RecallCountText, {{"count", "0"}});
            return;
        }
        dottalk::fkeys::HoldsPtr holds;
        const bool done = foreign_keys_allow(area, {area.recno64()}, holds) && recall_current_with_lock(area);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::RecallCountText,
            {{"count", std::to_string(done ? 1 : 0)}});
        return;
    }
    iss.clear();
    iss.seekg(save);

    // FOR
    std::string fld, op, val;
    if (parse_for_clause(iss, fld, op, val)) {
        cli::scan::SelectionSpec spec{};
        spec.scan_mode = cli::scan::ScanMode::All;
        spec.deleted_mode = cli::scan::DeletedMode::OnlyDeleted;
        spec.ordered_snapshot = false;
        spec.use_expr = true;

        std::string expr = fld + " " + op + " " + val;
        spec.expr = normalize_unquoted_rhs_literals(area, expr);

        spec.report_as = "RECALL";
        const auto sel = cli::scan::collect_selected_recnos(area, spec);
        // 2026-12-15 PT (owner ruling): refuse before any row is recalled when
        // the FOR could not be evaluated on some row (see DELETE FOR).
        if (sel.eval_error_rows > 0) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::RecallForFailure,
                {{"detail", sel.eval_error}, {"count", std::to_string(sel.eval_error_rows)}});
            return;
        }
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::RecallCountText,
            {{"count", std::to_string(recall_targets(area, sel.recnos))}});
        return;
    }

    // modes
    std::string mode;
    iss >> mode;
    const auto UM = textio::up(mode);

    if (UM == "ALL") {
        cli::scan::SelectionSpec spec{};
        spec.scan_mode = cli::scan::ScanMode::All;
        spec.deleted_mode = cli::scan::DeletedMode::OnlyDeleted;
        spec.ordered_snapshot = false;

        spec.report_as = "RECALL";
        const auto sel = cli::scan::collect_selected_recnos(area, spec);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::RecallCountText,
            {{"count", std::to_string(recall_targets(area, sel.recnos))}});
        return;
    }

    if (UM == "REST") {
        cli::scan::SelectionSpec spec{};
        spec.scan_mode = cli::scan::ScanMode::Rest;
        spec.deleted_mode = cli::scan::DeletedMode::OnlyDeleted;
        spec.ordered_snapshot = false;

        spec.report_as = "RECALL";
        const auto sel = cli::scan::collect_selected_recnos(area, spec);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::RecallCountText,
            {{"count", std::to_string(recall_targets(area, sel.recnos))}});
        return;
    }

    if (UM == "NEXT") {
        int n = 0;
        if (!(iss >> n) || n <= 0) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::RecallNextUsageText);
            return;
        }

        cli::scan::SelectionSpec spec{};
        spec.scan_mode = cli::scan::ScanMode::NextN;
        spec.next_n = n;
        spec.deleted_mode = cli::scan::DeletedMode::OnlyDeleted;
        spec.ordered_snapshot = false;

        spec.report_as = "RECALL";
        const auto sel = cli::scan::collect_selected_recnos(area, spec);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::RecallCountText,
            {{"count", std::to_string(recall_targets(area, sel.recnos))}});
        return;
    }

    print_recall_usage_contract();
}

static bool s_registered = [](){
    dli::registry().add("RECALL", &cmd_RECALL);
    return true;
}();
