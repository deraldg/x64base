// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported
// include/cli/memo_store_carry.hpp
//
// THE MEMO STORE TRAVELS WITH THE TABLE (owner "yes", 2026-12-08).
//
// A memo cell holds a slot -- an x64 object id / MemoRef token, or a
// FoxPro/dBASE block pointer -- and the text lives in the store beside the
// table (.dtx, .fpt or .dbt). Until 2026-12-08 plain COPY TO, COPY TO AS X64
// and SORT TO copied the slots and not the store; USE then auto-created an
// EMPTY .dtx for the copy (OI-062) and every memo read blank, with no warning
// (measured, Windows, sandbox: docs/maintenance/TABLE_FILE_SET_BOM_SCOPING_V1.md,
// M2, M4, M5). The slots are copied verbatim, so the store is copied
// verbatim and every id still resolves. A copy that keeps only some rows
// (SORT FOR / UNIQUE) carries objects no row addresses; that is dead space,
// which MEMO GC reclaims, never lost text.
//
// One consumer list: cmd_copy.cpp (COPY TO, COPY TO AS X64) and cmd_sort.cpp
// (SORT TO). Header-only so those two targets cannot disagree, the same
// reason table_companions.hpp gives. The registry this belongs in is
// proposed in TABLE_FILE_SET_BOM_SCOPING_V1.md section 6.
#pragma once

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "xbase.hpp"
#include "memo/memo_auto.hpp"     // cli_memo::memo_backend_for
#include "memo/memo_backend.hpp"  // IMemoBackend::flush / path

namespace dottalk::tablefiles {

// Copy every memo store of `src` to sit beside `dst_dbf` under the
// destination's stem, replacing any store already there (the caller has just
// written that table, so an existing store is either one create_dbf made or
// a stale one from an earlier table of that name). An attached x64 store is
// flushed first: its writes may still be buffered in this process.
//
// Returns true when there was nothing to carry. Returns false, with `err`
// set, only when a store EXISTS and could not be flushed or copied.
// `carried`, if given, receives the destination file names, comma-separated.
inline bool carry_memo_store(xbase::DbArea& src,
                             const std::filesystem::path& dst_dbf,
                             std::string& err,
                             std::string* carried = nullptr)
{
    namespace fs = std::filesystem;
    const fs::path srcp(src.filename());
    std::vector<fs::path> stores;

    if (auto* ms = cli_memo::memo_backend_for(src); ms && ms->is_open()) {
        if (!ms->flush().ok) {
            err = "cannot flush the memo store " + ms->path();
            return false;
        }
        if (!ms->path().empty()) stores.emplace_back(ms->path());
    }
    for (const char* ext : { ".dtx", ".fpt", ".dbt" }) {
        const fs::path p = srcp.parent_path() / (srcp.stem().string() + ext);
        std::error_code ec;
        if (!fs::is_regular_file(p, ec) || ec) continue;
        bool dup = false;
        for (const auto& s : stores) {
            std::error_code eq;
            if (fs::equivalent(s, p, eq) && !eq) { dup = true; break; }
        }
        if (!dup) stores.push_back(p);
    }

    for (const auto& s : stores) {
        std::error_code ec;
        if (!fs::is_regular_file(s, ec) || ec) continue;
        const fs::path d = dst_dbf.parent_path() /
                           (dst_dbf.stem().string() + s.extension().string());
        if (fs::equivalent(s, d, ec) && !ec) continue;   // same file: nothing to do
        ec.clear();
        if (!fs::copy_file(s, d, fs::copy_options::overwrite_existing, ec) || ec) {
            err = "the memo store did not travel: " + s.string() + " -> " + d.string() +
                  (ec ? " (" + ec.message() + ")" : std::string());
            return false;
        }
        if (carried) {
            if (!carried->empty()) *carried += ", ";
            *carried += d.filename().string();
        }
    }
    return true;
}

} // namespace dottalk::tablefiles
