// @dottalk.file v1
// subsystem: xindex
// layer: helper
// owns: LMDB index backend; the map grows on the write path (OI-076)
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/xindex/lmdb_backend.cpp
#include "xindex/lmdb_backend.hpp"
#include "xindex/lmdb_key.hpp"   // KEY_FORMAT 3 recno encoding
#include "xindex/lmdb_map_growth.hpp"   // OI-076 map growth

#include <lmdb.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace xindex {

LmdbBackend::LmdbBackend() = default;

LmdbBackend::~LmdbBackend() {
    close();
}

// ---------------- helpers ----------------------------------------------------

// The duplicate value is the record number, 8 bytes BIG-endian (the KEY_FORMAT 3
// encoding, xindex/lmdb_key.hpp). This used to memcpy a host uint64: host byte
// order, so a file written here was misread on the other byte order, and on
// x86 the DUPSORT duplicates (compared as bytes) came back 256 before 1.
// AIF-186, 2026-12-09.
std::vector<std::uint8_t> LmdbBackend::pack_recno(RecNo rec) {
    std::vector<std::uint8_t> bytes(lmdbkey::kRecnoLen);
    lmdbkey::encode_recno(static_cast<std::uint64_t>(rec), bytes.data());
    return bytes;
}

RecNo LmdbBackend::unpack_recno(const void* p, std::size_t n) {
    if (!p || n != lmdbkey::kRecnoLen) return static_cast<RecNo>(0);
    std::uint64_t v = 0;
    (void)lmdbkey::decode_recno(p, n, v);
    return static_cast<RecNo>(v);
}

void LmdbBackend::throw_on_mdb_err(int rc, const char* what) {
    if (rc != MDB_SUCCESS) {
        const char* msg = mdb_strerror(rc);
        if (rc == MDB_MAP_FULL)
            throw LmdbMapFull(std::string(what) + ": " + (msg ? msg : "LMDB error"));
        throw std::runtime_error(std::string(what) + ": " + (msg ? msg : "LMDB error"));
    }
}

void LmdbBackend::ensure_opened_() const {
    if (!opened_ || !env_) {
        throw std::runtime_error("LMDB backend not open");
    }
}

void LmdbBackend::open_db_(MDB_txn* txn) {
    // unnamed DB; duplicates enabled; fixed-size dup values
    int rc = mdb_dbi_open(
        txn,
        nullptr,
        MDB_CREATE | MDB_DUPSORT | MDB_DUPFIXED,
        reinterpret_cast<MDB_dbi*>(&dbi_));
    throw_on_mdb_err(rc, "mdb_dbi_open");
}

// ---------------- lifecycle -------------------------------------------------

bool LmdbBackend::open(const std::string& path) {
    if (opened_) close();

    path_ = path;

    int rc = mdb_env_create(reinterpret_cast<MDB_env**>(&env_));
    if (rc != MDB_SUCCESS || !env_) return false;

    // ADOPT THE PERSISTED MAPSIZE -- do not assert one here. (AIF-065)
    //
    // Was:
    //     // Reasonable defaults; adjust later via config if desired.
    //     mdb_env_set_mapsize(env_, 1024ULL * 1024ULL * 1024ULL); // 1 GiB
    //
    // That comment is the whole defect in one line. It was written as a
    // placeholder, "later" never came, and meanwhile BUILDLMDB grew a six-rung
    // size ladder that this placeholder silently overrode on every attach.
    // Five of the six rungs were lies; HUGE appeared to work only because it
    // happens to equal the constant asserted here.
    //
    // Zero is the documented "adopt the persisted size" argument. Deleting the
    // call instead would fall back to LMDB's 10 MiB default and break every
    // index in the tree -- see the fuller note at the sibling site in
    // src/xindex/cdx_backend.cpp, which is the primary path because CDX builds
    // the index containers.
    (void)mdb_env_set_mapsize(env_, 0);
    (void)mdb_env_set_maxdbs(env_, 128);

    // On Windows/MSVC shells that reuse threads, MDB_NOTLS prevents reader slot reuse issues.
    const unsigned int flags = MDB_NOTLS;

    rc = mdb_env_open(env_, path.c_str(), flags, 0664);
    if (rc != MDB_SUCCESS) {
        mdb_env_close(env_);
        env_ = nullptr;
        return false;
    }

    MDB_txn* txn = nullptr;
    rc = lmdb_begin_txn(env_, 0, &txn);
    if (rc != MDB_SUCCESS || !txn) {
        mdb_env_close(env_);
        env_ = nullptr;
        return false;
    }

    try {
        open_db_(txn);
    } catch (...) {
        mdb_txn_abort(txn);
        mdb_env_close(env_);
        env_ = nullptr;
        return false;
    }
    // mdb_txn_commit frees the txn even when it fails: no abort after it.
    if (mdb_txn_commit(txn) != MDB_SUCCESS) {
        mdb_env_close(env_);
        env_ = nullptr;
        return false;
    }

    opened_ = true;
    return true;
}

