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
#include "cli/expr/exact_decimal.hpp"
#include "cli/expr/value_eval.hpp"
#include "cli/bulk_source.hpp"
#include "cli/expr/bound_predicate.hpp"   // cli::bulk::RowSource: block reads (columnar lane C0a)
#include "cli/xcol_store.hpp"            // columnar C2a: zone map of a fresh column copy
#include "cli/command_output.hpp"
#include "cli/settings.hpp"            // SET OPTIMIZE REPORT (DQ-0212), SET OPTIMIZE (4a)
#include "cli/index_assist.hpp"        // step 4a: the shared index probe
#include "cli/table_state.hpp"         // step 4a: a table buffer with changes declines
#include "workarea_util.hpp"           // cli::slot_of_area
#if DOTTALK_HAS_XINDEX
#include "xindex/index_manager.hpp"
#endif
#include "expr/date/date_utils.hpp"   // ClockPin (C0e)

#include <algorithm>
#include <exception>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iterator>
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
// the rows in scope
// --------------------------------------------------
// Record order is the range first..last and is never listed: a list of every
// row number costs 8 bytes a row before the first row is read. Only an index
// order needs its rows listed.
struct ScopedRows {
    bool listed = false;
    std::vector<uint64_t> rows;        // listed: in walk order
    uint64_t first = 1, last = 0;      // not listed: first..last, empty when first > last

    uint64_t size() const { return listed ? rows.size() : (last >= first ? last - first + 1 : 0); }
    uint64_t at(uint64_t i) const { return listed ? rows[static_cast<std::size_t>(i)] : first + i; }
};

static ScopedRows rows_in_scope(xbase::DbArea& area, bool ordered, const SelectionSpec& spec)
{
    ScopedRows out;
    const uint64_t start = area.recno64();
    const uint64_t total = area.recCount64();

    if (spec.scan_mode == ScanMode::Current) {
        if (start >= 1) { out.first = start; out.last = start; }
        return out;
    }

    // REST / NEXT n start AT THE CURRENT RECORD'S POSITION IN THE WALK ORDER
    // (DQ-0220, 2026-12-21 PT). Under an index order the rows are in key order,
    // so "from here on" means the rows after this one in that order, not the
    // rows with a higher record number: REST from B in order A,B,C,D (B = rec 4)
    // used to take only the rows numbered 4 and up. In physical order the two
    // readings are the same. The current record may be outside the order (a
    // row an order vector leaves out, such as a deleted one); then the old
    // record-number reading is kept, so nothing that worked before changes.
    // At EOF (recno past the last row) neither reading selects anything.
    const bool from_here = spec.scan_mode == ScanMode::Rest || spec.scan_mode == ScanMode::NextN;
    const uint64_t limit = spec.scan_mode == ScanMode::NextN
        ? (spec.next_n > 0 ? static_cast<uint64_t>(spec.next_n) : 0)
        : UINT64_MAX;

    std::vector<uint64_t> base;
    if (ordered && !orderstate::isNaturalOrder(area)) {
        cli::OrderIterSpec ospec{};
        std::string err;
        out.listed = cli::order_collect_recnos_asc(area, base, &ospec, &err);
    }

    if (!out.listed) {
        out.first = from_here ? std::max<uint64_t>(start, 1) : 1;
        out.last = total;
        if (out.size() > limit) out.last = out.first + limit - 1;   // limit 0: first..first-1, empty
        return out;
    }

    if (!from_here) {
        out.rows = std::move(base);
        return out;
    }
    const auto from = std::find(base.begin(), base.end(), start);
    if (start >= 1 && from != base.end()) {
        for (auto it = from; it != base.end() && out.rows.size() < limit; ++it)
            out.rows.push_back(*it);
        return out;
    }
    for (uint64_t rn : base) {
        if (rn < start) continue;
        if (out.rows.size() >= limit) break;
        out.rows.push_back(rn);
    }
    return out;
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
                      const std::string& condition, const std::string& narrow)
{
    if (!cli::Settings::optimizeReportOn()) return;
    cli::cmdout::print_line("OPTIMIZE: " + cmd + " -- " + narrow + "; " + walk +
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
        report_plan_line(cmd_, walk_, condition_ ? condition_() : std::string(), narrow_);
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
            bool refused = false;
            std::string err;
            try {
                bool result = false;
                ok = dottalk::expr::eval_bool(area, expr_norm, result, &err, &refused) && result;
            } catch (...) {
                ok = false;
            }
            if (refused) throw dottalk::expr::ArithmeticRefusal(err);
            if (!ok) return false;
        }
    }

    return true;
}

