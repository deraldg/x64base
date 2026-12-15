#pragma once
// @dottalk.file v1
// subsystem: cli
// layer: support
// owns: the one row writer every multi-row command uses (bulk-write lane)
// project: project.x64base.runtime
// lane: OI-088
// owner: member.derald
// status: supported
//
// ONE WAY TO WRITE MANY ROWS (bulk-write lane, owner rulings B-a..B-g,
// 2026-12-14 PT; plan: "One bulk-write layer for every multi-row writer").
//
// WHY. OI-088 made IMPORTSQL fast by appending through DbArea's bulk append
// instead of appendBlank() + writeCurrent() per row (about eight seeks, writes
// and flushes a row, measured 0.8 ms a row on Windows). A dozen other commands
// still wrote rows the slow way, each with its own loop. The owner's rule of
// 2026-09-19 (append_fence.hpp) is "one common function for increasing the
// record count"; appendBlank() is that function for one row, and RowSink is
// its batch twin for many. Every multi-row writer goes through here, so the
// choice between the bulk path and the per-row path, the switch that turns
// bulk off, and the identity proof live in ONE place.
//
// SHAPE. A caller stages a row, sets its fields, and commits it:
//
//   cli::bulk::RowSink sink(area, opts);
//   if (!sink.ok()) ...                       // refused before anything was written
//   for (each row) {
//       if (!sink.stage()) ...                // a blank new row
//       sink.set(f1, value) / sink.set_null(f1)
//       if (!sink.commit(deleted)) ...        // bulk: buffered; per-row: written now
//   }
//   if (!sink.finish()) ...                   // bulk: the last chunk
//
// THE TWO PATHS WRITE THE SAME BYTES. The bulk path stages each row from the
// blank bytes appendBlank() writes and encodes it with storeFieldsToBuffer(),
// the encoder writeCurrent() uses; the delete flag goes in the same byte
// deleteCurrent() writes (dottalkpp_bulk_append_identical_test).
//
// WHEN THE SINK STAYS PER-ROW (why_per_row() names the reason):
//   - DOTTALK_BULK=0, or the caller's legacy switch (DOTTALK_IMPORTSQL_BULK=0):
//     the opt-out, and how the identity of the two paths is checked on whole runs;
//   - an index manager is attached and the caller did not take over the index
//     catch-up (the per-row path puts each row's keys into the attached tags);
//   - the table has a memo/General/Picture/blob field and the caller will write
//     new memo PAYLOADS (copying a memo SLOT as field bytes is fine either way);
//   - the caller forced it (Options::force_per_row, with its own reason).
//
// THE FENCE. By default the sink takes none: callers that need one already hold
// it, and a brand-new target table needs none. Options::take_fence holds ONE
// cli::fence::TableFence for the whole batch (borrowed when the caller already
// holds the lock), for writers that used to take append_fenced() per row.
//
// WHAT IT DOES NOT DO: mint keys, run triggers or rules, or validate values.
// Callers keep their own all-or-nothing validation pass.

#include "cli/append_fence.hpp"
#include "xbase.hpp"
#include "xbase/bulk_append_scope.hpp"
#include "xbase/index_hooks.hpp"

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>

namespace cli::bulk {

// The one switch (ruling B-f): DOTTALK_BULK=0 turns the bulk path off for every
// writer. A caller may pass the name of the switch it used before, which keeps
// working as an alias.
inline bool switch_off(const char* name) {
    if (name == nullptr) return false;
    const char* v = std::getenv(name);
    return v != nullptr && std::string(v) == "0";
}

inline bool enabled(const char* legacy_switch = nullptr) {
    return !switch_off("DOTTALK_BULK") && !switch_off(legacy_switch);
}

inline bool has_memo_like_field(const xbase::DbArea& area) {
    for (const xbase::FieldDef& fd : area.fields()) {
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));
        if (t == 'M' || t == 'G' || t == 'P' || t == 'W') return true;
    }
    return false;
}

struct Options {
    // Bulk chunk size in bytes; 0 = the engine default (4 MiB).
    std::size_t chunk_bytes = 0;
    // The caller's own former switch, honoured as an alias of DOTTALK_BULK.
    const char* legacy_switch = nullptr;
    // True when the caller writes new memo payloads (memo_field_store) rather
    // than copying memo slots as bytes. Until PR 4 such a caller stays per-row.
    bool writes_memo_payloads = false;
    // Hold one table fence for the whole batch (see THE FENCE above).
    bool take_fence = false;
    // Force the per-row path, with the reason why_per_row() reports.
    bool force_per_row = false;
    std::string force_reason;
    // Per-row path only: how to add the blank row. Default appendBlank().
    // IMPORTSQL passes its minting append (dottalk_append_blank_raw_locked).
    std::function<bool(xbase::DbArea&)> per_row_append;
    // Per-row path only: run after each row is written, e.g. to put the row's
    // keys into attached tags. Returning false counts a miss (index_misses()).
    std::function<bool(xbase::DbArea&)> per_row_after_write;
};