void LmdbBackend::close() {
    if (env_) {
        if (dbi_ != 0) {
            mdb_dbi_close(env_, static_cast<MDB_dbi>(dbi_));
        }
        mdb_env_close(env_);
        env_ = nullptr;
        dbi_ = 0;
    }
    opened_ = false;
}

std::uint64_t LmdbBackend::entries() const {
    MDB_stat st{};
    if (!env_ || mdb_env_stat(env_, &st) != MDB_SUCCESS) return 0;
    return static_cast<std::uint64_t>(st.ms_entries);
}

void LmdbBackend::setFingerprint(std::uint32_t fp) {
    fingerprint_ = fp;
    stale_ = true;
}

// ---------------- core ops --------------------------------------------------

// One write transaction per call. On MDB_MAP_FULL the transaction is already
// aborted (or freed by mdb_txn_commit), so the map can grow and the write
// retries once (OI-076). mdb_txn_commit frees the txn even when it fails, so
// a failed commit is never followed by mdb_txn_abort.
void LmdbBackend::upsert_once_(const Key& key, RecNo rec) {
    MDB_txn* txn = nullptr;
    int rc = lmdb_begin_txn(static_cast<MDB_env*>(env_), 0, &txn);
    throw_on_mdb_err(rc, "mdb_txn_begin(upsert)");

    MDB_val k{};
    k.mv_size = key.size();
    k.mv_data = const_cast<std::uint8_t*>(key.data());

    auto vbytes = pack_recno(rec);
    MDB_val v{};
    v.mv_size = vbytes.size();
    v.mv_data = vbytes.data();

    rc = mdb_put(txn, static_cast<MDB_dbi>(dbi_), &k, &v, 0);
    if (rc != MDB_SUCCESS) {
        mdb_txn_abort(txn);
        throw_on_mdb_err(rc, "mdb_put(upsert)");
    }
    throw_on_mdb_err(mdb_txn_commit(txn), "mdb_txn_commit(upsert)");
}

void LmdbBackend::erase_once_(const Key& key, RecNo rec) {
    MDB_txn* txn = nullptr;
    int rc = lmdb_begin_txn(static_cast<MDB_env*>(env_), 0, &txn);
    throw_on_mdb_err(rc, "mdb_txn_begin(erase)");

    MDB_val k{};
    k.mv_size = key.size();
    k.mv_data = const_cast<std::uint8_t*>(key.data());

    auto vbytes = pack_recno(rec);
    MDB_val v{};
    v.mv_size = vbytes.size();
    v.mv_data = vbytes.data();

    rc = mdb_del(txn, static_cast<MDB_dbi>(dbi_), &k, &v);
    if (rc == MDB_NOTFOUND) {
        mdb_txn_abort(txn);
        return;
    }
    if (rc != MDB_SUCCESS) {
        mdb_txn_abort(txn);
        throw_on_mdb_err(rc, "mdb_del(erase)");
    }
    throw_on_mdb_err(mdb_txn_commit(txn), "mdb_txn_commit(erase)");
}

