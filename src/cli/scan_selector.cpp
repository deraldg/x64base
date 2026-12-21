// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: scope/FOR/WHILE scan selection; refuses a FOR predicate it cannot evaluate
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/scan_selector.hpp"

#include "xbase.hpp"
#include "filters/filter_registry.hpp"
#include "cli/order_state.hpp"
#include "cli/order_iterator.hpp"
#include "cli/expr/value_eval.hpp"
#include "cli/bulk_source.hpp"
#include "cli/expr/bound_predicate.hpp"   // cli::bulk::RowSource: block reads (columnar lane C0a)
#include "cli/xcol_store.hpp"            // columnar C2a: zone map of a fresh column copy
#include "cli/command_output.hpp"
#include "cli/settings.hpp"            // SET OPTIMIZE REPORT (DQ-0212)
#include "expr/date/date_utils.hpp"   // ClockPin (C0e)

#include <algorithm>
#include <exception>
#include <cctype>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace cli::scan {

namespace {

// --------------------------------------------------
// local string helpers
// --------------------------------------------------
static inline void ltrim_inplace(std::string& s){
    size_t i = 0;
    while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
    if (i) s.erase(0, i);
}

static inline void rtrim_inplace(std::string& s){
    while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
}

static inline std::string trim_copy(std::string s){
    rtrim_inplace(s);
    ltrim_inplace(s);
    return s;
}

// Conservative inline comment stripper
static inline std::string strip_inline_comments(std::string s){
    const auto pos_dblamp = s.find("&&");
    const auto pos_slash  = s.find(" //");

    size_t cut = std::string::npos;
    if (pos_dblamp != std::string::npos) cut = pos_dblamp;
    if (pos_slash  != std::string::npos) cut = (cut == std::string::npos ? pos_slash : std::min(cut, pos_slash));

    if (cut != std::string::npos) s.erase(cut);
    return trim_copy(s);
}

static std::string normalize_expr(std::string expr)
{
    expr = trim_copy(std::move(expr));
    expr = strip_inline_comments(std::move(expr));
    expr = trim_copy(std::move(expr));
    return expr;
}

// --------------------------------------------------
// shared row visibility (filter + deleted policy)
// --------------------------------------------------
static bool row_visible(xbase::DbArea& area,
                        DeletedMode dmode)
{
    // AIF-123. DeletedMode::UseDefault was a socket with nothing behind it: the
    // enum named a default, the switch fell through to `return true`, and no
    // default existed anywhere to fall back TO. It does now -- SET DELETED,
    // applied inside the gate. OnlyDeleted / OnlyAlive are explicit clauses and
    // beat the session default, so they tell the gate to stay out rather than
    // being filtered away before they can be read.
    const auto policy = (dmode == DeletedMode::UseDefault)
                            ? filter::DeletedPolicy::SessionDefault
                            : filter::DeletedPolicy::CallerHandles;

    if (!filter::visible(&area, nullptr, policy))
        return false;

    if (dmode == DeletedMode::OnlyDeleted)
        return area.isDeleted();

    if (dmode == DeletedMode::OnlyAlive)
        return !area.isDeleted();

    return true;
}

// --------------------------------------------------
// collect base recnos (ordered or physical)
// --------------------------------------------------
static std::vector<uint64_t> collect_base_recnos(xbase::DbArea& area,
                                                 bool ordered)
{
    std::vector<uint64_t> recnos;

    if (ordered && orderstate::hasOrder(area)) {
        cli::OrderIterSpec spec{};
        std::string err;

        if (cli::order_collect_recnos_asc(area, recnos, &spec, &err))
            return recnos;
    }

    const int total = area.recCount();
    for (int i = 1; i <= total; ++i)
        recnos.push_back((uint64_t)i);

    return recnos;
}

// --------------------------------------------------
// apply scan mode
// --------------------------------------------------
static std::vector<uint64_t> apply_scope(xbase::DbArea& area,
                                         const std::vector<uint64_t>& base,
                                         const SelectionSpec& spec)
{
    std::vector<uint64_t> out;

    if (spec.scan_mode == ScanMode::All)
        return base;

    if (spec.scan_mode == ScanMode::Current) {
        const int rn = area.recno();
        if (rn >= 1) out.push_back((uint64_t)rn);
        return out;
    }

    // REST / NEXT n start AT THE CURRENT RECORD'S POSITION IN THE WALK ORDER
    // (DQ-0220, 2026-12-21 PT). Under an index order `base` is in key order, so
    // "from here on" means the rows after this one in that order, not the rows
    // with a higher record number: REST from B in order A,B,C,D (B = rec 4)
    // used to take only the rows numbered 4 and up. In physical order the two
    // readings are the same. The current record may be outside the order (a
    // row an order vector leaves out, such as a deleted one); then the old
    // record-number reading is kept, so nothing that worked before changes.
    // At EOF (recno past the last row) neither reading selects anything.
    if (spec.scan_mode == ScanMode::Rest || spec.scan_mode == ScanMode::NextN) {
        const int start = area.recno();
        auto from = std::find(base.begin(), base.end(), (uint64_t)(start < 0 ? 0 : start));
        const bool by_position = start >= 1 && from != base.end();
        const std::size_t limit = spec.scan_mode == ScanMode::NextN
            ? (spec.next_n > 0 ? (std::size_t)spec.next_n : 0)
            : base.size();
        if (by_position) {
            for (auto it = from; it != base.end() && out.size() < limit; ++it)
                out.push_back(*it);
            return out;
        }
        for (uint64_t rn : base) {
            if ((int)rn < start) continue;
            if (out.size() >= limit) break;
            out.push_back(rn);
        }
        return out;
    }

    return base;
}

// Unknown-name fix C (2026-12-12): LOCATE and CONTINUE test one row per call,
// so the name check runs once per distinct predicate and area, not per row.
void refuse_unknown_name_once(xbase::DbArea& area, const std::string& expr_norm) {
    thread_local const xbase::DbArea* checked_area = nullptr;
    thread_local std::string checked_text;
    if (checked_area == &area && checked_text == expr_norm) return;
    if (const auto unknown = dottalk::expr::unknown_name_in_predicate(area, expr_norm)) {
        checked_area = nullptr;
        checked_text.clear();
        throw std::runtime_error("unknown field '" + *unknown + "'");
    }
    checked_area = &area;
    checked_text = expr_norm;
}

// The one compiled-predicate test (collect_selected_recnos and RowMatcher).
// A row whose predicate cannot be evaluated is not a non-match: it is counted
// in `error_rows`, and the first message is kept in `error`.
static bool eval_compiled_counting(dottalk::expr::CompiledPredicate& cp,
                                   xbase::DbArea& area,
                                   std::uint64_t& error_rows,
                                   std::string& error)
{
    bool evaluated = false;
    bool result = false;
    std::string err;
    try {
        evaluated = dottalk::expr::eval_bool_compiled(cp, area, result, &err);
    } catch (const std::exception& e) {
        evaluated = false;
        err = e.what();
    } catch (...) {
        evaluated = false;
    }
    if (!evaluated) {
        if (error_rows++ == 0) {
            error = err.empty() ? "the predicate could not be evaluated" : err;
        }
        return false;
    }
    return result;
}

} // namespace