enum class Path { Bulk, PerRow };

class RowSink {
public:
    RowSink(xbase::DbArea& area, Options opts)
        : _area(&area), _opts(std::move(opts)) {
        if (_opts.take_fence) {
            _fence = std::make_unique<cli::fence::TableFence>(area);
            if (!_fence->ready) {
                _fence_error = _fence->error.empty() ? std::string("table locked") : _fence->error;
                _path = Path::PerRow;
                _why = "table fence refused: " + _fence_error;
                _ok = false;
                return;
            }
        }
        decide_();
        if (_path == Path::Bulk) {
            _scope = std::make_unique<xbase::BulkAppendScope>(area, _opts.chunk_bytes);
            _ok = _scope->ok();
        } else {
            _ok = area.isOpen();
        }
    }

    RowSink(const RowSink&) = delete;
    RowSink& operator=(const RowSink&) = delete;

    // False: nothing was written and nothing may be.
    bool ok() const noexcept { return _ok; }
    Path path() const noexcept { return _path; }
    const char* path_name() const noexcept { return _path == Path::Bulk ? "bulk" : "per-row"; }
    // Empty on the bulk path.
    const std::string& why_per_row() const noexcept { return _why; }
    // Set when take_fence was asked for and the lock was refused.
    const std::string& fence_error() const noexcept { return _fence_error; }

    // A blank new row: the state appendBlank() + readCurrent() leaves.
    bool stage() {
        if (!_ok) return false;
        if (_path == Path::Bulk) return _area->bulkAppendStageRow();
        // appendBlank() ends in gotoRec64() -> readCurrent(), so the new row is
        // already loaded; a caller's append must leave it loaded the same way.
        return _opts.per_row_append ? _opts.per_row_append(*_area) : _area->appendBlank();
    }

    bool set(int field1, const std::string& value) { return _area->set(field1, value); }
    bool set_null(int field1) { return _area->setFieldNull(field1, true); }

    // Land the staged row. Bulk: into the chunk (written when the chunk fills
    // and at finish()). Per-row: writeCurrent(), then deleteCurrent() when
    // deleted, then the caller's after-write hook.
    bool commit(bool deleted = false) {
        if (!_ok) return false;
        if (_path == Path::Bulk) {
            if (!_area->bulkAppendCommitRow(deleted)) return false;
            ++_rows;
            return true;
        }
        if (!_area->writeCurrent()) return false;
        if (deleted && !_area->deleteCurrent()) return false;
        ++_rows;
        if (_opts.per_row_after_write && !_opts.per_row_after_write(*_area)) ++_index_misses;
        return true;
    }

    // Bulk: write the last chunk and leave the bulk state. Per-row: nothing to
    // do. Safe to call twice; the destructor calls it if the caller did not.
    bool finish() {
        if (_path == Path::Bulk && _scope) return _scope->end();
        return _ok;
    }

    // Rows committed (bulk: including rows still in the unwritten chunk).
    std::uint64_t rows() const noexcept { return _rows; }
    std::uint64_t index_misses() const noexcept { return _index_misses; }

private:
    void decide_() {
        _path = Path::Bulk;
        auto per_row = [&](std::string why) {
            _path = Path::PerRow;
            _why = std::move(why);
        };
        if (!enabled(_opts.legacy_switch)) {
            per_row(std::string("bulk switched off (DOTTALK_BULK=0") +
                    (_opts.legacy_switch ? std::string(" or ") + _opts.legacy_switch + "=0" : "") + ")");
            return;
        }
        if (_opts.force_per_row) {
            per_row(_opts.force_reason.empty() ? "caller asked for the per-row path" : _opts.force_reason);
            return;
        }
        if (_opts.writes_memo_payloads && has_memo_like_field(*_area)) {
            per_row("the table has a memo field and this command writes memo text");
            return;
        }
        bool indexed = true;
        try { indexed = static_cast<bool>(xbase::index_hooks::capture(*_area)); }
        catch (...) { indexed = true; }
        if (indexed) {
            per_row("an index is attached, and the per-row path keeps it current");
            return;
        }
    }

    xbase::DbArea* _area;
    Options _opts;
    // Declared before _scope so it is destroyed after it: the last chunk is
    // written while the fence is still held.
    std::unique_ptr<cli::fence::TableFence> _fence;
    std::string _fence_error;
    Path _path = Path::PerRow;
    std::string _why;
    bool _ok = false;
    std::unique_ptr<xbase::BulkAppendScope> _scope;
    std::uint64_t _rows = 0;
    std::uint64_t _index_misses = 0;
};

} // namespace cli::bulk