// --------------------------------------------------
// index narrowing (step 4a, DQ-0213)
// --------------------------------------------------
// Index-assisted selection, the Rushmore technique of the Fox Software
// development team and Dr. David Fulton (FoxPro 2.0, later Microsoft's Visual
// FoxPro): before the walk, ask a tag for the record numbers the condition
// can only take, read only those, and re-check the WHOLE condition (and
// SET FILTER / SET DELETED) on each one. The tags may only narrow; they never
// decide a row. The rules are SQLSEL's WHERE seek rules (plan_where_seek_terms)
// for the same reasons, through the same probe (cli/index_assist):
//   * SET OPTIMIZE ON, scope ALL, physical order (no active index order).
//   * Deleted rows visible (SET DELETED OFF or a DELETED clause) only on an
//     index stamped DELETED_ROWS_KEYED (step 4c). An unstamped one may be from
//     before ruling D1 (2026-12-17) and lack the keys of deleted rows.
//   * SET INDEXTXN ON, a self-maintaining CDX (LMDB), and no uncommitted
//     table-buffer change on the area (the tag cannot see staged rows).
//   * Only top-level AND comparisons of an N/F field with a number or a D
//     field with a date (dottalk::expr::and_index_terms), on a tag named after
//     the field. N: no 0 (a blank cell reads 0 but is not filed under the 0
//     key), no negative (unmeasured), no range that holds 0. D: an equality or
//     a range with a lower bound above 0, so blank dates are never at stake.
//   * A range term whose candidates pass max(1000, a quarter of the table)
//     is dropped (reading that many rows by number costs more than the walk).
// Several terms intersect. `why` says, in plain words, why nothing narrowed.
struct Narrowed {
    bool used = false;
    std::vector<uint64_t> recnos;   // ascending, unique
    std::string describe;           // "tag N key=5; tag D range>=20200101"
    std::string why;                // the first reason it did not narrow
};