RowMatcher::RowMatcher(xbase::DbArea& area, const std::string& expr)
{
    const std::string expr_norm = normalize_expr(expr);
    if (expr_norm.empty()) return;
    // Full-decode view: the callers read rows with gotoRec / readCurrent.
    compiled_ = dottalk::expr::compile_bool_predicate(area, expr_norm, /*allow_raw=*/false);
    if (compiled_) {
        if (const auto unknown = dottalk::expr::compiled_predicate_unknown_name(*compiled_)) {
            throw std::runtime_error("unknown field '" + *unknown + "'");
        }
    }
}

bool RowMatcher::test(xbase::DbArea& area)
{
    if (!compiled_) return true;
    return eval_compiled_counting(*compiled_, area, eval_error_rows_, eval_error_);
}

std::string RowMatcher::plan_text() const
{
    if (!compiled_) return std::string();
    const std::string why = dottalk::expr::compiled_predicate_per_row_reason(*compiled_);
    return why.empty() ? std::string("condition compiled once")
                       : "condition checked per row (" + why + ")";
}

void report_plan_line(const std::string& cmd, const std::string& walk,
                      const std::string& condition)
{
    if (!cli::Settings::optimizeReportOn()) return;
    cli::cmdout::print_line("OPTIMIZE: " + cmd + " -- no index narrowing (index sets are held, DQ-0213); " + walk +
                            (condition.empty() ? std::string() : "; " + condition));
}

