// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "browse_filters.hpp"

#include <stdexcept>

#include "xbase.hpp"
#include "cli/expr/normalize_where.hpp"
#include "cli/scan_selector.hpp"   // RowMatcher

namespace dottalk::browse::filters {

ForProgram compile_for(const std::string& expr, ::xbase::DbArea& area) {
    if (expr.empty()) return ForProgram{nullptr};
    return ForProgram{std::make_shared<cli::scan::RowMatcher>(
        area, normalize_unquoted_rhs_literals(area, expr))};
}

bool record_visible(::xbase::DbArea& db, const ForProgram& prog, bool deleted_on) {
    // Respect SET DELETED ON: hidden rows are not visible.
    if (deleted_on && db.isDeleted()) return false;

    // If we have a compiled FOR program, run it.
    if (prog.prog) {
        const bool hit = prog.prog->test(db);
        // A condition that cannot be evaluated is not "no rows".
        if (prog.prog->eval_error_rows() != 0) throw std::runtime_error("FOR: " + prog.prog->eval_error());
        if (!hit) return false;
    }
    return true;
}

} // namespace dottalk::browse::filters
