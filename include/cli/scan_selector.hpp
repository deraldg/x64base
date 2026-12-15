// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace cli::scan {

enum class ScanMode {
    Current,
    All,
    Rest,
    NextN
};

enum class DeletedMode {
    UseDefault,
    OnlyDeleted,
    OnlyAlive
};

struct SelectionSpec {
    ScanMode scan_mode{ScanMode::All};
    int next_n{0};

    DeletedMode deleted_mode{DeletedMode::UseDefault};

    bool use_expr{false};
    std::string expr;

    bool ordered_snapshot{true};
};

struct SelectionResult {
    std::vector<uint64_t> recnos;
    std::string warning;

    // 2026-12-15 PT: rows whose predicate could NOT BE EVALUATED (an unknown
    // function, a wrong argument count, a type mismatch, a non-logical result).
    // They are not in `recnos`, and until this field existed they were
    // indistinguishable from rows that evaluated false. A caller that reports a
    // number must refuse when this is non-zero: "no row matched" and "I could
    // not answer" are different answers. `eval_error` is the first message.
    uint64_t eval_error_rows = 0;
    std::string eval_error;
};

// Match the current row only.
// Honors SET FILTER, deleted policy, and optional expr.
bool match_current(xbase::DbArea& area,
                   const SelectionSpec& spec);

// Collect selected recnos according to the spec.
SelectionResult collect_selected_recnos(xbase::DbArea& area,
                                        const SelectionSpec& spec);

} // namespace cli::scan