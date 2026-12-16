// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: the RAII guard around DbArea's bulk append
// project: project.x64base.runtime
// lane: OI-088
// owner: member.derald
// status: supported
#pragma once

// BULK APPEND SCOPE (bulk-write lane, owner ruling B-a, 2026-12-14 PT).
//
// DbArea::bulkAppendBegin() leaves the area in a bulk state that only
// bulkAppendEnd() clears, and End is also what writes the last chunk. A caller
// that returns early or throws between the two leaves the area bulk-active and
// the staged rows unwritten. This guard owns that pairing: construct it, stage
// and commit rows through the area as before, then call end() to learn whether
// the last chunk landed. If end() is never called, the destructor calls it.
//
// What a destructor end() means: every row committed so far is written, the
// same rows an explicit end() would write. A caller that must NOT keep those
// rows on an error path has to say so itself; the bulk append has no rollback,
// and neither has the per-row path it replaces.
//
//   xbase::BulkAppendScope bulk(area);
//   if (!bulk.ok()) { ...refuse, nothing written... }
//   for (row : rows) {
//       if (!area.bulkAppendStageRow()) return fail();
//       area.set(...); area.setFieldNull(...);
//       if (!area.bulkAppendCommitRow(row.deleted)) return fail();
//   }
//   if (!bulk.end()) return fail();
//
// Header only on purpose: it adds no state to DbArea and no symbol to xbase.

#include "xbase.hpp"

#include <cstddef>

namespace xbase {

class BulkAppendScope {
public:
    explicit BulkAppendScope(DbArea& area, std::size_t chunk_bytes = 0)
        : _area(&area), _began(area.bulkAppendBegin(chunk_bytes)) {}

    BulkAppendScope(const BulkAppendScope&) = delete;
    BulkAppendScope& operator=(const BulkAppendScope&) = delete;

    ~BulkAppendScope() {
        if (_began && !_ended) {
            try { (void)_area->bulkAppendEnd(); } catch (...) {}
        }
    }

    // False when Begin refused (read-only table, or a bulk append already
    // active on this area). Nothing has been written in that case.
    bool ok() const noexcept { return _began; }

    // Write the last chunk and leave the bulk state. Returns what
    // bulkAppendEnd() returns; a second call returns the first answer.
    bool end() {
        if (!_began) return false;
        if (!_ended) {
            _ended = true;
            _end_ok = _area->bulkAppendEnd();
        }
        return _end_ok;
    }

private:
    DbArea* _area;
    bool _began = false;
    bool _ended = false;
    bool _end_ok = false;
};

} // namespace xbase