void LmdbBackend::upsert(const Key& key, RecNo rec) {
    ensure_opened_();
    for (int attempt = 0;; ++attempt) {
        try {
            upsert_once_(key, rec);
            break;
        } catch (const LmdbMapFull&) {
            if (attempt > 0 || !lmdb_grow_map(static_cast<MDB_env*>(env_), "upsert", path_)) throw;
        }
    }
    lmdb_capacity_check(static_cast<MDB_env*>(env_), path_);
}

void LmdbBackend::erase(const Key& key, RecNo rec) {
    ensure_opened_();
    for (int attempt = 0;; ++attempt) {
        try {
            erase_once_(key, rec);
            return;
        } catch (const LmdbMapFull&) {
            if (attempt > 0 || !lmdb_grow_map(static_cast<MDB_env*>(env_), "erase", path_)) throw;
        }
    }
}

void LmdbBackend::rebuild() {
    ensure_opened_();
    stale_ = false;

    // Placeholder rebuild:
    // - Clear DB contents (mdb_drop with del=0)
    // - Leave actual DBF scan/reinsert to the caller/planner
    MDB_txn* txn = nullptr;
    int rc = lmdb_begin_txn(static_cast<MDB_env*>(env_), 0, &txn);
    throw_on_mdb_err(rc, "mdb_txn_begin(rebuild)");

    rc = mdb_drop(txn, static_cast<MDB_dbi>(dbi_), 0);
    if (rc != MDB_SUCCESS) {
        mdb_txn_abort(txn);
        throw_on_mdb_err(rc, "mdb_drop(rebuild)");
    }

    // Optional tiny sentinel insert can be removed; kept OFF by default.
    // (If you want it, make it conditional with a dev flag.)

    throw_on_mdb_err(mdb_txn_commit(txn), "mdb_txn_commit(rebuild)");
}

// ---------------- cursor factory --------------------------------------------

std::unique_ptr<Cursor> LmdbBackend::seek(const Key& key) const {
    ensure_opened_();
    return std::make_unique<LmdbCursor>(
        env_,
        dbi_,
        key, std::vector<std::uint8_t>{},
        true, false);
}

std::unique_ptr<Cursor> LmdbBackend::scan(const Key& low, const Key& high) const {
    ensure_opened_();
    return std::make_unique<LmdbCursor>(
        env_,
        dbi_,
        low, high,
        true, true);
}

// ---------------- LmdbCursor ------------------------------------------------

LmdbBackend::LmdbCursor::LmdbCursor(MDB_env* env,
                                    unsigned int dbi,
                                    std::vector<std::uint8_t> low_key,
                                    std::vector<std::uint8_t> high_key,
                                    bool has_low,
                                    bool has_high)
    : env_(env),
      dbi_(dbi),
      low_(std::move(low_key)),
      high_(std::move(high_key)),
      has_low_(has_low),
      has_high_(has_high) {}

LmdbBackend::LmdbCursor::~LmdbCursor() {
    if (cur_) mdb_cursor_close(cur_);
    if (txn_) mdb_txn_abort(txn_);
    cur_ = nullptr;
    txn_ = nullptr;
}

bool LmdbBackend::LmdbCursor::first(Key& outKey, RecNo& outRec) {
    return position_first_(outKey, outRec);
}

bool LmdbBackend::LmdbCursor::next(Key& outKey, RecNo& outRec) {
    return step_(MDB_NEXT, outKey, outRec);
}

bool LmdbBackend::LmdbCursor::last(Key& outKey, RecNo& outRec) {
    return position_last_(outKey, outRec);
}

bool LmdbBackend::LmdbCursor::prev(Key& outKey, RecNo& outRec) {
    return step_(MDB_PREV, outKey, outRec);
}

bool LmdbBackend::LmdbCursor::within_bounds_(const void* keyp, std::size_t keyn) const {
    if (has_high_) {
        if (keycmp_bytes_(keyp, keyn, high_.data(), high_.size()) > 0) return false;
    }
    return true;
}

