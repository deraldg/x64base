// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported
// include/cli/import_index.hpp
//
// INDEX MAINTENANCE FOR A ROW A BULK IMPORT JUST APPENDED (2026-12-08).
//
// IMPORT and IMPORTSQL FILE append through the RAW path (append_fenced /
// dottalk_append_blank_raw_locked), which skips inline index maintenance, then
// write the row with set() + writeCurrent(), which does not run the index
// hooks either. Measured 2026-12-08 on an X64 table with a CDX tag attached:
// after IMPORT of 2 rows and IMPORTSQL of 2 more, COUNT under the order said 2
// while RECCOUNT() said 6 and SEEK found none of the imported keys; APPEND
// BLANK + REPLACE (replaceFieldEnveloped_, which runs the hooks) stayed right.
// In the Chinook import that became a SQLSEL CDX-seek join answering from a
// stale index without a word.
//
// The fix is the one COMMIT uses for a row it inserts (table_commit_core.cpp
// apply_one_recno): no pre-image, capture the post-image after the write, and
// apply_replace(empty, after) inserts the row's key into every field-backed
// tag of every attached container. When no index is attached the hooks are a
// no-op and this returns true.
#pragma once

#include <cstdint>

#include "xbase.hpp"
#include "xbase/index_hooks.hpp"

namespace cli::importidx {

// True when every attached tag took the new row's keys (or nothing is
// attached). False means the row is on disk and the index is NOT current; the
// caller must say so and mark the order stale.
inline bool index_appended_row(xbase::DbArea& a)
{
    try {
        (void)a.readCurrent();
        const xbase::index_hooks::Snapshot none;
        const auto after = xbase::index_hooks::capture(a);
        return xbase::index_hooks::apply_replace(a, none, after, a.recno64());
    } catch (...) {
        return false;
    }
}

} // namespace cli::importidx
