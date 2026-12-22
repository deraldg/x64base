// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: bound FOR/WHERE predicate fast path (columnar lane C0b)
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported

#pragma once

// Columnar lane C0b (AIF-209, CS-b, 2026-12-18 PT): a BOUND predicate.
//
// The compiled evaluator (scan-evaluator lane M1/M2) still pays, on every row,
// a field-name lookup per field reference (upper-case copy + hash), a chain of
// dynamic_casts to find each node's kind, and std::function calls into the
// record view. Profiled on 1M rows (Linux, 2026-12-18): those are over half of
// a FOR scan; the decode itself is small.
//
// bind_predicate() walks the compiled program ONCE and, for the simple shapes
// below, resolves each field to its index and type up front:
//
//     <N/F field> <op> <number literal>       (either side)
//     <C field>   <op> <text literal>         (either side; literal not a number)
//     <D field>   <op> 'YYYY-MM-DD' or a date literal   (C0c, either side)
//     <D field>   <op> <number>, e.g. an expanded CTOD("..")  (C0d, either side)
//     <D field>   <op> a constant date call such as CTOD('..') + 1 (DQ-0248,
//                 either side, SQLSEL binding only)
//     AND / OR / NOT of those
//
// Any other node is OPAQUE. eval_bound() answers True, False or Defer for the
// CURRENT record (selective-decode buffer). Defer means "run the ordinary
// compiled evaluator for this row" -- so a row the fast path cannot decide
// with certainty gets exactly today's answer, errors included. The rules:
//
//   * a leaf decides only when it would take the same branch as
//     compare_exprs() in eval.cpp: an N/F leaf only when the buffer parses as a
//     number (DbArea::fieldNumFromBuffer, the raw view's own fast path); a C
//     leaf always (text comparison, trimmed, SET CASE-aware, like
//     compare_text_values / normalize_text_*);
//   * AND / OR short-circuit exactly like BoolBin::eval: a decided left side
//     that settles the result settles it (the original never evaluates the
//     right side then); a Defer on the left defers the whole row;
//   * NOT of a decided value is decided; NOT of Defer defers.
//
// DOTTALK_BOUND_EVAL=0 turns the fast path off (every row takes the compiled
// evaluator), so one build can measure and compare both.

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace dottalk::expr {

struct CompiledPredicate;

enum class BoundVerdict : std::uint8_t { False, True, Defer };

struct BoundPredicate;

// nullptr when nothing in the predicate can be bound (no leaf decides), the
// predicate is not on the raw view, or DOTTALK_BOUND_EVAL=0.
std::shared_ptr<BoundPredicate> bind_predicate(const CompiledPredicate& cp,
                                               const xbase::DbArea& area);

// Columnar C2b-1 (2026-12-19 PT): bind an already-parsed predicate tree, as
// SQLSEL holds its WHERE (compile_where), for ZONE use only (zone_verdict).
// A field written alias.field binds when the part before the dot equals
// `qualifier` (case-insensitive; empty = only bare names bind). nullptr when
// no leaf binds. Not switched off by DOTTALK_BOUND_EVAL (that switch is the
// FOR row path's); SET COLUMNAR OFF is the caller's switch.
struct Expr;
std::shared_ptr<BoundPredicate> bind_expr_for_zones(const Expr* prog,
                                                    const xbase::DbArea& area,
                                                    const std::vector<std::string>& qualifiers);

// For the area's CURRENT record (selective-decode buffer must be fresh).
BoundVerdict eval_bound(const BoundPredicate& bp, const xbase::DbArea& area);

// How many leaves were bound (for tests and the plan line).
int bound_leaf_count(const BoundPredicate& bp);

// Columnar C2a (2026-12-19 PT): the same predicate over a BLOCK of rows, from
// the block's min/max per field (the column copy's zone map). lookup(field1,
// mn, mx) returns true only when EVERY row of the block has a value of that
// field the leaf decides itself (N/F: the stored double; D: YYYYMMDD) and all
// lie in [mn, mx]. The answer is False only when the predicate is false for
// every row of the block, True only when true for every row; anything else is
// Defer. AND/OR combine exactly as eval_bound does (left first, short-circuit
// as BoolBin), so a block answered False never hides a row whose evaluation
// would have run an opaque term. The caller may skip a False block.
using ZoneLookup = std::function<bool(int field1, double& mn, double& mx)>;
BoundVerdict zone_verdict(const BoundPredicate& bp, const ZoneLookup& lookup);

// Columnar C2b-3 (2026-12-19 PT): the distinct 1-based fields the zone leaves
// (N/F and D leaves) read, in first-seen order. A caller that decides rows one
// at a time with zone_verdict (mn == mx == the row's value) reads these.
std::vector<int> zone_fields(const BoundPredicate& bp);

// Index-assisted selection, step 4a (DQ-0213, owner "approved" 2026-12-21
// 11:58 AM PT; Rushmore technique: the Fox Software development team and
// Dr. David Fulton, FoxPro 2.0). The comparisons a tag can answer: every leaf
// on the TOP-LEVEL AND chain (never under OR or NOT) that compares an N/F field
// with a number or a D field with a date, with = < <= > >= (never <>). The
// leaves of one field merge into one term: an equality, or one [lo, hi] range
// (the tighter bound wins; on equal values a strict bound is kept). Each row
// the whole predicate takes satisfies every term, so the record numbers a tag
// files under a term are a superset of the rows taken; the caller re-checks
// the whole predicate on each candidate. `kind` is 'N' or 'D' (D values are
// YYYYMMDD as a number). Text leaves wait for a later step (SET EXACT).
struct IndexTerm {
    int field1 = 0;
    char kind = 'N';
    bool has_eq = false;
    double eq = 0.0;
    bool has_lo = false, lo_strict = false;
    double lo = 0.0;
    bool has_hi = false, hi_strict = false;
    double hi = 0.0;
};
std::vector<IndexTerm> and_index_terms(const BoundPredicate& bp);

// Step 4b (DQ-0213, 2026-12-22 PT): the index plan of a whole condition, for
// OR and NOT. Every set it leads to is a SUPERSET of the rows that pass, so
// the caller must still test each row in full.
//   And: intersect the sets of `terms` (top-level AND comparisons of an N/F/D
//        field with a constant, merged per field) and of the usable `kids`
//        (OR groups inside the AND; one that cannot narrow is just left out),
//        then subtract `minus`: the equality keys under NOT (NOT N = 5) or a
//        <> (N <> 5). Subtracting is safe only for an EXACT set, and an
//        equality key holds exactly the rows that read that value (a NULL row
//        fails both N = 5 and NOT N = 5, so removing it changes nothing);
//        a range walk is not exact, so a NOT over a range is never used.
//   Or:  the union of every kid; usable only when EVERY kid narrows, because
//        a row the index cannot vouch for may pass through the missing side.
//   None: nothing an index can answer (a lone NOT, a C or logical test, ...).
struct IndexPlan {
    enum class Kind : std::uint8_t { None, And, Or };
    Kind kind = Kind::None;
    std::vector<IndexTerm> terms;   // And
    std::vector<IndexPlan> kids;    // And: OR groups; Or: the alternatives
    std::vector<IndexTerm> minus;   // And: exact equality keys to subtract
};
IndexPlan index_plan(const BoundPredicate& bp);

} // namespace dottalk::expr
