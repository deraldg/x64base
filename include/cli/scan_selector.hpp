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
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace xbase { class DbArea; }
namespace dottalk::expr { struct CompiledPredicate; }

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

    // False: count the selected rows (SelectionResult::selected) without
    // listing them. The list costs 8 bytes a row, 16 GB past 2^31 rows.
    bool keep_recnos{true};

    // Plan report (DQ-0212, 2026-12-21 PT, ruling R-e): the command's name as
    // the report line shows it ("COUNT", "DELETE", ...). Under SET OPTIMIZE
    // REPORT ON the selector prints one "OPTIMIZE: <name> ..." line after the
    // walk saying how the rows were chosen. Empty: no line. Never changes
    // which rows are chosen.
    std::string report_as;
};

struct SelectionResult {
    std::vector<uint64_t> recnos;   // empty when keep_recnos is false
    uint64_t selected = 0;          // how many rows were selected, listed or not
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

// ONE ROW TEST (DQ-0208, 2026-12-21 PT, index-assisted selection lane, owner
// "clarity first": one selection path). The FOR test that collect_selected_
// recnos runs on each row, for commands that walk rows themselves and cannot
// take a precomputed set: LIST (TOP/BOTTOM, NEXT, limits, index order), SCAN
// (FoxPro tests FOR when it REACHES a row, after the body ran on earlier rows,
// so a snapshot would change results) and SORT (WHILE stops the walk). Before
// this each of them carried its own evaluator; now they all use the compiled
// predicate COUNT uses (compile once, the R5 NULL rule, the unknown-name
// refusal) and count the rows they could not evaluate.
//
// Construct once per command, before any row. Throws std::runtime_error
// ("unknown field 'X'") when the predicate names a field the area lacks.
// test() needs the row current and FULLY decoded (gotoRec / readCurrent); it
// checks only the predicate -- visibility (SET FILTER, SET DELETED, a DELETED
// clause) stays the caller's rule.
class RowMatcher {
public:
    RowMatcher(xbase::DbArea& area, const std::string& expr);

    // False when there is no predicate (test() then always passes).
    bool active() const noexcept { return static_cast<bool>(compiled_); }

    // True: the predicate is true on the current row. False: false, NULL, or
    // not evaluable (counted in eval_error_rows, first message in eval_error).
    bool test(xbase::DbArea& area);

    // Plan report (DQ-0212): how the condition is checked, in plain words,
    // e.g. "condition compiled once" or "condition checked per row (it calls
    // X(), ...)". Empty when there is no predicate.
    std::string plan_text() const;

    std::uint64_t eval_error_rows() const noexcept { return eval_error_rows_; }
    const std::string& eval_error() const noexcept { return eval_error_; }

private:
    std::shared_ptr<dottalk::expr::CompiledPredicate> compiled_;
    std::uint64_t eval_error_rows_ = 0;
    std::string eval_error_;
};

// Collect selected recnos according to the spec.
SelectionResult collect_selected_recnos(xbase::DbArea& area,
                                        const SelectionSpec& spec);

// Plan report (DQ-0212): print "OPTIMIZE: <cmd> -- no index (...); <walk>;
// <condition>" when SET OPTIMIZE REPORT is ON. For commands that walk rows
// themselves (LIST, SCAN, SORT, LOCATE, CONTINUE). `walk` is the caller's
// plain-words account of how it visits rows; `condition` is usually
// RowMatcher::plan_text(). Does nothing when the report is OFF.
void report_plan_line(const std::string& cmd, const std::string& walk,
                      const std::string& condition,
                      const std::string& narrow = "no index narrowing (this command walks its own rows)");

// Step 4a for LOCATE and CONTINUE (DQ-0213, 2026-12-22 PT): the candidate
// rows a tag allows for `expr` under the collect_selected_recnos rules
// (SET OPTIMIZE ON, physical order, SET DELETED ON, no SET FILTER, INDEXTXN
// ON, a clean table buffer, top-level AND comparisons of an N/F/D field with
// a constant on a self-maintaining tag named after the field). The tag only
// proposes rows: the caller still tests each one in full, in ascending record
// order, so the first candidate that passes is the first row that passes.
// `used` false: walk every row as before; `narrow` then says why, in the
// report's words ("no index narrowing (SET OPTIMIZE is OFF)"). Never throws.
struct IndexCandidates {
    bool used = false;
    std::vector<uint64_t> recnos;   // ascending, unique
    std::string narrow;             // the report line's narrowing piece
};
IndexCandidates index_candidates(xbase::DbArea& area, const std::string& expr);

// The same line, printed when the returned guard goes out of scope (after the
// command's own output), unless an exception is unwinding. For commands with
// several return points. Empty guard when the report is OFF.
class PlanLineAtExit {
public:
    PlanLineAtExit() = default;
    PlanLineAtExit(std::string cmd, std::string walk, std::function<std::string()> condition);
    // Moving hands the line over: the source no longer prints it.
    PlanLineAtExit(PlanLineAtExit&& o) noexcept { *this = std::move(o); }
    PlanLineAtExit& operator=(PlanLineAtExit&& o) noexcept {
        armed_ = o.armed_; o.armed_ = false;
        cmd_ = std::move(o.cmd_); walk_ = std::move(o.walk_); condition_ = std::move(o.condition_);
        narrow_ = std::move(o.narrow_);
        return *this;
    }
    PlanLineAtExit(const PlanLineAtExit&) = delete;
    PlanLineAtExit& operator=(const PlanLineAtExit&) = delete;
    ~PlanLineAtExit();
    void cancel() noexcept { armed_ = false; }
    // Replaces the narrowing piece (default: "no index narrowing (this command
    // walks its own rows)").
    void set_narrow(std::string narrow) { narrow_ = std::move(narrow); }
private:
    bool armed_ = false;
    std::string cmd_, walk_;
    std::string narrow_ = "no index narrowing (this command walks its own rows)";
    std::function<std::string()> condition_;
};

} // namespace cli::scan