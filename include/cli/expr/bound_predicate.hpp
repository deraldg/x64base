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
#include <memory>

namespace xbase { class DbArea; }

namespace dottalk::expr {

struct CompiledPredicate;

enum class BoundVerdict : std::uint8_t { False, True, Defer };

struct BoundPredicate;

// nullptr when nothing in the predicate can be bound (no leaf decides), the
// predicate is not on the raw view, or DOTTALK_BOUND_EVAL=0.
std::shared_ptr<BoundPredicate> bind_predicate(const CompiledPredicate& cp,
                                               const xbase::DbArea& area);

// For the area's CURRENT record (selective-decode buffer must be fresh).
BoundVerdict eval_bound(const BoundPredicate& bp, const xbase::DbArea& area);

// How many leaves were bound (for tests and the plan line).
int bound_leaf_count(const BoundPredicate& bp);

} // namespace dottalk::expr
