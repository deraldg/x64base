// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: DbTupleStream: tuple rows from a work area in its controlling order (incl. CNX own order)
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "db_tuple_stream.hpp"

#include <sstream>
#include <algorithm>
#include <filesystem>
#include <vector>
#include <cstdint>

#include "xbase.hpp"
#include "workareas.hpp"
#include "tuple_builder.hpp"

#include "cli/order_state.hpp"
#include "cli/order_nav.hpp"
#include "cli/order_iterator.hpp"
#include "filters/filter_registry.hpp"
#include "relations_status.hpp"

using dottalk::expr::CompileResult;

namespace dottalk {

namespace {

xbase::DbArea* current_area() {
    try {
        const std::size_t slot = workareas::current_slot();
        return const_cast<xbase::DbArea*>(workareas::db(slot));
    } catch (...) {
        return nullptr;
    }
}

// RECNO64. This read recCount(), which is the SIGNALLING 32-bit adapter: past
// INT32_MAX it returns -1 by design ("out of 32-bit range; use the *64 accessor"),
// so every bound check below became `r > -1` and the whole stream refused to
// position on exactly the tables the engine was widened for. recCount64() is the
// authoritative value.
RecordNo safe_rec_count(xbase::DbArea* A) {
    if (!A) return 0;
    try { return A->recCount64(); }
    catch (...) { return 0; }
}

bool goto_rec_safe(xbase::DbArea* A, RecordNo r) {
    if (!A) return false;
    try {
        if (r < 1 || r > A->recCount64()) return false;
        A->gotoRec64(r);
        (void)A->readCurrent();
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

DbTupleStream::DbTupleStream(std::string spec, std::string page_hint)
    : spec_(std::move(spec)), hint_(std::move(page_hint)) {
    refresh_bounds_and_order();
}

void DbTupleStream::set_filter_for(std::string expr) {
    filter_for_ = std::move(expr);
    filter_prog_.reset();
    if (!filter_for_.empty()) {
        CompileResult cr = dottalk::expr::compile_where(filter_for_);
        if (cr && cr.program) {
            filter_prog_ = std::move(cr.program); // compile-once
        } else {
            // Safe fallback: disable filter on compile errors
            filter_for_.clear();
        }
    }
}

// A goto is a positioning verb like top() and bottom(), so it clears the
// last-painted marker the same way: status_line() reported the last row
// next_page() emitted, not the record the caller just went to (found by the
// Cascade sample app's status bar, 2026-12-16).
bool DbTupleStream::goto_recno(RecordNo r) {
    if (!goto_recno_internal(r)) return false;
    last_emitted_recno_ = 0;
    return true;
}

bool DbTupleStream::goto_pos(RecordNo pos) {
    if (pos < 1 || mode_ != NavMode::OrderVector) return false;
    return goto_order_pos(pos);          // both 1-based now
}

bool DbTupleStream::is_ordered() const { return mode_ == NavMode::OrderVector; }

RecordNo DbTupleStream::order_count() const {
    return static_cast<RecordNo>(order_recnos_.size());
}

RecordNo DbTupleStream::current_pos() const {
    return mode_ == NavMode::OrderVector ? order_pos_ : cur_recno_;
}

void DbTupleStream::refresh_bounds_only() {
    xbase::DbArea* A = current_area();
    max_recno_ = safe_rec_count(A);
    if (cur_recno_ > max_recno_) cur_recno_ = max_recno_;
}

void DbTupleStream::refresh_bounds_and_order() {
    xbase::DbArea* A = current_area();
    max_recno_ = safe_rec_count(A);

    bool has_order = false;
    try {
        // AIF-148 RESIDUE, 2026-08-29, AND THIS ONE IS NOT A REPORT. It
        // selects the NAVIGATION MODE, so the question is "is the container's
        // order in effect", not "is a container attached". With a .cdx attached
        // and NO TAG the old predicate said true and this stream entered
        // OrderVector mode; what kept it honest was the empty-vector fallback
        // below, which demotes the mode back to Physical when the tagless
        // collect returns nothing. That is correctness by luck -- it depends on
        // what the collector happens to return rather than on the predicate
        // asking the right thing, and a collector that returned a non-empty
        // wrong vector would have navigated wrongly with no guard. The fallback
        // stays; the question is now the one that was meant.
        has_order = (A && !orderstate::isNaturalOrder(*A));
    } catch (...) {
        has_order = false;
    }

    if (has_order) {
        mode_ = NavMode::OrderVector;
        order_recnos_.clear();
        order_pos_ = 0;

        try {
            if (orderstate::isCnx(*A) || orderstate::isCdx(*A)) {
                // The index's OWN order, as LIST walks it, in display
                // direction: CNX (2026-12-14 PT, scoping doc section 15) and,
                // since 2026-12-17 PT, CDX too. The CDX branch used to open
                // the LMDB env itself at <cdx>.d, which is not where SET PATH
                // LMDB puts it, so it found nothing and the stream fell back
                // to physical order (INDEX_CONTRACT ICD/ICR R1.4, R2.3). One
                // reader, through the index object, serves disk and RAM CDX.
                std::vector<std::uint64_t> tmp;
                if (cli::order_collect_recnos_asc(*A, tmp, nullptr, nullptr)) {
                    if (!orderstate::isAscending(*A)) std::reverse(tmp.begin(), tmp.end());
                    order_recnos_.assign(tmp.begin(), tmp.end());
                }
            } else {
                const std::string ord_path = orderstate::orderName(*A);
                if (!ord_path.empty()) {
                    // Legacy .inx is a classic 32-bit format (M4-4), same as CNX.
                    std::vector<uint32_t> tmp;
                    order_nav_detail::load_inx_recnos(ord_path, A->recCount(), tmp);
                    // Legacy INX loader is assumed ascending; preserve current direction.
                    if (!orderstate::isAscending(*A)) {
                        std::reverse(tmp.begin(), tmp.end());
                    }
                    order_recnos_.assign(tmp.begin(), tmp.end());
                }
            }
        } catch (...) {
            order_recnos_.clear();
        }

        if (order_recnos_.empty()) {
            mode_ = NavMode::Physical;
        }
    } else {
        mode_ = NavMode::Physical;
        order_recnos_.clear();
        order_pos_ = 0;
    }

    if (cur_recno_ > max_recno_) cur_recno_ = max_recno_;
}

void DbTupleStream::top() {
    refresh_bounds_and_order();
    last_emitted_recno_ = 0;
    order_pos_ = 0;
    cur_recno_ = 0;
}

void DbTupleStream::bottom() {
    refresh_bounds_and_order();
    last_emitted_recno_ = 0;

    if (mode_ == NavMode::OrderVector) {
        if (!order_recnos_.empty()) {
            order_pos_ = static_cast<RecordNo>(order_recnos_.size());   // 1-based
            cur_recno_ = order_recnos_.back();
            (void)goto_rec_safe(current_area(), cur_recno_);
            (void)settle(-1);
        } else {
            order_pos_ = 0;
            cur_recno_ = 0;
        }
    } else {
        cur_recno_ = max_recno_;
        (void)goto_rec_safe(current_area(), cur_recno_);
        (void)settle(-1);
    }
}

bool DbTupleStream::goto_physical_recno(RecordNo r) {
    xbase::DbArea* A = current_area();
    if (!A) return false;
    if (!goto_rec_safe(A, r)) return false;
    cur_recno_ = r;
    return true;
}

// `p` is 1-based, matching goto_pos() and current_pos(). The old code mixed a
// 0-based index with a -1 sentinel, which is why the position had to be adjusted
// at four different call sites; an unsigned identity has no room for -1 and 0 was
// already free.
bool DbTupleStream::goto_order_pos(RecordNo p) {
    if (p < 1) return false;
    const RecordNo sz = static_cast<RecordNo>(order_recnos_.size());
    if (p > sz) return false;
    const RecordNo rn = order_recnos_[static_cast<std::size_t>(p - 1)];
    if (!goto_physical_recno(rn)) return false;
    order_pos_ = p;
    return true;
}

bool DbTupleStream::goto_recno_internal(RecordNo r) {
    refresh_bounds_only();
    if (mode_ == NavMode::OrderVector) {
        const RecordNo p = order_find_pos(order_recnos_, r);   // 1-based, 0 = absent
        if (p == 0) return false;
        return goto_order_pos(p);
    }
    return goto_physical_recno(r);
}

// ROOT NAVIGATION OBEYS THE VIEW (2026-12-17 PT). The stream used to land on
// any record in the order, so ERSATZ TOP under SET DELETED ON showed a deleted
// record that GO TOP would never reach. The gate is filter::visible, the one
// LIST / SKIP / GO / LOCATE ask; under SET DELETED OFF with no SET FILTER
// view_is_filtered() is false and every move is the plain one.
bool DbTupleStream::hidden_now() const {
    xbase::DbArea* A = current_area();
    if (!A) return false;
    try { return !filter::visible(A, nullptr); }
    catch (...) { return false; }
}

bool DbTupleStream::settle(RecordDelta dir) {
    xbase::DbArea* A = current_area();
    if (!A || !filter::view_is_filtered(A)) return true;
    while (hidden_now()) {
        if (!step_raw(dir)) return false;
    }
    return true;
}

void DbTupleStream::restore_position(RecordNo pos, RecordNo recno) {
    if (mode_ == NavMode::OrderVector) {
        if (pos > 0 && goto_order_pos(pos)) return;
        order_pos_ = 0;
        cur_recno_ = 0;
        return;
    }
    if (recno > 0 && goto_physical_recno(recno)) return;
    cur_recno_ = 0;
}

bool DbTupleStream::step(RecordDelta delta) {
    xbase::DbArea* A = current_area();
    if (delta == 0 || !A || !filter::view_is_filtered(A)) return step_raw(delta);

    const RecordNo save_pos = order_pos_;
    const RecordNo save_rec = cur_recno_;
    const RecordDelta dir = (delta > 0) ? 1 : -1;
    RecordDelta left = (delta > 0) ? delta : -delta;
    while (left > 0) {
        if (!step_raw(dir)) {
            restore_position(save_pos, save_rec);
            return false;
        }
        if (!hidden_now()) --left;
    }
    return true;
}

bool DbTupleStream::step_raw(RecordDelta delta) {
    refresh_bounds_only();
    // Both branches compute in SIGNED 64-bit and only then range-check into the
    // unsigned identity, so an underflow is a rejected move rather than a very
    // large record number.
    if (mode_ == NavMode::OrderVector) {
        const RecordDelta sz = static_cast<RecordDelta>(order_recnos_.size());
        if (sz <= 0) return false;
        RecordDelta target;
        if (order_pos_ == 0) target = (delta > 0) ? 1 : 0;
        else target = static_cast<RecordDelta>(order_pos_) + delta;
        if (target < 1 || target > sz) return false;
        return goto_order_pos(static_cast<RecordNo>(target));
    }

    RecordDelta target = static_cast<RecordDelta>(cur_recno_) + delta;
    if (cur_recno_ == 0 && delta > 0) target = 1;
    if (target < 1 || target > static_cast<RecordDelta>(max_recno_)) return false;
    return goto_physical_recno(static_cast<RecordNo>(target));
}

TupleRow DbTupleStream::build_current_tuple(const TupleBuildPlan* plan) {
    if (plan) {
        auto r = build_tuple_from_plan(*plan);
        return r.ok ? std::move(r.row) : TupleRow{};
    }
    TupleBuildOptions opt;
    opt.refresh_relations  = !own_columns_only_;
    opt.header_area_prefix = true;
    opt.strict_fields      = false;

    auto r = build_tuple_from_spec(spec_, opt);
    if (!r.ok) return TupleRow{};
    return std::move(r.row);
}

bool DbTupleStream::passes_filter_on_tuple(const TupleRow& row) const {
    if (!filter_prog_) return true;
    try {
        auto rv = dottalk::exprglue::make_record_view(row);
        return filter_prog_->eval(rv);
    } catch (...) {
        return false;
    }
}

std::vector<TupleRow> DbTupleStream::next_page(std::size_t max_rows) {
    std::vector<TupleRow> out;
    if (max_rows == 0) return out;

    refresh_bounds_only();

    if (mode_ == NavMode::OrderVector) {
        if (order_recnos_.empty()) return out;
        if (order_pos_ == 0) {                 // unpositioned; 1-based from here
            if (!goto_order_pos(1) || !settle(1)) return out;
        }
    } else {
        if (max_recno_ == 0) return out;
        if (cur_recno_ == 0) {
            if (!goto_physical_recno(1) || !settle(1)) return out;
        }
    }

    // The names are resolved once for the page, not once for each record: a
    // filter that keeps 5 of 13,700 records builds a row for every one of them.
    TupleBuildPlan plan;
    if (own_columns_only_) {
        TupleBuildOptions opt;
        opt.refresh_relations  = false;
        opt.header_area_prefix = true;
        opt.strict_fields      = false;
        plan = compile_tuple_plan(spec_, opt);
    }

    for (std::size_t i = 0; i < max_rows; ++i) {
        TupleRow row = build_current_tuple(plan.ok ? &plan : nullptr);
        if (!row.empty() && passes_filter_on_tuple(row)) {
            out.push_back(std::move(row));
            last_emitted_recno_ = cur_recno_;
        }
        if (!step(1)) break;
    }
    return out;
}

void DbTupleStream::skip(RecordDelta n) {
    if (n == 0) return;

    if (n > 0) {
        if (mode_ == NavMode::OrderVector) {
            if (order_pos_ == 0) {
                if (!goto_order_pos(1) || !settle(1)) return;
                --n;
            }
        } else {
            if (cur_recno_ == 0) {
                if (!goto_physical_recno(1) || !settle(1)) return;
                --n;
            }
        }
    }

    (void)step(n);
}

std::string DbTupleStream::current_order_hint() const {
    xbase::DbArea* A = current_area();
    if (!A) return hint_.empty() ? "physical" : hint_;

    try {
        // AIF-148 residue: the hint names the order the cursor follows, so an
        // attached container with no tag selected is "physical".
        if (orderstate::isNaturalOrder(*A)) return "physical";

        std::ostringstream oss;

        if (orderstate::isCnx(*A)) {
            oss << "CNX:" << orderstate::activeTag(*A);
        } else if (orderstate::isCdx(*A)) {
            oss << "CDX:" << orderstate::orderName(*A);
            const std::string tag = orderstate::activeTag(*A);
            if (!tag.empty()) oss << " TAG " << tag;
        } else {
            oss << "INX:" << orderstate::orderName(*A);
        }

        oss << (orderstate::isAscending(*A) ? " ASC" : " DESC");
        return oss.str();
    } catch (...) {
        return hint_.empty() ? "physical" : hint_;
    }
}

std::string DbTupleStream::status_line() const {
    std::ostringstream oss;
    const std::string oh = current_order_hint();

    if (mode_ == NavMode::OrderVector) {
        const RecordNo pos_show = order_pos_;
        const RecordNo total = static_cast<RecordNo>(order_recnos_.size());
        oss << "SMARTBROWSER: pos " << pos_show << " / " << total << "  [" << oh << "]";
    } else {
        const RecordNo show = (last_emitted_recno_ > 0 ? last_emitted_recno_ : cur_recno_);
        oss << "SMARTBROWSER: rec " << show << " / " << max_recno_ << "  [" << oh << "]";
    }

    if (!filter_for_.empty()) oss << "  FOR";

    try {
        if (auto* A = current_area()) {
            const std::string logical = A->logicalName();
            const std::string base    = A->dbfBasename();
            if (!logical.empty() || !base.empty()) {
                oss << "  |  AREA: ";
                if (!logical.empty()) oss << logical;
                if (!base.empty())    oss << " [" << base << "]";
            }
        }
    } catch (...) {}

    try {
        const std::string rt = relations_status::relation_status_token();
        if (!rt.empty()) oss << "  |  " << rt;
    } catch (...) {}

    return oss.str();
}

void DbTupleStream::set_order_physical() {
    mode_ = NavMode::Physical;
    order_recnos_.clear();
    order_pos_ = 0;      // 1-based; 0 is unpositioned
    last_emitted_recno_ = 0;
    refresh_bounds_only();
}

void DbTupleStream::set_order_inx() {
    mode_ = NavMode::OrderVector;
    order_pos_ = 0;      // 1-based; 0 is unpositioned
    last_emitted_recno_ = 0;
}

void DbTupleStream::set_order_cnx() {
    mode_ = NavMode::OrderVector;
    order_pos_ = 0;      // 1-based; 0 is unpositioned
    last_emitted_recno_ = 0;
}

std::string DbTupleStream::current_area_name() const {
    if (auto* A = current_area()) {
        try {
            const std::string ln = A->logicalName();
            if (!ln.empty()) return ln;
            return A->name();
        } catch (...) {}
    }
    return std::string{};
}

} // namespace dottalk
