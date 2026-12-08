// @dottalk.file v1
// subsystem: cli
// layer: support
// owns: transcript graders for the EDU IDX regression specs
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: experimental

#pragma once

#include <string>

// Graders for IDXORACLE, IDXALGO_<algo> and IDXRUNLOG (2026-12-08).
//
// THEY READ THE TRANSCRIPT ONLY and never link the IDX lab itself: IDX is a
// LABTALK-component command, the regression harness is not, and a grader that
// called into edu_idx would break every build without the education surface.
// The algorithm list comes from the script's own `IDX ALGOS` output.
namespace cli::idx_regression {

// CNX is the oracle. Every algorithm IDX ALGOS lists must have been run on
// every field; all algorithms must agree with each other; KEYS TYPED tags must
// match CNX row for row; KEYS TEXT lesson tags must read their pinned text
// order and differ from CNX.
bool validate_oracle(const std::string& transcript);

// One table row per IDXALGO_<algo> spec: exact orders, and exact compares and
// swaps for an algorithm whose counts do not depend on the compiler. An
// unknown spec name is a FAIL, so a new spec cannot pass with no table row.
bool validate_algo(const std::string& spec_name, const std::string& transcript);

// The run log: two exact SQLSEL rows (STD compares masked) and three markers.
bool validate_runlog(const std::string& transcript);

} // namespace cli::idx_regression
