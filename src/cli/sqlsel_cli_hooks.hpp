// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: the CLI-only operations SQLsel's shared core reaches through a table
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
#pragma once

#include <memory>
#include <string>

#include "tuple_builder.hpp"

namespace xbase { class DbArea; }

namespace sqlsel { namespace detail {

// WM-3c (AIF-177). sqlsel_statement.cpp is compiled into the CLI and, with
// SQLSEL_CORE_ONLY, into the ODBC driver. The work-area operations below exist
// only in the CLI. They used to be reached through 14 `#ifndef
// SQLSEL_CORE_ONLY` blocks inside the shared code; now a CLI query execution
// carries a pointer to this table (null in the driver), and the shared code
// asks `if (execution.cli)` exactly as it did before. One file defines the
// table: sqlsel_statement_cli.cpp, which only the CLI compiles.
struct CliScope {
    virtual ~CliScope() = default;
};
using CliScopePtr = std::unique_ptr<CliScope>;

struct CliHooks {
    // Selects `area`'s work area for the scope, restoring the prior one after.
    CliScopePtr (*focus_area)(xbase::DbArea& area);
    // Snapshots every open work area's cursor and restores it after.
    CliScopePtr (*restore_cursors)();
    // Restores the current work area after.
    CliScopePtr (*keep_current_area)();
    int (*slot_of_area)(const xbase::DbArea* area);
    dottalk::TupleBuildResult (*build_tuple)(const dottalk::TupleBuildPlan& plan);
    void (*refill_tuple)(const dottalk::TupleBuildPlan& plan, dottalk::TupleRow& row);
    // WM-3e-3: the two CLI settings the DML path reads. SET MODE SQL gates BEGIN
    // (a native COMMIT could otherwise bypass the scope); SET INDEXTXN is
    // handed to the commit. A connection has neither: no native commands to
    // bypass, and no index manager in the driver build.
    bool (*sql_mode)();
    bool (*index_txn)();
    // DQ-0263: the current workspace's view of that name, or null.
    const std::string* (*find_view)(const std::string& name);
};

const CliHooks& cli_hooks();

// The CLI's table resolver: a name in the current workspace.
xbase::DbArea* resolve_sqlsel_area(const std::string& name);

// DQ-0263: the SELECT text of a view in the same workspace the table resolver
// reads, or null.
const std::string* find_workspace_view(const std::string& name);

// SET VERBOSE: print the warnings a statement recorded but did not print
// (01S07 rounding notes). Derald ruling 2026-12-09; default OFF.
bool verbose_on();

}} // namespace sqlsel::detail
