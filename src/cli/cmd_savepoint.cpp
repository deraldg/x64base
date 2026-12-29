// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: the SAVEPOINT command
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported

// src/cli/cmd_savepoint.cpp
// @dottalk.usage v1
// owner: DOT|SAVEPOINT
// command: SAVEPOINT
// category: table-buffer
// status: supported
// noargs: report
// effect: marks-buffered-changes
// mutates: buffer-state
// usage-access: SAVEPOINT USAGE
// summary:
//   Name a point in the current area's waiting changes, to go back to with
//   ROLLBACK TO before COMMIT.
//
// usage:
//   SAVEPOINT USAGE
//   SAVEPOINT
//   SAVEPOINT <name>
//
// examples:
//   TABLE ON
//   REPLACE PRICE WITH 10
//   SAVEPOINT first
//   REPLACE PRICE WITH 12
//   ROLLBACK TO first
//   COMMIT
//
// notes:
//   SAVEPOINT without arguments lists the savepoints of the current area.
//   SAVEPOINT needs TABLE ON. It keeps every version of a value from there on
//   (TABLE BUFFER HISTORY ON) until COMMIT or ROLLBACK.
//   A name used again moves to the new point. Upper and lower case are the same.
//   COMMIT, ROLLBACK and closing the table end all savepoints of the area.
//   Not for SQL mode: a SQL transaction has no savepoints yet.
//
// risk:
//   mutates_buffer_state: yes with a name
//   mutates_table_data: no
//
// related:
//   ROLLBACK
//   COMMIT
//   TABLE BUFFER
//

#include <sstream>
#include <string>

#include "cli/command_output.hpp"
#include "cli/table_buffer.hpp"
#include "cli/table_savepoint.hpp"
#include "cli/table_state.hpp"
#include "sqlsel/mode.hpp"
#include "sqlsel_statement.hpp"
#include "workarea_util.hpp"
#include "xbase.hpp"
#include "xbase_error_context.hpp"

namespace {

void refuse(const std::string& why) {
    cli::cmdout::print_line("SAVEPOINT: " + why + ".");
    xbase::error::set_last_error(xbase::error::e_invalid_argument());   // STOP_ON_ERROR sees it
}

void usage() {
    cli::cmdout::print_line(
        "Usage:\n"
        "  SAVEPOINT USAGE\n"
        "  SAVEPOINT                list the savepoints of the current area\n"
        "  SAVEPOINT <name>         mark this point in the waiting changes\n"
        "  ROLLBACK TO <name>       undo what was changed after it\n"
        "Example:\n"
        "  TABLE ON\n"
        "  REPLACE PRICE WITH 10\n"
        "  SAVEPOINT first\n"
        "  REPLACE PRICE WITH 12\n"
        "  ROLLBACK TO first\n"
        "  COMMIT\n"
        "Notes:\n"
        "  - SAVEPOINT needs TABLE ON and saves nothing to the table.\n"
        "  - COMMIT, ROLLBACK and closing the table end the savepoints.");
}

void list(int area0) {
    const auto& savepoints = dottalk::table::get_tb_const(area0).savepoints;
    if (savepoints.empty()) {
        cli::cmdout::print_line("SAVEPOINT: none in this area.");
        return;
    }
    for (const auto& s : savepoints) cli::cmdout::print_line("  " + s.name);
}

} // namespace

void cmd_SAVEPOINT(xbase::DbArea& A, std::istringstream& in) {
    std::string name, extra;
    in >> name >> extra;
    std::string upper = name;
    const bool is_name = dottalk::table::savepoint_name(upper);
    if (name == "?" || upper == "USAGE" || upper == "HELP") { usage(); return; }

    const int area0 = cli::slot_of_area(&A);
    if (area0 < 0) { refuse("the current work area could not be determined"); return; }
    if (name.empty()) { list(area0); return; }
    if (!is_name || !extra.empty()) {
        refuse("give one name of letters, digits and _, as in SAVEPOINT first");
        return;
    }
    if (sqlsel::sql_mode() || sqlsel::transaction_active()) {
        refuse("not for SQL transactions; it works on TABLE ON changes (SET MODE NATIVE)");
        return;
    }

    bool moved = false;
    std::string err;
    if (!dottalk::table::set_savepoint(A, area0, upper, moved, err)) { refuse(err); return; }
    cli::cmdout::print_line("SAVEPOINT " + upper + (moved ? " moved to here." : " set."));
}
