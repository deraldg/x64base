// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: cli::bulk::RowSource, the one block reader for multi-row scans
// project: project.x64base.runtime
// lane: OI-088 bulk-write lane (PR 3b)
// owner: member.derald
// status: supported

#pragma once

// THE READ HALF OF THE BULK LAYER (bulk-write lane, owner rulings B-a..B-g,
// 2026-12-14 PT). cli/bulk_rows.hpp is the one row WRITER; this is the one
// row READER for commands that walk a whole table in physical order.
//
// WHY. gotoRec64() is one seek plus one small read plus a full field decode
// per row. A sequential scan does not need any of the three: RowSource reads
// a block of consecutive records in ONE stream read (DbArea::readRecordBlock,
// 4 MiB by default) and loads each record from that block with
// DbArea::loadRecordRaw. Measured by the TPC-H thread on Windows, SF1
// lineitem: the read pass this replaces was 89 s.
//
// THE RAW CONTRACT IS THE CALLER'S, NOT A DETAIL. After next() the deleted
// flag and the record buffer are fresh, but get() and the decoded fields are
// NOT: read values only with decodeFieldFromBuffer() / fieldNumFromBuffer().
// finish() (also run by the destructor) ends on a FULL read of the last row
// visited, so the area is left exactly as a gotoRec64() loop would leave it
// and a later get() cannot see stale values.
//
// ONE SWITCH. DOTTALK_BULK=0 (or the caller's legacy switch, e.g.
// DOTTALK_BUILDLMDB_BULK=0) reads row by row through gotoRec64Raw instead,
// same contract, so a measurement can compare the two paths in one build.
//
// NOT FOR: a scan in index order, a scan that writes the rows it reads, or a
// filtered scan (SET FILTER / SET DELETED need the decoded row; ask
// filter::view_is_filtered() first and keep the per-row path when it is true).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "xbase.hpp"
#include "cli/bulk_rows.hpp"   // cli::bulk::enabled

namespace cli::bulk {

class RowSource {
public:
    static constexpr std::size_t kDefaultBlockBytes = 4u * 1024u * 1024u;

    explicit RowSource(xbase::DbArea& area,
                       const char* legacy_switch = nullptr,
                       std::size_t block_bytes = kDefaultBlockBytes)
        : _area(&area),
          _total(area.isOpen() ? area.recCount64() : 0),
          _rec_len(area.isOpen() ? static_cast<std::size_t>(area.recLength64()) : 0),
          _blocked(enabled(legacy_switch))
    {
        if (_rec_len > 0) {
            _per_block = block_bytes / _rec_len;
            if (_per_block == 0) _per_block = 1;
        }
    }

    ~RowSource() { finish(); }

    RowSource(const RowSource&)            = delete;
    RowSource& operator=(const RowSource&) = delete;

    // Advance to the next record in physical order. False at the end or on a
    // read failure (failed() tells them apart). With skip_unreadable(true) a
    // record that cannot be read is passed over instead (a failed block read
    // falls back to one raw read of that record), as a gotoRec64Raw loop that
    // skips failures would; next() then fails only at the end.
    bool next() {
        while (!_failed && !_done) {
            const std::uint64_t rn = _last + 1;
            if (rn > _total || _rec_len == 0) { _done = true; return false; }
            bool ok = false;
            if (_blocked) {
                if (_pos >= _have) {
                    const std::size_t want = static_cast<std::size_t>(
                        std::min<std::uint64_t>(_per_block, _total - rn + 1));
                    if (_skip) {
                        try { _have = _area->readRecordBlock(rn, want, _buf); } catch (...) { _have = 0; }
                    } else {
                        _have = _area->readRecordBlock(rn, want, _buf);   // a throw reaches the caller, as before
                    }
                    _pos = 0;
                    _first = rn;
                }
                if (_have == 0) {
                    if (!_skip) { _failed = true; return false; }
                    try { ok = _area->gotoRec64Raw(rn); } catch (...) { ok = false; }
                } else {
                    const char* bytes = _buf.data() + (rn - _first) * _rec_len;
                    ok = _area->loadRecordRaw(rn, bytes, _rec_len);
                    ++_pos;
                }
            } else if (_skip) {
                try { ok = _area->gotoRec64Raw(rn); } catch (...) { ok = false; }
            } else {
                ok = _area->gotoRec64Raw(rn);
            }
            if (ok) { _last = rn; _visited = rn; return true; }
            if (!_skip) { _failed = true; return false; }
            _last = rn;   // passed over: move on
        }
        return false;
    }

    void skip_unreadable(bool on) noexcept { _skip = on; }

    // Columnar C2a: continue so that the next next() visits record `rn`
    // (records before it are passed over, unread). Only forward; a target at
    // or before the last record visited does nothing.
    void skip_to(std::uint64_t rn) noexcept {
        if (rn <= _last + 1) return;
        _last = rn - 1;
        _pos = _have;            // drop the rest of the current block
    }

    std::uint64_t recno() const noexcept { return _visited; }
    bool deleted() const { return _area->isDeleted(); }
    bool failed() const noexcept { return _failed; }
    bool blocked() const noexcept { return _blocked; }
    const char* path_name() const noexcept { return _blocked ? "block" : "per-row"; }

    // Leave the area as a gotoRec64() loop would: fully decoded on the last
    // row visited. Idempotent.
    void finish() {
        if (_finished) return;
        _finished = true;
        if (_visited > 0) {
            try { (void)_area->gotoRec64(_visited); } catch (...) {}
        }
    }

private:
    xbase::DbArea* _area;
    std::uint64_t _total = 0;
    std::size_t _rec_len = 0;
    bool _blocked = true;
    std::size_t _per_block = 1;
    std::vector<char> _buf;
    std::size_t _have = 0;
    std::size_t _pos = 0;
    std::uint64_t _first = 0;
    std::uint64_t _last = 0;      // last record tried
    std::uint64_t _visited = 0;   // last record actually loaded
    bool _skip = false;
    bool _done = false;
    bool _failed = false;
    bool _finished = false;
};

} // namespace cli::bulk
