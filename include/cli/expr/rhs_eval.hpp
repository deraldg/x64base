// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <string>

#include "xexpr/array_value.hpp"   // dottalk::array::Value (arrays survive here)

namespace xbase { class DbArea; }

namespace dottalk::expr {

struct EvalValue;

// Canonical RHS evaluator entry point.
// areaOrNull == nullptr => scalar/no-table mode
// areaOrNull != nullptr => field-aware mode
EvalValue eval_rhs(xbase::DbArea* areaOrNull,
                   const std::string& exprText,
                   std::string* errOut = nullptr);

// ev.refused after eval_rhs: the calculation has no answer (more than 38
// digits, a division by zero) and ev.text says why. ev.is_null: the answer is
// NULL. A command that is quiet about other failures must not be quiet about
// these two, nor store the text of the expression in their place.

// Array-preserving RHS evaluator (AIF-038). Same expression grammar as eval_rhs,
// but returns the array-lane Value so an array result keeps its ArrayRef instead of
// being flattened to the "{array:N}" placeholder that EvalValue forces. Used by the
// VAR command so `VAR a = {1,2,3}` stores a real array, not a string. Returns false
// (and sets *errOut) on evaluation failure.
bool eval_rhs_avalue(xbase::DbArea* areaOrNull,
                     const std::string& exprText,
                     dottalk::array::Value& out,
                     std::string* errOut = nullptr);

// AIF-038, 2026-12-29: one subscript of an indexed assignment. Same grammar as
// eval_rhs_avalue, but a number this evaluator carries as text comes back as a
// number: an N, F, B, I or Y field, or the result of a built-in for which
// numeric_fn(NAME) is true. Real text stays text, so "2" is not an index.
// A written fraction too small for a double comes back as text and is refused.
bool eval_rhs_index(xbase::DbArea* areaOrNull,
                    const std::string& exprText,
                    dottalk::array::Value& out,
                    std::string* errOut,
                    bool (*numeric_fn)(const std::string& nameUpper));

} // namespace dottalk::expr