static Narrowed narrow_by_index(xbase::DbArea& area, const SelectionSpec& spec,
                                const dottalk::expr::BoundPredicate* bound, bool physical_order)
{
    Narrowed nw;
    if (!cli::Settings::optimizeOn()) { nw.why = "SET OPTIMIZE is OFF"; return nw; }
    if (spec.scan_mode != ScanMode::All) { nw.why = "the scope is not ALL"; return nw; }
    if (!physical_order) { nw.why = "an index order is active"; return nw; }
    // Deleted rows visible (SET DELETED OFF, or a DELETED clause): narrowing
    // is safe only when the index promises every deleted row is keyed: its
    // sidecar's DELETED_ROWS_KEYED stamp (step 4c, checked once the index is known).
    // DOTTALK_NARROW_DELETED_OFF=0 keeps the 4a rule (never narrow then).
    const bool deleted_visible =
        spec.deleted_mode == DeletedMode::OnlyDeleted || !cli::Settings::deletedOn();
    static const bool narrow_deleted_off = [] {
        const char* v = std::getenv("DOTTALK_NARROW_DELETED_OFF");
        return !(v && std::string(v) == "0");
    }();
    if (deleted_visible && !narrow_deleted_off) {
        nw.why = "SET DELETED is OFF, and narrowing with deleted rows visible is switched off "
                 "(DOTTALK_NARROW_DELETED_OFF=0)";
        return nw;
    }
    if (filter::has_active_filter(&area)) { nw.why = "SET FILTER is on"; return nw; }
    if (!bound) { nw.why = "no comparison an index can answer"; return nw; }
#if DOTTALK_HAS_XINDEX
    if (dottalk::expr::index_plan(*bound).kind == dottalk::expr::IndexPlan::Kind::None) {
        nw.why = "no comparison of a number or date field with a constant that an index can answer "
                 "(an OR needs one on every side)";
        return nw;
    }
    if (!cli::Settings::indexTxnOn()) { nw.why = "SET INDEXTXN is OFF, so the tags may lag the table"; return nw; }
    {
        const int area0 = cli::slot_of_area(&area);
        if (dottalk::table::in_range(area0) && !dottalk::table::get_tb_const(area0).empty()) {
            nw.why = "the table buffer holds uncommitted changes";
            return nw;
        }
    }
    std::vector<std::string> tags;
    xindex::IndexManager* im = cli::index_assist::self_maintaining_cdx(area, &tags);
    if (!im) { nw.why = "the table has no self-maintaining index open"; return nw; }
    if (deleted_visible && !cli::index_assist::holds_deleted_rows(*im)) {
        nw.why = "SET DELETED is OFF, and this index may not hold deleted rows "
                 "(it has no deleted-rows stamp; BUILDLMDB rebuilds and stamps it)";
        return nw;
    }

    const auto up = [](std::string t) {
        for (char& c : t) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
        std::size_t b = 0;
        while (b < t.size() && std::isspace(static_cast<unsigned char>(t[b]))) ++b;
        return t.substr(b);
    };
    const auto& fields = area.fields();
    const std::uint64_t rec_count = area.recCount64();
    const std::uint64_t range_limit = std::max<std::uint64_t>(1000, rec_count / 4);
    const auto d8 = [](double v) {
        char buf[16];
        std::snprintf(buf, sizeof buf, "%08.0f", v);
        return std::string(buf);
    };
    const std::string saved = im->activeTag();
    bool any = false;
    std::vector<uint64_t> result;
    std::string first_why;
    const auto skip = [&](const std::string& w) { if (first_why.empty()) first_why = w; };
    // One term's candidate rows (ascending, unique) and its report text.
    // False: this term cannot narrow (the first reason is kept for the line).
    const auto probe = [&](const dottalk::expr::IndexTerm& t, std::vector<uint64_t>& recnos,
                           std::string& part) -> bool {
        if (t.field1 < 1 || static_cast<std::size_t>(t.field1) > fields.size()) return false;
        const std::string fname = up(fields[static_cast<std::size_t>(t.field1 - 1)].name);
        std::string tag;
        for (const auto& x : tags) if (up(x) == fname) { tag = up(x); break; }
        if (tag.empty()) { skip(fname + " has no tag named after it"); return false; }
        recnos.clear();
        part.clear();
        bool usable = false;
        try {
            if (!cli::index_assist::use_tag_for_field(*im, tag, t.field1)) {
                skip("tag " + tag + " could not be used for " + fname);
                return false;
            }
            if (t.kind == 'N') {
                if (t.has_eq) {
                    if (t.eq <= 0.0) {
                        skip(fname + (t.eq == 0.0 ? " = 0 is never narrowed, since a blank cell reads 0 but is not filed under the 0 key"
                                                  : " is compared with a negative number; negative keys are never narrowed"));
                        return false;
                    }
                    const std::string text = cli::index_assist::number_key_text(t.eq);
                    if (text.empty() || !cli::index_assist::append_equal_key(*im, text, recnos)) {
                        skip("tag " + tag + " could not be read for " + fname);
                        return false;
                    }
                    part = "tag " + tag + " key=" + text;
                    usable = true;
                } else {
                    if ((t.has_lo && t.lo < 0.0) || (t.has_hi && t.hi < 0.0)) {
                        skip(fname + " is compared with a negative number; negative keys are never narrowed");
                        return false;
                    }
                    const bool above_zero = t.has_lo && (t.lo > 0.0 || (t.lo == 0.0 && t.lo_strict));
                    if (!above_zero) {
                        skip("the range on " + fname + " holds 0, and a blank cell reads 0 but is not filed under the 0 key");
                        return false;
                    }
                    const std::string lo = cli::index_assist::number_key_text(t.lo);
                    const std::string hi = t.has_hi ? cli::index_assist::number_key_text(t.hi) : std::string();
                    if (lo.empty() || (t.has_hi && hi.empty())) { skip("a bound on " + fname + " cannot be keyed"); return false; }
                    if (!(t.has_hi && t.hi < t.lo)) {
                        const auto walk = cli::index_assist::append_key_range(*im, &lo, t.has_hi ? &hi : nullptr,
                                                                              range_limit, recnos);
                        if (walk == cli::index_assist::RangeWalk::TooMany) {
                            skip("the range on " + fname + " matches more than " + std::to_string(range_limit) +
                                 " rows, the limit of 1,000 or a quarter of the table, so the walk is cheaper");
                            return false;
                        }
                        if (walk != cli::index_assist::RangeWalk::Ok) { skip("tag " + tag + " could not be read for " + fname); return false; }
                    }
                    part = "tag " + tag + " range" + (t.lo_strict ? ">" : ">=") + lo +
                           (t.has_hi ? std::string(t.hi_strict ? " <" : " <=") + hi : std::string());
                    usable = true;
                }
            } else {   // 'D': YYYYMMDD
                if (t.has_eq) {
                    if (t.eq < 10000101.0 || t.eq > 99991231.0) { skip(fname + " is compared with a value that is not a date"); return false; }
                    const std::string key = d8(t.eq);
                    if (!cli::index_assist::append_equal_key(*im, key, recnos)) { skip("tag " + tag + " could not be read for " + fname); return false; }
                    part = "tag " + tag + " key=" + key;
                    usable = true;
                } else {
                    if (!t.has_lo || t.lo < 10000101.0) {
                        skip("the range on " + fname + " has no lower date bound, so a blank date would be at stake");
                        return false;
                    }
                    if (t.has_hi && (t.hi < 10000101.0 || t.hi > 99991231.0)) { skip("a bound on " + fname + " is not a date"); return false; }
                    const std::string lo = d8(t.lo);
                    const std::string hi = t.has_hi ? d8(t.hi) : std::string();
                    if (!(t.has_hi && t.hi < t.lo)) {
                        const auto walk = cli::index_assist::append_key_range(*im, &lo, t.has_hi ? &hi : nullptr,
                                                                              range_limit, recnos);
                        if (walk == cli::index_assist::RangeWalk::TooMany) {
                            skip("the range on " + fname + " matches more than " + std::to_string(range_limit) +
                                 " rows, the limit of 1,000 or a quarter of the table, so the walk is cheaper");
                            return false;
                        }
                        if (walk != cli::index_assist::RangeWalk::Ok) { skip("tag " + tag + " could not be read for " + fname); return false; }
                    }
                    part = "tag " + tag + " range" + (t.lo_strict ? ">" : ">=") + lo +
                           (t.has_hi ? std::string(t.hi_strict ? " <" : " <=") + hi : std::string());
                    usable = true;
                }
            }
        } catch (...) {
            usable = false;
            skip("tag " + tag + " could not be read for " + fname);
        }
        if (!usable) return false;
        cli::index_assist::sort_unique(recnos);
        return true;
    };
    const auto intersect = [](std::vector<uint64_t>& a, const std::vector<uint64_t>& b) {
        std::vector<uint64_t> both;
        std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(both));
        a = std::move(both);
    };
    // Step 4b: run the plan. AND intersects what it can (a term or OR group
    // that cannot narrow is left to the full test), then subtracts the exact
    // equality keys of its NOTs; OR needs every alternative and unions them.
    std::function<bool(const dottalk::expr::IndexPlan&, std::vector<uint64_t>&, std::string&)> run;
    run = [&](const dottalk::expr::IndexPlan& p, std::vector<uint64_t>& out, std::string& desc) -> bool {
        using K = dottalk::expr::IndexPlan::Kind;
        out.clear();
        desc.clear();
        if (p.kind == K::Or) {
            for (const auto& k : p.kids) {
                std::vector<uint64_t> part_set;
                std::string part_desc;
                if (!run(k, part_set, part_desc)) {
                    skip("one side of an OR cannot be narrowed, so a row could pass through it");
                    return false;
                }
                std::vector<uint64_t> u;
                std::set_union(out.begin(), out.end(), part_set.begin(), part_set.end(), std::back_inserter(u));
                out = std::move(u);
                if (out.size() > range_limit) {
                    skip("the OR matches more than " + std::to_string(range_limit) +
                         " rows, the limit of 1,000 or a quarter of the table, so the walk is cheaper");
                    return false;
                }
                const bool group = part_desc.find("; ") != std::string::npos || part_desc.find(" minus ") != std::string::npos;
                desc += (desc.empty() ? "" : " OR ") + (group ? "(" + part_desc + ")" : part_desc);
            }
            return true;
        }
        if (p.kind != K::And) return false;
        bool have = false;
        for (const auto& t : p.terms) {
            std::vector<uint64_t> recnos;
            std::string part;
            if (!probe(t, recnos, part)) continue;
            if (!have) { out = std::move(recnos); have = true; } else intersect(out, recnos);
            desc += (desc.empty() ? "" : "; ") + part;
        }
        for (const auto& k : p.kids) {
            std::vector<uint64_t> part_set;
            std::string part_desc;
            if (!run(k, part_set, part_desc)) continue;
            if (!have) { out = std::move(part_set); have = true; } else intersect(out, part_set);
            const bool lone = p.terms.empty() && p.kids.size() == 1;
            desc += (desc.empty() ? "" : "; ") + (lone ? part_desc : "(" + part_desc + ")");
        }
        if (!have) return false;
        for (const auto& t : p.minus) {
            // Only an equality key is exact; a negative key is never read.
            if (!t.has_eq || t.eq < 0.0) continue;
            if (t.kind == 'D' && (t.eq < 10000101.0 || t.eq > 99991231.0)) continue;
            if (t.field1 < 1 || static_cast<std::size_t>(t.field1) > fields.size()) continue;
            const std::string fname = up(fields[static_cast<std::size_t>(t.field1 - 1)].name);
            std::string tag;
            for (const auto& x : tags) if (up(x) == fname) { tag = up(x); break; }
            if (tag.empty()) continue;
            std::vector<uint64_t> drop;
            std::string key;
            try {
                if (!cli::index_assist::use_tag_for_field(*im, tag, t.field1)) continue;
                key = t.kind == 'N' ? cli::index_assist::number_key_text(t.eq) : d8(t.eq);
                if (key.empty() || !cli::index_assist::append_equal_key(*im, key, drop)) continue;
            } catch (...) {
                continue;
            }
            cli::index_assist::sort_unique(drop);
            std::vector<uint64_t> rest;
            std::set_difference(out.begin(), out.end(), drop.begin(), drop.end(), std::back_inserter(rest));
            out = std::move(rest);
            desc += " minus tag " + tag + " key=" + key;
        }
        return true;
    };
    const auto plan = dottalk::expr::index_plan(*bound);
    if (plan.kind != dottalk::expr::IndexPlan::Kind::None) {
        std::string desc;
        any = run(plan, result, desc);
        nw.describe = desc;
    }
    cli::index_assist::restore_tag(area, *im, saved);
    if (!any) { nw.why = first_why.empty() ? "no term could be narrowed" : first_why; return nw; }
    nw.used = true;
    nw.recnos = std::move(result);
    return nw;
