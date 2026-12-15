// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns: LMDB map growth on the per-row write path (OI-076)
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

// include/xindex/lmdb_map_growth.hpp
//
// OI-076 (owner design 2026-12-09, "2 ok"; build card 2026-12-15 PT "Go, as
// planned"). An LMDB environment has a fixed map size. BUILDLMDB sizes the map
// from the rows it writes and doubles it on a full map (PR 233), but the
// per-row write path (APPEND, IMPORT, REPLACE, COMMIT keeping a tag current)
// failed the write with MDB_MAP_FULL and no warning. Shared by the CDX and the
// single-tag LMDB backends:
//
//   lmdb_grow_map       on MDB_MAP_FULL the caller has already aborted its
//                       write transaction; double the map (legal with no txn
//                       open in this process), say so in one line, and the
//                       caller retries once. A second full map refuses.
//   lmdb_begin_txn      begin a txn; on MDB_MAP_RESIZED (another process grew
//                       the map) adopt the new size (mdb_env_set_mapsize 0)
//                       and begin again.
//   lmdb_capacity_check after a committed write: warn once per environment
//                       per process when the used pages pass 80% of the map.
#pragma once

// Same guard as xindex/cdx_backend.hpp: a lmdb.h on the include path is not
// enough (a system liblmdb-dev on Linux, vcpkg on Windows); the build must
// also have asked for LMDB. Without DOTTALK_WITH_INDEX, cdx_backend.hpp
// declares its own MDB_val and a second definition here does not compile
// (measured: Linux nolmdb ODBC build with liblmdb-dev installed, AIF-203 L3).
#if defined(__has_include)
#  if DOTTALK_WITH_INDEX && __has_include(<lmdb.h>)
#    include <lmdb.h>
#    define XINDEX_LMDB_GROWTH 1
#  endif
#endif

#ifdef XINDEX_LMDB_GROWTH

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>

namespace xindex {

// MDB_MAP_FULL as its own type, so a write path can retry it and every other
// LMDB error keeps propagating as before (it is still a std::runtime_error).
struct LmdbMapFull : std::runtime_error {
    using std::runtime_error::runtime_error;
};

namespace lmdbgrowth {
// The map never grows past this in one step on its own (64 GiB): a bigger
// index is a BUILDLMDB MAPSIZE decision, not a silent one.
constexpr std::uint64_t kMaxAutoMap = 64ull * 1024ull * 1024ull * 1024ull;

inline std::string mib(std::uint64_t bytes) {
    return std::to_string((bytes + (1024ull * 1024ull) - 1) / (1024ull * 1024ull)) + " MiB";
}

inline std::set<std::string>& warned_envs() {
    static std::set<std::string> s;
    return s;
}
inline std::mutex& warned_mutex() {
    static std::mutex m;
    return m;
}
} // namespace lmdbgrowth

inline bool lmdb_grow_map(MDB_env* env, const char* op, const std::string& label) {
    if (!env) return false;
    MDB_envinfo info{};
    if (mdb_env_info(env, &info) != MDB_SUCCESS) return false;
    const std::uint64_t old_size = static_cast<std::uint64_t>(info.me_mapsize);
    const std::uint64_t new_size = old_size * 2;
    if (old_size == 0 || new_size > lmdbgrowth::kMaxAutoMap) {
        std::cout << "LMDB: index map full during " << op << " (" << label << ", "
                  << lmdbgrowth::mib(old_size) << "); not growing past "
                  << lmdbgrowth::mib(lmdbgrowth::kMaxAutoMap)
                  << " on its own. Rebuild with BUILDLMDB MAPSIZE <size> YES.\n";
        return false;
    }
    if (mdb_env_set_mapsize(env, static_cast<size_t>(new_size)) != MDB_SUCCESS) return false;
    std::cout << "LMDB: index map full during " << op << " (" << label << "); grown "
              << lmdbgrowth::mib(old_size) << " -> " << lmdbgrowth::mib(new_size) << ".\n";
    {
        // A grown map earns a fresh 80% warning.
        std::lock_guard<std::mutex> lock(lmdbgrowth::warned_mutex());
        lmdbgrowth::warned_envs().erase(label);
    }
    return true;
}

inline int lmdb_begin_txn(MDB_env* env, unsigned int flags, MDB_txn** out) {
    int rc = mdb_txn_begin(env, nullptr, flags, out);
    if (rc == MDB_MAP_RESIZED) {
        // Another process grew the map: adopt the size it persisted.
        if (mdb_env_set_mapsize(env, 0) == MDB_SUCCESS)
            rc = mdb_txn_begin(env, nullptr, flags, out);
    }
    return rc;
}

inline void lmdb_capacity_check(MDB_env* env, const std::string& label) {
    if (!env) return;
    MDB_envinfo info{};
    MDB_stat st{};
    if (mdb_env_info(env, &info) != MDB_SUCCESS || mdb_env_stat(env, &st) != MDB_SUCCESS) return;
    const std::uint64_t map = static_cast<std::uint64_t>(info.me_mapsize);
    const std::uint64_t used = (static_cast<std::uint64_t>(info.me_last_pgno) + 1) *
                               static_cast<std::uint64_t>(st.ms_psize);
    if (map == 0 || used * 10 < map * 8) return;
    {
        std::lock_guard<std::mutex> lock(lmdbgrowth::warned_mutex());
        if (!lmdbgrowth::warned_envs().insert(label).second) return;
    }
    std::cout << "LMDB: index map " << (used * 100 / map) << "% used (" << label << ", "
              << lmdbgrowth::mib(used) << " of " << lmdbgrowth::mib(map)
              << "); it doubles on its own when full, or rebuild with BUILDLMDB MAPSIZE <size> YES.\n";
}

} // namespace xindex

#endif // XINDEX_LMDB_GROWTH