PlanLineAtExit::PlanLineAtExit(std::string cmd, std::string walk, std::function<std::string()> condition)
    : armed_(cli::Settings::optimizeReportOn()), cmd_(std::move(cmd)), walk_(std::move(walk)),
      condition_(std::move(condition))
{
}

PlanLineAtExit::~PlanLineAtExit()
{
    if (!armed_ || std::uncaught_exceptions() > 0) return;
    try {
        report_plan_line(cmd_, walk_, condition_ ? condition_() : std::string());
    } catch (...) {
    }
}

bool match_current(xbase::DbArea& area,
                   const SelectionSpec& spec)
{
    if (!area.readCurrent()) return false;

    if (!row_visible(area, spec.deleted_mode))
        return false;

    if (spec.use_expr && !spec.expr.empty()) {
        const std::string expr_norm = normalize_expr(spec.expr);
        if (!expr_norm.empty()) {
            refuse_unknown_name_once(area, expr_norm);
            bool ok = false;
            try {
                bool result = false;
                std::string err;
                ok = dottalk::expr::eval_bool(area, expr_norm, result, &err) && result;
            } catch (...) {
                ok = false;
            }
            if (!ok) return false;
        }
    }

    return true;
}

// --------------------------------------------------
// main selector
// --------------------------------------------------
SelectionResult collect_selected_recnos(xbase::DbArea& area,
                                        const SelectionSpec& spec)
{
    // C0e: one clock read for the whole scan (DATE()/TIME()/NOW()/SECONDS()
    // see the same instant on every row; DOTTALK_CLOCK_SNAPSHOT=0 off).
    dottalk::date::ClockPin clock_pin;
    SelectionResult res;

    // Explicit DELETED scans must inspect the physical table.
    // Active indexes/order vectors normally contain only live records, so using
    // the ordered snapshot for DeletedMode::OnlyDeleted makes deleted records
    // invisible to COUNT DELETED and other selector-backed commands.
    const bool use_ordered_snapshot =
        spec.ordered_snapshot && (spec.deleted_mode != DeletedMode::OnlyDeleted);

    auto base = collect_base_recnos(area, use_ordered_snapshot);
    auto scoped = apply_scope(area, base, spec);

    // Scan-evaluator lane M1: compile the FOR/WHERE predicate ONCE for the whole
    // scan instead of re-parsing/re-compiling it per row (the dominant scan
    // cost). compile_bool_predicate falls back to per-row eval_bool for anything
    // not safely hoistable, so this selection is identical to the previous
    // per-row match_current() path -- which is retained for LOCATE/CONTINUE.
    std::shared_ptr<dottalk::expr::CompiledPredicate> compiled;
    const bool have_expr = spec.use_expr && !spec.expr.empty();
    if (have_expr) {
        const std::string expr_norm = normalize_expr(spec.expr);
        if (!expr_norm.empty()) {
            // M2 selective decode: allow the readCurrentRaw() fast path only
            // when no persistent SET FILTER is active -- a filter evaluates its
            // own predicate against the fully decoded record, which the raw path
            // does not populate.
            const bool allow_raw = !filter::has_active_filter(&area);
            compiled = dottalk::expr::compile_bool_predicate(area, expr_norm, allow_raw);
            // Unknown-name fix C (2026-12-12): refuse before any row is read.
            // An unknown name used to make every row's predicate fail, which
            // this loop reads as "no match", so COUNT FOR NOSUCH > 0 printed 0
            // (and NOSUCH + 1 > 0 read NOSUCH as 0 and matched every row).
            if (compiled) {
                if (const auto unknown = dottalk::expr::compiled_predicate_unknown_name(*compiled)) {
                    throw std::runtime_error("unknown field '" + *unknown + "'");
                }
            }
        }
    }

    // When the predicate was bound to the selective-decode view, advance rows
    // with readCurrentRaw() (decode only the fields the predicate reads);
    // otherwise fall back to the full per-row decode.
    const bool use_raw =
        compiled && dottalk::expr::compiled_predicate_uses_raw(*compiled);

    // Columnar lane C0b (2026-12-18 PT): bind simple comparison leaves once
    // (field index + type resolved up front). A row the bound form decides
    // takes that answer; any other row (Defer) runs the compiled evaluator
    // below, unchanged. Raw view only; DOTTALK_BOUND_EVAL=0 turns it off.
    std::shared_ptr<dottalk::expr::BoundPredicate> bound;
    if (use_raw) bound = dottalk::expr::bind_predicate(*compiled, area);

    // Plan report (DQ-0212, ruling R-e): one after-run line under SET
    // OPTIMIZE REPORT ON, in plain words. Reads only what the walk decided;
    // it never changes which rows are chosen.
    const bool report = !spec.report_as.empty() && cli::Settings::optimizeReportOn();
    auto plan_line = [&](const std::string& walk) {
        if (!report) return;
        std::string line = spec.report_as + (have_expr ? " FOR" : "") +
                           " -- no index narrowing (index sets are held, DQ-0213); " + walk;
        if (compiled) {
            const std::string why = dottalk::expr::compiled_predicate_per_row_reason(*compiled);
            if (why.empty()) {
                line += "; condition compiled once";
                if (bound) {
                    const int k = dottalk::expr::bound_leaf_count(*bound);
                    line += ", " + std::to_string(k) + " comparison" + (k == 1 ? "" : "s") + " bound";
                }
            } else {
                line += "; condition checked per row (" + why + ")";
            }
        }
        line += "; " + std::to_string(res.recnos.size()) + " row" +
                (res.recnos.size() == 1 ? "" : "s") + " selected";
        cli::cmdout::print_line("OPTIMIZE: " + line);
    };

    // One row's test, shared by both walks below: visibility, then the
    // compiled predicate. False = not selected (an evaluation failure is
    // counted, not treated as a non-match).
    auto row_selected = [&](void) -> bool {
        if (!row_visible(area, spec.deleted_mode)) return false;
        if (!compiled) return true;
        if (bound) {
            const auto v = dottalk::expr::eval_bound(*bound, area);
            if (v != dottalk::expr::BoundVerdict::Defer)
                return v == dottalk::expr::BoundVerdict::True;
        }
        // Not a non-match when it fails: counted separately so COUNT can
        // refuse instead of printing a confident 0 (eval_error_rows).
        return eval_compiled_counting(*compiled, area, res.eval_error_rows, res.eval_error);
    };

    // Columnar lane C0a (CS-b, 2026-12-18 PT): a whole-table FOR scan in
    // physical order reads the table in blocks through the bulk layer's one
    // reader (cli::bulk::RowSource, 4 MiB), the way a plain COUNT already
    // does, instead of one seek and one read per row. Only when the predicate
    // runs on the selective-decode view (use_raw: no SET FILTER) -- RowSource
    // leaves the record buffer fresh and _fd stale, which is exactly the raw
    // contract. Index order, scopes other than ALL, and full-decode
    // predicates keep the per-row walk. DOTTALK_BULK=0 forces the per-row
    // walk, so one build can measure both.
    const bool physical_order =
        !use_ordered_snapshot || !orderstate::hasOrder(area);
    // DQ-0207: with no predicate at all, the same block walk serves a caller
    // that opted in (no SET FILTER: visibility is then only the delete flag,
    // which the record buffer carries).
    const bool bare_block_ok = spec.block_walk_without_expr && !compiled &&
                               !filter::has_active_filter(&area);
    const bool block_walk =
        (use_raw || bare_block_ok) && physical_order && spec.scan_mode == ScanMode::All;

    if (block_walk) {
        cli::bulk::RowSource rows(area);
        rows.skip_unreadable(true);   // the per-row walk skipped unreadable rows too

        // Columnar C2a (2026-12-19 PT): with a FRESH column copy beside the
        // table, a block whose min/max make the bound predicate false for
        // every row is passed over unread (zone map / min-max index). Every
        // row of every other block is read and decided exactly as before.
        // DOTTALK_XCOL_SKIP=0 turns it off; DOTTALK_XCOL_TRACE=1 reports it.
        cli::xcol::ZoneMap zm;
        std::string zwhy;
        const bool zones = bound && cli::xcol::skip_enabled() && cli::xcol::load_zone_map(area, zm, &zwhy);
        std::uint32_t zb = 0, skipped = 0;
        std::uint64_t next_block_first = zones && zm.blocks ? zm.first[0] : 0;
        auto at_block_start = [&](std::uint64_t rn) {
            // Called with the record about to be read; decides each block once.
            while (zones && zb < zm.blocks && rn == next_block_first) {
                const std::uint32_t b = zb;
                const auto v = dottalk::expr::zone_verdict(*bound, [&](int f1, double& mn, double& mx) {
                    const cli::xcol::ZoneRange* z = zm.cell(b, f1);
                    if (!z || !z->usable) return false;
                    mn = z->mn; mx = z->mx;
                    return true;
                });
                ++zb;
                next_block_first = zb < zm.blocks ? zm.first[zb] : 0;
                if (v != dottalk::expr::BoundVerdict::False) return rn;
                ++skipped;
                rn = zm.first[b] + zm.rows[b];
            }
            return rn;
        };
        std::uint64_t want = 1;
        for (;;) {
            const std::uint64_t to = at_block_start(want);
            if (to != want) rows.skip_to(to);
            if (!rows.next()) break;
            if (row_selected()) {
                res.recnos.push_back(rows.recno());
                if (spec.on_selected) spec.on_selected(area, true);
            }
            want = rows.recno() + 1;
        }
        if (cli::xcol::report_line(zones)) {
            cli::cmdout::print_line(
                zones ? "XCOL: skipped " + std::to_string(skipped) + " of " + std::to_string(zm.blocks) + " blocks" +
                            (zm.dirty_blocks > 0 || zm.new_rows() > 0   // C3b
                                 ? " (" + std::to_string(zm.dirty_blocks) + " changed since the copy, " +
                                       std::to_string(zm.new_rows()) + " new row(s))"
                                 : std::string()) +
                            (zm.blocks > 0 && static_cast<std::uint64_t>(zm.dirty_blocks) * 4 > zm.blocks
                                 ? "; MERGECOL suggested" : std::string())   // ruling C3-f
                      : "XCOL: no skipping (" + (!bound ? std::string("no bound predicate")
                                                 : !cli::xcol::skip_enabled() ? std::string("skipping is off")
                                                 : zwhy) + ")");
        }
        plan_line(std::string("block walk, ") +
                    (zones ? "skipped " + std::to_string(skipped) + " of " + std::to_string(zm.blocks) + " blocks"
                           : "no block skipping (" + (!bound ? std::string("no bound comparison")
                                                     : !cli::xcol::skip_enabled() ? std::string("skipping is off")
                                                     : zwhy) + ")"));
        // RowSource::finish() (run by the destructor) leaves the area fully
        // decoded on the last row visited, as the per-row walk does below.
        return res;
    }

    if (cli::xcol::report_line(false)) {
        // C2a: only the whole-table block walk can skip (no SET FILTER, no
        // order, scope ALL, a predicate the selective decode can run).
        cli::cmdout::print_line("XCOL: no skipping (row-at-a-time scan)");
    }

    for (uint64_t rn : scoped) {
        // C0a: position and read ONCE. gotoRec() already does a full read +
        // decode, so the old loop read every row twice (and fully decoded it
        // even on the selective-decode path).
        if (use_raw) {
            if (!area.gotoRec64Raw(rn)) continue;
        } else {
            if (!area.gotoRec64(rn)) continue;
        }
        if (row_selected()) {
            res.recnos.push_back(rn);
            if (spec.on_selected) spec.on_selected(area, use_raw);
        }
    }

    // The raw fast path leaves the area's decoded-field cache (_fd) stale at the
    // final scanned position. Restore the full-decode invariant so any caller
    // that reads the current record right after selection sees consistent state
    // (matches the previous per-row readCurrent() behavior). One record, cheap.
    if (use_raw) {
        (void)area.readCurrent();
    }

    if (report) {
        std::string why;
        if (spec.scan_mode != ScanMode::All)            why = "the scope is not ALL";
        else if (!physical_order)                       why = "an index order is active";
        else if (filter::has_active_filter(&area))      why = "SET FILTER is on";
        else if (compiled)                              why = "the condition needs the whole record";
        else                                            why = "no condition";
        plan_line("row-at-a-time (" + why + ")");
    }

    return res;
}

} // namespace cli::scan