bool LmdbBackend::LmdbCursor::step_(int op, Key& outKey, RecNo& outRec) {
    if (!cur_) return false;

    MDB_val k{}, v{};
    int rc = mdb_cursor_get(cur_, &k, &v, static_cast<MDB_cursor_op>(op));
    if (rc == MDB_NOTFOUND) return false;
    if (rc != MDB_SUCCESS) return false;

    if (!within_bounds_(k.mv_data, k.mv_size)) return false;

    outKey.assign(
        static_cast<const std::uint8_t*>(k.mv_data),
        static_cast<const std::uint8_t*>(k.mv_data) + k.mv_size);

    outRec = LmdbBackend::unpack_recno(v.mv_data, v.mv_size);
    return true;
}

bool LmdbBackend::LmdbCursor::position_first_(Key& outKey, RecNo& outRec) {
    // reset
    if (cur_) { mdb_cursor_close(cur_); cur_ = nullptr; }
    if (txn_) { mdb_txn_abort(txn_); txn_ = nullptr; }
    started_ = false;

    int rc = mdb_txn_begin(env_, nullptr, MDB_RDONLY, &txn_);
    if (rc != MDB_SUCCESS) return false;

    rc = mdb_cursor_open(txn_, static_cast<MDB_dbi>(dbi_), &cur_);
    if (rc != MDB_SUCCESS || !cur_) {
        mdb_txn_abort(txn_);
        txn_ = nullptr;
        return false;
    }

    MDB_val k{}, v{};
    if (has_low_) {
        k.mv_size = low_.size();
        k.mv_data = low_.data();
        rc = mdb_cursor_get(cur_, &k, &v, MDB_SET_RANGE);
    } else {
        rc = mdb_cursor_get(cur_, &k, &v, MDB_FIRST);
    }

    if (rc == MDB_NOTFOUND || rc != MDB_SUCCESS) return false;
    if (!within_bounds_(k.mv_data, k.mv_size)) return false;

    outKey.assign(
        static_cast<const std::uint8_t*>(k.mv_data),
        static_cast<const std::uint8_t*>(k.mv_data) + k.mv_size);

    outRec = LmdbBackend::unpack_recno(v.mv_data, v.mv_size);
    started_ = true;
    return true;
}

bool LmdbBackend::LmdbCursor::position_last_(Key& outKey, RecNo& outRec) {
    // Ensure we're positioned with a live txn/cursor
    if (!cur_) {
        if (!position_first_(outKey, outRec)) return false;
    }

    MDB_val k{}, v{};
    int rc = MDB_SUCCESS;

    if (has_high_) {
        // seek to first >= high, then step back if needed
        k.mv_size = high_.size();
        k.mv_data = high_.data();

        rc = mdb_cursor_get(cur_, &k, &v, MDB_SET_RANGE);
        if (rc == MDB_NOTFOUND) {
            // no key >= high, so last might still be <= high => go MDB_LAST and bound-check
            rc = mdb_cursor_get(cur_, &k, &v, MDB_LAST);
            if (rc != MDB_SUCCESS) return false;
        } else if (rc == MDB_SUCCESS) {
            // if current key > high, go prev
            if (keycmp_bytes_(k.mv_data, k.mv_size, high_.data(), high_.size()) > 0) {
                rc = mdb_cursor_get(cur_, &k, &v, MDB_PREV);
                if (rc != MDB_SUCCESS) return false;
            }
        } else {
            return false;
        }
    } else {
        rc = mdb_cursor_get(cur_, &k, &v, MDB_LAST);
        if (rc != MDB_SUCCESS) return false;
    }

    if (!within_bounds_(k.mv_data, k.mv_size)) return false;

    outKey.assign(
        static_cast<const std::uint8_t*>(k.mv_data),
        static_cast<const std::uint8_t*>(k.mv_data) + k.mv_size);

    outRec = LmdbBackend::unpack_recno(v.mv_data, v.mv_size);
    return true;
}

int LmdbBackend::LmdbCursor::keycmp_bytes_(const void* a, std::size_t an,
                                          const void* b, std::size_t bn) {
    const std::size_t n = std::min(an, bn);
    int cmp = std::memcmp(a, b, n);
    if (cmp != 0) return cmp;
    if (an == bn) return 0;
    return (an < bn) ? -1 : 1;
}

} // namespace xindex