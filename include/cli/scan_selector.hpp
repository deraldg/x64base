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
#include <functional>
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

    // Index-assisted selection, one selection path (DQ-0207, 2026-12-20 PT):
    // a caller that needs a value from every selected row (SUM/AVG/MIN/MAX)
    // gets it HERE, while that row is the current record, instead of walking
    // the table again with its own loop. `raw` true: only the record buffer is
    // fresh (the selective-decode contract: read fields with the raw record
    // view, fieldNumFromBuffer or decodeFieldFromBuffer); false: the record is
    // fully decoded. Rows are visited in the walk's order (physical order when
    // ordered_snapshot is false), once each, after they are selected.
    std::function<void(xbase::DbArea& area, bool raw)> on_selected;

    // With no FOR/WHERE and no SET FILTER, a whole-table walk in physical
    // order may read the table in blocks too (rows then reach on_selected with
    // raw = true). Off by default: only callers that read values through the
    // raw contract opt in.
    bool block_walk_without_expr{false};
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