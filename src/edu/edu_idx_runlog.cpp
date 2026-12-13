// @dottalk.file v1
// subsystem: edu
// layer: support
// owns: the IDX run log (IDXRUNS)
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: experimental

// THE IDX RUN LOG: ONE ROW PER IDX ON BUILD.
//
// The lab prints its counters and forgets them. This table keeps them, so a
// student (or a regression) can ask SQLSEL how BUBBLE grows against STD as n
// grows, instead of copying numbers off the screen.
//
// WHERE IT LIVES: <DBF_X64 slot>/edu/IDXRUNS.dbf. It is EDUCATION DATA, not
// engine metadata and not engine state: losing it loses nothing the engine
// needs, so it does not belong under SYS or the metadata roots. The edu/
// folder is gitignored; a run log is per machine.
//
// IT IS NOT AN INDEX FILE. EDU IDX stays memory-only for indexes; this is an
// ordinary x64 table the lab appends to, the same way the group log appends.
//
// A FAILED LOG WRITE NEVER FAILS THE BUILD. The index is already built and
// stored when the row is attempted; the caller reports the miss and moves on.

#include "cli/edu_idx.hpp"

#include "cli/append_fence.hpp"
#include "common/path_state.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"

#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace dottalk::edu_idx {
namespace {

bool g_log_on = true;
std::string g_log_dir;

// Column numbers, in create order. Names are ten bytes or fewer so the x64
// descriptor token equals the logical name.
constexpr int F_RUN_AT    = 1;   // C(20) UTC, YYYY-MM-DDTHH:MM:SSZ
constexpr int F_ALGO      = 2;   // C(16)
constexpr int F_RECS      = 3;   // N(10) n: entries sorted
constexpr int F_COMPARES  = 4;   // N(20)
constexpr int F_SWAPS     = 5;   // N(20)
constexpr int F_MOVES     = 6;   // N(20)
constexpr int F_SORT_US   = 7;   // N(20) sort only
constexpr int F_BUILD_US  = 8;   // N(20) scan + sort + direction
constexpr int F_FIELD     = 9;   // C(32)
constexpr int F_FTYPE     = 10;  // C(1)
constexpr int F_DIRECTION = 11;  // C(4)
constexpr int F_TAG       = 12;  // C(32)
constexpr int F_TBL       = 13;  // C(160) the table the index was built over
constexpr int F_KEYS      = 14;  // C(5)  TYPED or TEXT
// Tree methods (SORT BPTREE, 2026-12-13). Blank for every other method.
constexpr int F_ORDER_N   = 15;  // N(6)  B+tree order (fan-out)
constexpr int F_HEIGHT    = 16;  // N(4)  levels, root to leaves
constexpr int F_NODES     = 17;  // N(12) nodes after the build
constexpr int F_SPLITS    = 18;  // N(12) node splits during the build

std::string stamp_utc() {
    const std::time_t tt = std::time(nullptr);
    std::tm tm_buf{};
#if defined(_WIN32)
    if (gmtime_s(&tm_buf, &tt) != 0) return {};
#else
    if (gmtime_r(&tt, &tm_buf) == nullptr) return {};
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm_buf, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

bool ensure_runlog(const fs::path& path, std::string* err) {
    std::error_code ec;
    if (fs::exists(path, ec)) return true;

    fs::create_directories(path.parent_path(), ec);
    if (ec) {
        if (err) *err = "cannot create " + path.parent_path().string() + ": " + ec.message();
        return false;
    }

    std::vector<xbase::dbf_create::FieldSpec> f;
    auto add = [&](const char* n, char type, std::uint32_t len) {
        xbase::dbf_create::FieldSpec s;
        s.name = n;
        s.type = type;
        s.len = len;
        s.dec = 0;
        f.push_back(s);
    };
    add("RUN_AT", 'C', 20);
    add("ALGO", 'C', 16);
    add("RECS", 'N', 10);
    add("COMPARES", 'N', 20);
    add("SWAPS", 'N', 20);
    add("MOVES", 'N', 20);
    add("SORT_US", 'N', 20);
    add("BUILD_US", 'N', 20);
    add("FIELD", 'C', 32);
    add("FTYPE", 'C', 1);
    add("DIRECTION", 'C', 4);
    add("TAG", 'C', 32);
    add("TBL", 'C', 160);
    add("KEYS", 'C', 5);
    add("ORDER_N", 'N', 6);
    add("HEIGHT", 'N', 4);
    add("NODES", 'N', 12);
    add("SPLITS", 'N', 12);

    std::string cerr;
    if (!xbase::dbf_create::create_dbf(path.string(), f,
                                       xbase::dbf_create::Flavor::X64, cerr)) {
        if (err) *err = "cannot create the IDX run log: " + cerr;
        return false;
    }
    return true;
}

} // namespace

bool run_log_enabled() { return g_log_on; }
void set_run_log_enabled(bool on) { g_log_on = on; }
std::string run_log_dir() { return g_log_dir; }
void set_run_log_dir(const std::string& dir) { g_log_dir = dir; }

std::string run_log_path() {
    if (!g_log_dir.empty()) return (fs::path(g_log_dir) / "IDXRUNS.dbf").string();
    fs::path x64;
    try { x64 = dottalk::paths::get_slot(dottalk::paths::Slot::DBF_X64); }
    catch (...) { return {}; }
    if (x64.empty()) return {};
    return (x64 / "edu" / "IDXRUNS.dbf").string();
}

bool append_run_log(const MemoryIndex& idx, const std::string& table, std::string* err) {
    const std::string p = run_log_path();
    if (p.empty()) {
        if (err) *err = "the DBF_X64 path slot is not set";
        return false;
    }
    if (!ensure_runlog(fs::path(p), err)) return false;

    xbase::DbArea a;
    try { a.open(p); }
    catch (const std::exception& e) {
        if (err) *err = std::string("cannot open the IDX run log: ") + e.what();
        return false;
    }
    catch (...) {
        if (err) *err = "cannot open the IDX run log";
        return false;
    }
    if (!a.isOpen()) {
        if (err) *err = "the IDX run log would not open";
        return false;
    }

    cli::fence::TableFence fence(a);
    if (!fence.ready) {
        if (err) *err = "IDX run log locked (" + fence.error + ")";
        a.close();
        return false;
    }

    const auto& st = idx.build.sort;
    bool ok = cli::fence::append_fenced(a) != 0 && a.readCurrent();
    if (ok) {
        ok = a.set(F_RUN_AT, stamp_utc())
          && a.set(F_ALGO, to_string(idx.sort_algo))
          && a.set(F_RECS, std::to_string(idx.build.records_indexed))
          && a.set(F_COMPARES, std::to_string(st.comparisons))
          && a.set(F_SWAPS, std::to_string(st.swaps))
          && a.set(F_MOVES, std::to_string(st.moves))
          && a.set(F_SORT_US, std::to_string(st.elapsed_us))
          && a.set(F_BUILD_US, std::to_string(idx.build.elapsed_us))
          && a.set(F_FIELD, idx.expr)
          && a.set(F_FTYPE, std::string(1, idx.ftype ? idx.ftype : ' '))
          && a.set(F_DIRECTION, to_string(idx.direction))
          && a.set(F_TAG, idx.tag)
          && a.set(F_TBL, table);
        // A log created before KEYS existed (the first hour of 2026-12-08)
        // has 13 columns; write what it has rather than refuse the row.
        if (ok && a.fieldCount() >= F_KEYS) ok = a.set(F_KEYS, to_string(idx.key_mode));
        // A log created before the tree columns (before 2026-12-13) has 14;
        // it keeps working and simply carries no tree numbers. Rename it to
        // get the new columns: the lab never rewrites a student's log.
        if (ok && st.tree_order > 0 && a.fieldCount() >= F_SPLITS) {
            ok = a.set(F_ORDER_N, std::to_string(st.tree_order))
              && a.set(F_HEIGHT, std::to_string(st.tree_height))
              && a.set(F_NODES, std::to_string(st.tree_nodes))
              && a.set(F_SPLITS, std::to_string(st.tree_splits));
        }
    }
    if (ok) ok = a.writeCurrent();
    a.close();

    if (!ok && err) *err = "the IDX run log row did not write";
    return ok;
}

} // namespace dottalk::edu_idx