#else
    nw.why = "this build has no index support";
    return nw;
#endif
}

IndexCandidates index_candidates(xbase::DbArea& area, const std::string& expr)
{
    IndexCandidates out;
    out.narrow = "no index narrowing";
    try {
        // The cheap decline first, so SET OPTIMIZE OFF costs nothing.
        if (!cli::Settings::optimizeOn()) { out.narrow += " (SET OPTIMIZE is OFF)"; return out; }
        const std::string expr_norm = normalize_expr(expr);
        if (expr_norm.empty()) { out.narrow += " (no condition)"; return out; }
        // Bound comparisons exist only on the raw view, which SET FILTER
        // rules out (narrow_by_index declines a filter anyway).
        std::shared_ptr<dottalk::expr::BoundPredicate> bound;
        if (!filter::has_active_filter(&area)) {
            const auto compiled = dottalk::expr::compile_bool_predicate(area, expr_norm, /*allow_raw=*/true);
            if (compiled && dottalk::expr::compiled_predicate_uses_raw(*compiled))
                bound = dottalk::expr::bind_predicate(*compiled, area);
        }
        SelectionSpec spec{};
        spec.scan_mode = ScanMode::All;
        const Narrowed nw = narrow_by_index(area, spec, bound.get(), !orderstate::hasOrder(area));
        if (nw.used) {
            out.used = true;
            out.recnos = nw.recnos;
            out.narrow = "index narrowed to " + std::to_string(nw.recnos.size()) + " candidate row" +
                         (nw.recnos.size() == 1 ? "" : "s") + " (" + nw.describe + "), each re-checked";
        } else if (!nw.why.empty()) {
            out.narrow += " (" + nw.why + ")";
        }
    } catch (...) {
        out = IndexCandidates{};
        out.narrow = "no index narrowing (the condition could not be read for an index)";
    }
    return out;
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

    const ScopedRows scoped = rows_in_scope(area, use_ordered_snapshot, spec);
    const auto select_row = [&](uint64_t rn, bool raw) {
        ++res.selected;
        if (spec.keep_recnos) res.recnos.push_back(rn);
        if (spec.on_selected) spec.on_selected(area, raw);
    };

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
    std::string narrow_text = "no index narrowing";   // step 4a fills in why
    auto plan_line = [&](const std::string& walk) {
        if (!report) return;
        std::string line = spec.report_as + (have_expr ? " FOR" : "") + " -- " + narrow_text + "; " + walk;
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
        line += "; " + std::to_string(res.selected) + " row" +
                (res.selected == 1 ? "" : "s") + " selected";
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

    const bool physical_order_4a =
        !use_ordered_snapshot || !orderstate::hasOrder(area);
    // Step 4a (DQ-0213): narrow with a tag first when SET OPTIMIZE is ON.
    {
        const Narrowed nw = have_expr ? narrow_by_index(area, spec, bound.get(), physical_order_4a) : Narrowed{};
        if (have_expr && !nw.used && !nw.why.empty()) narrow_text += " (" + nw.why + ")";
        if (nw.used) {
            narrow_text = "index narrowed to " + std::to_string(nw.recnos.size()) + " candidate row" +
                          (nw.recnos.size() == 1 ? "" : "s") + " (" + nw.describe + "), each re-checked";
            for (uint64_t rn : nw.recnos) {
                if (use_raw) { if (!area.gotoRec64Raw(rn)) continue; }
                else         { if (!area.gotoRec64(rn)) continue; }
                if (row_selected()) select_row(rn, use_raw);
            }
            // Leave the cursor where the full walk leaves it: on the last row,
            // fully decoded.
            const std::uint64_t total = area.recCount64();
            if (total > 0) (void)area.gotoRec64(total);
            else if (use_raw) (void)area.readCurrent();
            plan_line("reads only the candidates");
            return res;
        }
    }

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
            if (row_selected()) select_row(rows.recno(), true);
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

    const uint64_t scoped_rows = scoped.size();
    for (uint64_t i = 0; i < scoped_rows; ++i) {
        const uint64_t rn = scoped.at(i);
        // C0a: position and read ONCE. gotoRec() already does a full read +
        // decode, so the old loop read every row twice (and fully decoded it
        // even on the selective-decode path).
        if (use_raw) {
            if (!area.gotoRec64Raw(rn)) continue;
        } else {
            if (!area.gotoRec64(rn)) continue;
        }
        if (row_selected()) select_row(rn, use_raw);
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
