// @dottalk.file v1
// subsystem: sqlsel
// layer: adapter
// owns: the CLI-only work-area operations SQLsel's shared core calls
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
//
// WM-3c (AIF-177). Compiled by the CLI only; the ODBC driver never links it.
// See sqlsel_cli_hooks.hpp for why this table exists.

#include "sqlsel_cli_hooks.hpp"

#include "xbase.hpp"
#include "workarea_util.hpp"
#include "cli/workarea_cursor_restore.hpp"
#include "cli/workspace_views.hpp"   // DQ-0263
#include "cli/settings.hpp"      // WM-3e-3: SET INDEXTXN; SET VERBOSE
#include "sqlsel/mode.hpp"       // WM-3e-3: SET MODE SQL

extern "C" xbase::XBaseEngine* shell_engine();

namespace sqlsel { namespace detail {

namespace {

struct FocusScope final : CliScope {
    explicit FocusScope(xbase::DbArea& area) : guard(&area) {}
    cli::ScopedAreaSelect guard;
};

struct RestoreScope final : CliScope {
    dottalk::tupleaugment::WorkAreaCursorRestore guard;
};

struct KeepAreaScope final : CliScope {
    cli::ScopedEngineArea guard;
};

CliScopePtr focus_area(xbase::DbArea& area) { return std::make_unique<FocusScope>(area); }
CliScopePtr restore_cursors() { return std::make_unique<RestoreScope>(); }
CliScopePtr keep_current_area() { return std::make_unique<KeepAreaScope>(); }
int slot_of_area(const xbase::DbArea* area) { return cli::slot_of_area(area); }
bool sql_mode_on() { return ::sqlsel::sql_mode(); }
bool index_txn_on() { return cli::Settings::indexTxnOn(); }

} // namespace

const CliHooks& cli_hooks() {
    static const CliHooks hooks{
        &focus_area,
        &restore_cursors,
        &keep_current_area,
        &slot_of_area,
        &dottalk::build_tuple_from_plan,
        &dottalk::refill_tuple_from_plan,
        &sql_mode_on,
        &index_txn_on,
        &find_workspace_view,
    };
    return hooks;
}

bool verbose_on() { return cli::Settings::verboseOn(); }

xbase::DbArea* resolve_sqlsel_area(const std::string& name) {
    auto* engine = shell_engine();
    if (!engine) return nullptr;
    const int current = engine->currentArea();
    if (current < 0 || current >= xbase::MAX_AREA) return nullptr;
    const std::uint64_t workspace = engine->area(current).wsHandle();
    return cli::find_open_area_in_workspace_ci(name, workspace, "SQLSEL table");
}

const std::string* find_workspace_view(const std::string& name) {
    auto* engine = shell_engine();
    if (!engine) return nullptr;
    const int current = engine->currentArea();
    if (current < 0 || current >= xbase::MAX_AREA) return nullptr;
    const auto* view = cli::views::find(engine->area(current).wsHandle(), name);
    return view ? &view->text : nullptr;
}

}} // namespace sqlsel::detail
