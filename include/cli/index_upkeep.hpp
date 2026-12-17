// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: index upkeep without an active order
// project: project.x64base.runtime
// lane: AIF-120
// owner: member.derald
// status: supported
//
// A TABLE'S OWN INDEX IS KEPT CURRENT WHETHER OR NOT AN ORDER IS SET
// (owner ruling 2026-12-17 PT, "we have to fix them now").
//
// Before this, the engine maintained an index only while it was the
// controlling order. SET ORDER TO 0, USE ... NOINDEX, and a frontend that
// opened a table without USE all closed or never opened the index, so a
// REPLACE, a buffered COMMIT or an APPEND left the CDX/CNX answering SEEK
// with the old key and no message. Measured on Cascade 2026-12-17 PT.
//
// Prior art: Visual FoxPro and dBASE keep the structural CDX (dBASE: the
// production MDX) open and maintained on every write; the order only picks
// the walk. In this tree, the ODBC session (src/session/session.cpp,
// Session::attach_indexes, WM-8b/WM-14) already opens the bound index for
// maintenance with no tag. This is the same step for the CLI and its hosts.
//
// attach_for_upkeep() opens the index USE would auto-attach (same
// candidates), with no active tag and WITHOUT setting an order, so the walk
// stays physical. It never creates an LMDB env or a .meta sidecar: a CDX
// whose env is missing is reported, not built (BUILDLMDB builds it from the
// current rows, so nothing is lost by writing past it).

#pragma once

#include <string>

namespace xbase { class DbArea; }

namespace cli::index_upkeep {

enum class State {
    None,        // the table has no index of its own (or no index support)
    Attached,    // open for upkeep (or already open)
    Failed       // an index exists and could not be opened; err says why
};

struct Result {
    State       state = State::None;
    std::string file;      // the index file name, for messages
    std::string err;
};

Result attach_for_upkeep(xbase::DbArea& area);

// Print the one line a caller owes the user for a result: nothing for None or
// Attached, the "will not be updated" warning for Failed.
void report(const Result& r);

} // namespace cli::index_upkeep
