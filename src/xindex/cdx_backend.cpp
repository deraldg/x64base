// @dottalk.file v1
// subsystem: xindex
// layer: helper
// owns: the CDX index backend (LMDB-backed tags) behind IIndexBackend; map growth on the write path
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/xindex/cdx_backend.cpp
#include "xindex/cdx_backend.hpp"
#include "xindex/null_key.hpp"   // AIF-169 P4: NULL in a key
#include "xindex/lmdb_key.hpp"   // numeric keys in numeric order
#include "xbase_field_getters.hpp"   // the one field resolver (tag_field1_)
#include "xindex/lmdb_map_growth.hpp"   // OI-076: grow a full map, warn at 80%

#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace xindex {

#if !XINDEX_HAVE_LMDB

CdxBackend::CdxBackend(xbase::DbArea& area, std::string cdx_container_path)
    : area_(area), cdx_path_(std::move(cdx_container_path)) {}
CdxBackend::~CdxBackend() = default;

bool CdxBackend::open(const std::string&) { return false; }
void CdxBackend::close() {}
void CdxBackend::rebuild() {}
void CdxBackend::upsert(const Key&, RecNo) {}
void CdxBackend::erase(const Key&, RecNo) {}
std::unique_ptr<Cursor> CdxBackend::seek(const Key&) const { return {}; }
std::unique_ptr<Cursor> CdxBackend::scan(const Key&, const Key&) const { return {}; }
void CdxBackend::setTag(const std::string&) {}
bool CdxBackend::hasNonEmptyTag(const std::string&) const { return false; }
bool CdxBackend::anyNonEmptyTag() const { return false; }
std::vector<std::string> CdxBackend::nonEmptyTags(bool) const { return {}; }
bool CdxBackend::seekRecnoUserKey(const std::string&, std::uint64_t&, std::string& out_err) const {
    out_err = "LMDB not available in this build";
    return false;
}
bool CdxBackend::stepOrdered(const Key&, RecNo, bool, int, RecNo& outRec, bool& out_located) const {
    outRec = 0;
    out_located = false;
    return false;
}
IIndexBackend::ValueWalk CdxBackend::walkAfter(RecNo, const Key&, bool,
                                               const std::function<bool(RecNo)>&) const {
    return ValueWalk::Unsupported;
}
bool CdxBackend::beginBulk(std::string* err) { if (err) *err = "LMDB not available in this build"; return false; }
bool CdxBackend::commitBulk(std::string*) { return true; }
void CdxBackend::abortBulk() noexcept {}
bool CdxBackend::inBulk() const noexcept { return false; }

#else

namespace {

inline int cmp_lex(const void* a, size_t an, const void* b, size_t bn) {
    const auto n = std::min(an, bn);
    const int r = std::memcmp(a, b, n);
    if (r != 0) return r;
    if (an < bn) return -1;
    if (an > bn) return 1;
    return 0;
}

// The record number in a key suffix or value: BIG-endian since KEY_FORMAT 3
// (lmdb_key.hpp), so equal keys order by record number. These two names are the
// only encoder and decoder in this file.
inline bool decode_recno_local(const void* p, size_t n, std::uint64_t& out) {
    return lmdbkey::decode_recno(p, n, out);
}

inline void encode_recno_local(std::uint64_t v, unsigned char out8[8]) {
    lmdbkey::encode_recno(v, out8);
}

inline void key_from_bytes(Key& out, const void* p, size_t n) {
    out.clear();
    const auto* bp = static_cast<const std::uint8_t*>(p);
    out.insert(out.end(), bp, bp + n);
}

inline bool within_bounds_raw(const MDB_val& k,
                              const std::vector<std::uint8_t>& low,
                              const std::vector<std::uint8_t>& high,
                              bool has_low,
                              bool has_high) {
    if (has_low) {
        if (cmp_lex(k.mv_data, k.mv_size, low.data(), low.size()) < 0) return false;
    }
    if (has_high) {
        if (cmp_lex(k.mv_data, k.mv_size, high.data(), high.size()) > 0) return false;
    }
    return true;
}

inline std::vector<std::uint8_t> make_storage_key(bool composite,
                                                  const Key& key,
                                                  RecNo rec)
{
    std::vector<std::uint8_t> out;
    out.reserve(key.size() + (composite ? 8u : 0u));
    out.insert(out.end(), key.begin(), key.end());

    if (composite) {
        unsigned char rec8[8]{};
        encode_recno_local(static_cast<std::uint64_t>(rec), rec8);
        out.insert(out.end(), rec8, rec8 + 8);
    }

    return out;
}

inline std::vector<std::uint8_t> make_storage_val(RecNo rec)
{
    std::vector<std::uint8_t> out(8);
    encode_recno_local(static_cast<std::uint64_t>(rec), out.data());
    return out;
}

} // namespace

void CdxBackend::throw_on_mdb_err_(int rc, const char* what) {
    if (rc == MDB_SUCCESS) return;
    if (rc == MDB_MAP_FULL) throw LmdbMapFull(std::string(what) + ": " + mdb_strerror(rc));
    throw std::runtime_error(std::string(what) + ": " + mdb_strerror(rc));
}

std::string CdxBackend::trim_copy_(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string CdxBackend::upper_copy_(std::string s) {
    for (auto& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

void CdxBackend::rtrim_lmdb_key_(std::string& s) {
    while (!s.empty() && (s.back() == '\0' || s.back() == ' ')) s.pop_back();
}

std::string CdxBackend::norm_key_(std::string s) {
    s = trim_copy_(s);
    s = upper_copy_(s);
    rtrim_lmdb_key_(s);
    return s;
}

int CdxBackend::tag_field1_() const {
    if (tag_upper_.empty() || !area_.isOpen()) return 0;
    // The one resolver (AIF-157), as the key builders use: a tag named by a long
    // field's 10-byte token must be probed with that field's key form.
    return xfg::resolve_field_index_std(area_, tag_upper_) + 1;
}

bool CdxBackend::tag_keys_carry_class_() const {
    return nullkey::field_keys_carry_class(area_, tag_field1_());
}

void CdxBackend::encode_recno_(std::uint64_t v, unsigned char out8[8]) {
    encode_recno_local(v, out8);
}

bool CdxBackend::decode_recno_(const void* p, size_t n, std::uint64_t& out) {
    return decode_recno_local(p, n, out);
}

std::string CdxBackend::bytes_to_string_(const MDB_val& v) {
    if (!v.mv_data || v.mv_size == 0) return {};
    return std::string(static_cast<const char*>(v.mv_data),
                       static_cast<const char*>(v.mv_data) + v.mv_size);
}

CdxBackend::CdxBackend(xbase::DbArea& area, std::string cdx_container_path)
    : area_(area), cdx_path_(std::move(cdx_container_path)) {}

CdxBackend::~CdxBackend() { close(); }

bool CdxBackend::open_env_dir_(const std::string& env_dir, std::string* err) {
    close_env_();

    env_dir_ = env_dir;
    if (env_dir_.empty()) {
        if (err) *err = "env dir is empty";
        return false;
    }

    int rc = mdb_env_create(&env_);
    if (rc != MDB_SUCCESS) {
        if (err) *err = mdb_strerror(rc);
        env_ = nullptr;
        return false;
    }

    (void)mdb_env_set_maxdbs(env_, 128);

    // ADOPT THE PERSISTED MAPSIZE -- do not assert one here. (AIF-065)
    //
    // This line used to read
    //     mdb_env_set_mapsize(env_, 1024ull * 1024ull * 1024ull); // 1 GiB
    // and it silently destroyed the entire BUILDLMDB size ladder. BUILDLMDB
    // parses TINY/SMALL/MEDIUM/LARGE/XL/HUGE, honours the 8 MiB floor, echoes
    // the choice and writes the environment at that size -- and then the first
    // index attach through this function overwrote it with 1 GiB.
    //
    // PROVEN TWICE, 2026-07-27, on never-attached environments built at 128 MiB
    // earlier the same day:
    //     SYSSUBCMD  31 rows   134,217,728 -> 1,073,741,824
    //     SYSFUNC    69 rows   134,217,728 -> 1,073,741,824
    // Independent of row count: the assertion had nothing to do with how much
    // data existed. Transcripts in labtalk/proofs/runs/, registered in
    // proofs.yaml. That is also why every data.mdb in the tree held one of
    // exactly two sizes -- the one BUILDLMDB wrote, or the one asserted here.
    //
    // NOTE THIS IS *NOT* A DELETION. Deleting the call was the obvious remedy
    // and is WRONG: LMDB documents its default as 10485760 bytes (10 MiB),
    // smaller than every environment here, which would trade an 8x overcharge
    // for MDB_MAP_FULL on contact. Passing ZERO is the documented "adopt the
    // persisted size" form (lmdb.h, mdb_env_set_mapsize).
    //
    // CDX builds the index CONTAINERS, so this site -- not lmdb_backend.cpp --
    // is the path almost every environment goes through. One environment backs
    // a whole container, not a tag.
    //
    // VERIFY BY MEASUREMENT, NOT BY READING THIS COMMENT: BUILDLMDB TINY on a
    // never-attached table must produce a 32 MiB file that is STILL 32 MiB
    // after an attach. tools/proofs/run_proof.ps1 with -ExpectNoChange is the
    // regression. SYSARGS is the last unspent control.
    (void)mdb_env_set_mapsize(env_, 0);

    rc = mdb_env_open(env_, env_dir_.c_str(), 0, 0664);
    if (rc != MDB_SUCCESS) {
        if (err) *err = mdb_strerror(rc);
        mdb_env_close(env_);
        env_ = nullptr;
        return false;
    }

    env_open_ = true;
    return true;
}

void CdxBackend::close_env_() noexcept {
    if (!env_) return;
    if (bulk_txn_) { mdb_txn_abort(bulk_txn_); bulk_txn_ = nullptr; }
    reset_ro_txn_();
    dbis_.clear();
    dbi_ = 0;
    dbi_flags_ = 0;
    env_open_ = false;
    mdb_env_close(env_);
    env_ = nullptr;
}

MDB_txn* CdxBackend::ensure_ro_txn_() const {
    MDB_txn* txn = nullptr;
    const int rc = lmdb_begin_txn(env_, MDB_RDONLY, &txn);   // adopts a map another process grew
    throw_on_mdb_err_(rc, "mdb_txn_begin(ro)");
    return txn;
}

void CdxBackend::reset_ro_txn_() const noexcept {
    auto* self = const_cast<CdxBackend*>(this);
    if (self->ro_txn_) {
        mdb_txn_abort(self->ro_txn_);
        self->ro_txn_ = nullptr;
    }
}

MDB_txn* CdxBackend::begin_rw_txn_() const {
    MDB_txn* txn = nullptr;
    throw_on_mdb_err_(lmdb_begin_txn(env_, 0, &txn), "mdb_txn_begin(rw)");
    return txn;
}

void CdxBackend::end_txn_abort_(MDB_txn* txn) noexcept {
    if (txn) mdb_txn_abort(txn);
}

void CdxBackend::end_txn_commit_(MDB_txn* txn) {
    throw_on_mdb_err_(mdb_txn_commit(txn), "mdb_txn_commit");
}

bool CdxBackend::open_dbi_for_tag_(MDB_txn* txn,
                                   const std::string& tag_upper,
                                   MDB_dbi& out_dbi,
                                   unsigned int& out_flags,
                                   std::string& err) const {
    out_flags = 0;
    const int rc = mdb_dbi_open(txn, tag_upper.c_str(), 0, &out_dbi);
    if (rc == MDB_NOTFOUND) {
        err = "tag not found";
        return false;
    }
    if (rc != MDB_SUCCESS) {
        err = mdb_strerror(rc);
        return false;
    }
    (void)mdb_dbi_flags(txn, out_dbi, &out_flags);
    return true;
}

bool CdxBackend::hasNonEmptyTag(const std::string& tag_upper) const {
    if (!env_) return false;
    MDB_txn* txn = nullptr;
    if (mdb_txn_begin(env_, nullptr, MDB_RDONLY, &txn) != MDB_SUCCESS) return false;
    bool result = false;
    MDB_dbi dbi = 0;
    unsigned int flags = 0;
    std::string err;
    if (open_dbi_for_tag_(txn, upper_copy_(trim_copy_(tag_upper)), dbi, flags, err)) {
        MDB_stat st{};
        if (mdb_stat(txn, dbi, &st) == MDB_SUCCESS) result = st.ms_entries > 0;
    }
    mdb_txn_abort(txn);
    return result;
}

bool CdxBackend::anyNonEmptyTag() const { return !nonEmptyTags(true).empty(); }

std::vector<std::string> CdxBackend::nonEmptyTags(bool first_only) const {
    std::vector<std::string> result;
    if (!env_) return result;
    MDB_txn* txn = nullptr;
    if (mdb_txn_begin(env_, nullptr, MDB_RDONLY, &txn) != MDB_SUCCESS) return result;
    MDB_dbi main_dbi = 0;
    MDB_cursor* cur = nullptr;
    // Named databases are the keys of LMDB's unnamed main database.
    if (mdb_dbi_open(txn, nullptr, 0, &main_dbi) == MDB_SUCCESS &&
        mdb_cursor_open(txn, main_dbi, &cur) == MDB_SUCCESS) {
        MDB_val k{}, v{};
        int rc = mdb_cursor_get(cur, &k, &v, MDB_FIRST);
        while (rc == MDB_SUCCESS && !(first_only && !result.empty())) {
            const std::string name(static_cast<const char*>(k.mv_data), k.mv_size);
            MDB_dbi dbi = 0;
            int orc = mdb_dbi_open(txn, name.c_str(), 0, &dbi);
            if (orc == MDB_INCOMPATIBLE)
                orc = mdb_dbi_open(txn, name.c_str(), MDB_DUPSORT | MDB_DUPFIXED, &dbi);
            if (orc == MDB_SUCCESS) {
                MDB_stat st{};
                if (mdb_stat(txn, dbi, &st) == MDB_SUCCESS && st.ms_entries > 0) result.push_back(name);
            }
            rc = mdb_cursor_get(cur, &k, &v, MDB_NEXT);
        }
        mdb_cursor_close(cur);
    }
    mdb_txn_abort(txn);
    return result;
}

std::string CdxBackend::base_key_from_kv_(const MDB_val& k) const {
    if (!composite_mode_) return bytes_to_string_(k);
    if (k.mv_size <= 8) return {};
    return std::string(static_cast<const char*>(k.mv_data),
                       static_cast<const char*>(k.mv_data) + (k.mv_size - 8));
}

bool CdxBackend::decode_recno_from_kv_(const MDB_val& k, const MDB_val& v, std::uint64_t& out_recno) const {
    std::uint64_t rec64 = 0;
    if (decode_recno_local(v.mv_data, v.mv_size, rec64)) {
        out_recno = rec64;
        return true;
    }
    if (composite_mode_ && k.mv_size >= 8 &&
        decode_recno_local(static_cast<const unsigned char*>(k.mv_data) + (k.mv_size - 8), 8, rec64)) {
        out_recno = rec64;
        return true;
    }
    return false;
}

bool CdxBackend::open(const std::string& path) {
    cdx_path_ = path;

    std::string env_dir = cdx_path_;
    if (env_dir.size() < 2 || env_dir.substr(env_dir.size() - 2) != ".d") {
        env_dir += ".d";
    }

    std::string err;
    if (!open_env_dir_(env_dir, &err)) return false;

    tag_upper_.clear();
    dbi_ = 0;
    dbi_flags_ = 0;
    composite_mode_ = true;
    return true;
}

void CdxBackend::close() { close_env_(); }

// OI-076 (2026-12-15): each single-transaction write retries once after a full
// map is doubled; the failed transaction was already aborted, so the retry
// starts clean. Afterwards the map's use is checked (one warning at 80%).
void CdxBackend::rebuild() {
    if (!env_ || tag_upper_.empty() || !area_.isOpen()) {
        return;
    }
    for (int attempt = 0;; ++attempt) {
        try { rebuild_once_(); break; }
        catch (const LmdbMapFull&) {
            if (attempt > 0 || !lmdb_grow_map(env_, "tag rebuild", env_dir_)) throw;
        }
    }
    lmdb_capacity_check(env_, env_dir_);
}

void CdxBackend::rebuild_once_() {

    int fld = -1;
    const auto& defs = area_.fields();
    for (int i = 0; i < static_cast<int>(defs.size()); ++i) {
        if (upper_copy_(defs[static_cast<std::size_t>(i)].name) == tag_upper_) {
            fld = i + 1;
            break;
        }
    }
    if (fld < 1) return;

    reset_ro_txn_();
    MDB_txn* txn = begin_rw_txn_();
    try {
        MDB_dbi active_dbi = dbi_;
        if (active_dbi == 0) {
            std::string err;
            unsigned int flags = 0;
            if (!open_dbi_for_tag_(txn, tag_upper_, active_dbi, flags, err)) {
                throw std::runtime_error("rebuild: open active dbi failed: " + err);
            }
        }

        throw_on_mdb_err_(mdb_drop(txn, active_dbi, 0), "mdb_drop(clear tag db)");

        const auto& fdef = defs[static_cast<std::size_t>(fld - 1)];
        const bool is_char = (fdef.type == 'C' || fdef.type == 'c');
        const int keylen = static_cast<int>(fdef.length);

        // RECNO64: full 64-bit sweep + gotoRec64 so rebuild is not capped at 2^31.
        const std::uint64_t total = area_.recCount64();
        for (std::uint64_t rn = 1; rn <= total; ++rn) {
            if (!area_.gotoRec64(rn) || !area_.readCurrent()) continue;
            // Ruling D1 (2026-12-17 PT): deleted records are keyed; SET DELETED
            // filters them at read time (same rule as BUILDLMDB).

            // lmdb_key.hpp: the one key builder (numeric fields key in
            // numeric order). A zero-length field keeps its text unpadded.
            const std::string raw = area_.get(fld);
            Key base;
            if (keylen > 0 || lmdbkey::is_numeric_type(fdef.type)) {
                base = lmdbkey::base_key(fdef.type, static_cast<std::size_t>(keylen > 0 ? keylen : 0), raw);
            } else {
                std::string s = raw;
                if (is_char) {
                    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                }
                base.assign(s.begin(), s.end());
            }

            // AIF-169 P4: the same rule IndexManager's seam keys follow, so a
            // rebuilt tag and an edited one agree byte for byte.
            if (nullkey::cell_is_null(area_, fld)) {
                base = nullkey::null_key(lmdbkey::base_key_length(fdef.type, static_cast<std::size_t>(keylen > 0 ? keylen : 0)));
            } else {
                base = nullkey::value_key(base, nullkey::field_keys_carry_class(area_, fld));
            }

            const auto storage_key = make_storage_key(composite_mode_, base, static_cast<RecNo>(rn));
            const auto storage_val = make_storage_val(static_cast<RecNo>(rn));

            MDB_val k{ storage_key.size(), const_cast<std::uint8_t*>(storage_key.data()) };
            MDB_val v{ storage_val.size(), const_cast<std::uint8_t*>(storage_val.data()) };

            throw_on_mdb_err_(mdb_put(txn, active_dbi, &k, &v, 0), "mdb_put(rebuild)");
        }

        MDB_txn* done = txn;
        txn = nullptr;            // commit frees the txn, even when it fails
        end_txn_commit_(done);
        reset_ro_txn_();
        stale_ = false;
    } catch (...) {
        end_txn_abort_(txn);
        reset_ro_txn_();
        throw;
    }
}

void CdxBackend::upsert(const Key& key, RecNo rec) {
    if (!env_ || tag_upper_.empty()) return;

    // Bulk mode: append this insert to the caller's open transaction and return.
    if (bulk_txn_) {
        MDB_dbi active_dbi = 0;
        unsigned int flags = 0;
        std::string berr;
        if (!open_dbi_for_tag_(bulk_txn_, tag_upper_, active_dbi, flags, berr)) {
            throw std::runtime_error("upsert(bulk): open active dbi failed: " + berr);
        }
        const bool composite = (flags & MDB_DUPSORT) == 0;
        const auto storage_key = make_storage_key(composite, key, rec);
        const auto storage_val = make_storage_val(rec);
        MDB_val k{ storage_key.size(), const_cast<std::uint8_t*>(storage_key.data()) };
        MDB_val v{ storage_val.size(), const_cast<std::uint8_t*>(storage_val.data()) };
        throw_on_mdb_err_(mdb_put(bulk_txn_, active_dbi, &k, &v, 0), "mdb_put(upsert bulk)");
        return;
    }

    for (int attempt = 0;; ++attempt) {
        try { upsert_once_(key, rec); break; }
        catch (const LmdbMapFull&) {
            if (attempt > 0 || !lmdb_grow_map(env_, "index write", env_dir_)) throw;
        }
    }
    lmdb_capacity_check(env_, env_dir_);
}

void CdxBackend::upsert_once_(const Key& key, RecNo rec) {
    reset_ro_txn_();
    MDB_txn* txn = begin_rw_txn_();
    try {
        // Do not rely on the cached dbi_/dbi_flags_ here.  Live mutation paths
        // can switch tags repeatedly and may run after rebuild/reopen cycles.
        // Re-open the active tag DBI inside the write transaction and derive
        // the storage format from that DBI's actual flags.  This matches the
        // BUILDLMDB/read paths more closely and avoids stale DBI/flag use.
        MDB_dbi active_dbi = 0;
        unsigned int flags = 0;
        std::string err;
        if (!open_dbi_for_tag_(txn, tag_upper_, active_dbi, flags, err)) {
            throw std::runtime_error("upsert: open active dbi failed: " + err);
        }

        const bool composite = (flags & MDB_DUPSORT) == 0;
        const auto storage_key = make_storage_key(composite, key, rec);
        const auto storage_val = make_storage_val(rec);

        MDB_val k{ storage_key.size(), const_cast<std::uint8_t*>(storage_key.data()) };
        MDB_val v{ storage_val.size(), const_cast<std::uint8_t*>(storage_val.data()) };

        throw_on_mdb_err_(mdb_put(txn, active_dbi, &k, &v, 0), "mdb_put(upsert)");

        MDB_txn* done = txn;
        txn = nullptr;            // commit frees the txn, even when it fails
        end_txn_commit_(done);
        reset_ro_txn_();
    } catch (...) {
        end_txn_abort_(txn);
        reset_ro_txn_();
        throw;
    }
}

void CdxBackend::erase(const Key& key, RecNo rec) {
    if (!env_ || tag_upper_.empty()) return;

    // Bulk mode: append this delete to the caller's open transaction and return.
    // The caller commits once via commitBulk(). Multi-tag safe: open the current
    // tag's DBI inside the shared txn.
    if (bulk_txn_) {
        MDB_dbi active_dbi = 0;
        unsigned int flags = 0;
        std::string berr;
        if (!open_dbi_for_tag_(bulk_txn_, tag_upper_, active_dbi, flags, berr)) {
            throw std::runtime_error("erase(bulk): open active dbi failed: " + berr);
        }
        const bool composite = (flags & MDB_DUPSORT) == 0;
        const auto storage_key = make_storage_key(composite, key, rec);
        const auto storage_val = make_storage_val(rec);
        MDB_val k{ storage_key.size(), const_cast<std::uint8_t*>(storage_key.data()) };
        MDB_val v{ storage_val.size(), const_cast<std::uint8_t*>(storage_val.data()) };
        const int rc = mdb_del(bulk_txn_, active_dbi, &k, &v);
        if (rc != MDB_SUCCESS && rc != MDB_NOTFOUND) {
            throw_on_mdb_err_(rc, "mdb_del(erase bulk)");
        }
        return;
    }

    for (int attempt = 0;; ++attempt) {
        try { erase_once_(key, rec); break; }
        catch (const LmdbMapFull&) {
            if (attempt > 0 || !lmdb_grow_map(env_, "index delete", env_dir_)) throw;
        }
    }
}

void CdxBackend::erase_once_(const Key& key, RecNo rec) {
    reset_ro_txn_();
    MDB_txn* txn = begin_rw_txn_();
    try {
        // See upsert(): use a write-transaction-local DBI/flag view so erase
        // follows the actual tag DB storage mode and does not depend on stale
        // cached DBI state.
        MDB_dbi active_dbi = 0;
        unsigned int flags = 0;
        std::string err;
        if (!open_dbi_for_tag_(txn, tag_upper_, active_dbi, flags, err)) {
            throw std::runtime_error("erase: open active dbi failed: " + err);
        }

        const bool composite = (flags & MDB_DUPSORT) == 0;
        const auto storage_key = make_storage_key(composite, key, rec);
        const auto storage_val = make_storage_val(rec);

        MDB_val k{ storage_key.size(), const_cast<std::uint8_t*>(storage_key.data()) };
        MDB_val v{ storage_val.size(), const_cast<std::uint8_t*>(storage_val.data()) };

        int rc = mdb_del(txn, active_dbi, &k, &v);
        if (rc != MDB_SUCCESS && rc != MDB_NOTFOUND) {
            throw_on_mdb_err_(rc, "mdb_del(erase)");
        }

        MDB_txn* done = txn;
        txn = nullptr;            // commit frees the txn, even when it fails
        end_txn_commit_(done);
        reset_ro_txn_();
    } catch (...) {
        end_txn_abort_(txn);
        reset_ro_txn_();
        throw;
    }
}

void CdxBackend::setTag(const std::string& tag_upper) {
    if (!env_) return;

    const auto up = upper_copy_(tag_upper);
    if (up.empty()) return;

    // TAG SELECTION DOES NOT CREATE TAGS.
    //
    // Both branches below used to fall back to mdb_dbi_open(..., MDB_CREATE),
    // so asking to select a tag that did not exist silently manufactured a real
    // LMDB sub-database for it. Combined with two callers upstream --
    // capture_delete_snapshot_for_current_record enumerating FIELDS rather than
    // tags, and IndexManager::setTag never validating against the container --
    // that meant every field a record ever mutated became a de-facto tag DB.
    //
    // Observed 2026-07-30 (regression IDXDIFF): a 5-field table with 4 tags
    // produced "tags=[-NOTE,+NOTE] ok=yes" when the untagged NOTE field was
    // edited. The .cdx tagdir said 4 tags; the env held 5. BUILDLMDB, which
    // reads the container, rebuilt only the real 4 -- so container and env
    // diverge silently and the phantoms are invisible to every listing.
    //
    // It also has a hard ceiling: this env is opened with maxdbs=128 while
    // DOTTALK_MAX_FIELDS is 256, so a wide table could exhaust maxdbs and fail
    // a legitimate write with MDB_DBS_FULL.
    //
    // Tag creation belongs to CDX ADDTAG and BUILDLMDB, which own the container
    // tagdir. A maintenance path must never mint one as a side effect of being
    // asked to look at it. Selecting an unknown tag is now an error.
    if (bulk_txn_) {
        MDB_dbi dbi = 0;
        unsigned int flags = 0;
        std::string err;
        if (!open_dbi_for_tag_(bulk_txn_, up, dbi, flags, err)) {
            throw std::runtime_error(
                "setTag(bulk): tag '" + up + "' is not built in the LMDB environment"
                " (if CDX ADDTAG declared it, run REINDEX CDX / BUILDLMDB)");
        }
        dbis_[up] = dbi;
        tag_upper_ = up;
        dbi_ = dbi;
        dbi_flags_ = flags;
        composite_mode_ = (dbi_flags_ & MDB_DUPSORT) == 0;
        return;
    }

    MDB_txn* ro = nullptr;
    try {
        MDB_dbi dbi = 0;
        unsigned int flags = 0;
        std::string err;

        ro = ensure_ro_txn_();
        const bool found = open_dbi_for_tag_(ro, up, dbi, flags, err);

        // AIF-169 P4: a tag over a nullable field must hold class-prefixed
        // keys. One built before P4 holds the bare value bytes, and answering
        // from it would put NULL among the blanks again -- or, once an edit has
        // added a prefixed key, mix two formats in one order. The largest key
        // tells the formats apart (xindex/null_key.hpp), so read it and refuse
        // with the remedy rather than answer.
        bool unprefixed = false;
        if (found) {
            int f1 = 0;
            const auto& defs = area_.fields();
            for (int i = 0; i < static_cast<int>(defs.size()); ++i) {
                if (upper_copy_(defs[static_cast<std::size_t>(i)].name) == up) { f1 = i + 1; break; }
            }
            if (nullkey::field_keys_carry_class(area_, f1)) {
                MDB_cursor* pc = nullptr;
                if (mdb_cursor_open(ro, dbi, &pc) == MDB_SUCCESS) {
                    MDB_val lk{}, lv{};
                    if (mdb_cursor_get(pc, &lk, &lv, MDB_LAST) == MDB_SUCCESS) {
                        unprefixed = nullkey::looks_unprefixed(lk.mv_data, lk.mv_size);
                    }
                    mdb_cursor_close(pc);
                }
            }
        }

        mdb_txn_abort(ro);
        ro = nullptr;

        if (unprefixed) {
            throw std::runtime_error(
                "setTag: tag '" + up + "' keys a field declared NULL but was built before"
                " NULL-aware index keys (AIF-169 P4); rebuild it with BUILDLMDB"
                " (REINDEX CDX)");
        }

        // See the note above: no MDB_CREATE fallback. An unknown tag is an
        // error, not an invitation to create one.
        //
        // Two sources of truth meet here, and the message has to distinguish
        // them or the operator cannot act on it. SET ORDER validates the tag
        // against the CONTAINER tagdir (cmd_setorder.cpp cdx_has_tag ->
        // cdxfile::read_tagdir); this check is against the LMDB ENVIRONMENT.
        // A tag declared by CDX ADDTAG but never built by REINDEX CDX /
        // BUILDLMDB exists in the first and not the second. That used to
        // auto-create an empty env DB, so ordered traversal silently returned
        // nothing; it is now a clean failure, and the remedy belongs in the text.
        if (!found) {
            throw std::runtime_error(
                "setTag: tag '" + up + "' is not built in the LMDB environment"
                " (if CDX ADDTAG declared it, run REINDEX CDX / BUILDLMDB)");
        }

        dbis_[up] = dbi;
        tag_upper_ = up;
        dbi_ = dbi;
        dbi_flags_ = flags;
        composite_mode_ = (dbi_flags_ & MDB_DUPSORT) == 0;
    } catch (...) {
        if (ro) mdb_txn_abort(ro);
        throw;
    }
}

std::unique_ptr<Cursor> CdxBackend::seek(const Key& key) const {
    if (!env_ || tag_upper_.empty()) return {};

    MDB_txn* txn = nullptr;
    try {
        txn = ensure_ro_txn_();

        MDB_dbi dbi = 0;
        unsigned int flags = 0;
        std::string err;
        if (!open_dbi_for_tag_(txn, tag_upper_, dbi, flags, err)) {
            mdb_txn_abort(txn);
            return {};
        }

        const bool composite = (flags & MDB_DUPSORT) == 0;

        std::vector<std::uint8_t> low(key.begin(), key.end());
        if (composite) {
            unsigned char z[8]{0};
            low.insert(low.end(), z, z + 8);
        }

        return std::make_unique<LmdbCursor>(txn, dbi, composite, std::move(low),
                                            std::vector<std::uint8_t>{}, true, false);
    } catch (...) {
        if (txn) mdb_txn_abort(txn);
        throw;
    }
}

std::unique_ptr<Cursor> CdxBackend::scan(const Key& low, const Key& high) const {
    if (!env_ || tag_upper_.empty()) return {};

    MDB_txn* txn = nullptr;
    try {
        txn = ensure_ro_txn_();

        MDB_dbi dbi = 0;
        unsigned int flags = 0;
        std::string err;
        if (!open_dbi_for_tag_(txn, tag_upper_, dbi, flags, err)) {
            mdb_txn_abort(txn);
            return {};
        }

        const bool composite = (flags & MDB_DUPSORT) == 0;

        std::vector<std::uint8_t> lo(low.begin(), low.end());
        std::vector<std::uint8_t> hi(high.begin(), high.end());

        const bool has_lo = !lo.empty();
        const bool has_hi = !hi.empty();

        if (composite) {
            if (has_lo) {
                unsigned char z[8]{0};
                lo.insert(lo.end(), z, z + 8);
            }
            if (has_hi) {
                unsigned char ff[8];
                encode_recno_local(~0ull, ff);
                hi.insert(hi.end(), ff, ff + 8);
            }
        }

        return std::make_unique<LmdbCursor>(txn, dbi, composite,
                                            std::move(lo), std::move(hi), has_lo, has_hi);
    } catch (...) {
        if (txn) mdb_txn_abort(txn);
        throw;
    }
}

bool CdxBackend::beginBulk(std::string* err) {
    if (!env_) { if (err) *err = "no CDX env"; return false; }
    if (bulk_txn_) return true;           // already open; idempotent
    reset_ro_txn_();
    {
        // OI-076: a bulk transaction cannot be replayed after a full map, so
        // give it headroom first: past half full, double the map now.
        MDB_envinfo info{};
        MDB_stat st{};
        if (mdb_env_info(env_, &info) == MDB_SUCCESS && mdb_env_stat(env_, &st) == MDB_SUCCESS) {
            const std::uint64_t used = (static_cast<std::uint64_t>(info.me_last_pgno) + 1) * st.ms_psize;
            if (used * 2 >= static_cast<std::uint64_t>(info.me_mapsize))
                (void)lmdb_grow_map(env_, "bulk write (headroom)", env_dir_);
        }
    }
    MDB_txn* t = nullptr;
    const int rc = lmdb_begin_txn(env_, 0, &t);
    if (rc != MDB_SUCCESS) { if (err) *err = mdb_strerror(rc); return false; }
    bulk_txn_ = t;
    return true;
}

bool CdxBackend::commitBulk(std::string* err) {
    if (!bulk_txn_) return true;          // nothing open
    MDB_txn* t = bulk_txn_;
    bulk_txn_ = nullptr;                  // clear first: commit consumes the txn
    const int rc = mdb_txn_commit(t);     // on failure LMDB has already aborted it
    reset_ro_txn_();
    if (rc != MDB_SUCCESS) {
        if (err) {
            *err = mdb_strerror(rc);
            if (rc == MDB_MAP_FULL)
                *err += " (index map full; rebuild the tags with BUILDLMDB YES)";
        }
        return false;
    }
    lmdb_capacity_check(env_, env_dir_);
    return true;
}

void CdxBackend::abortBulk() noexcept {
    if (bulk_txn_) { mdb_txn_abort(bulk_txn_); bulk_txn_ = nullptr; }
    reset_ro_txn_();
}

bool CdxBackend::inBulk() const noexcept { return bulk_txn_ != nullptr; }

bool CdxBackend::seekRecnoUserKey(const std::string& user_key, std::uint64_t& out_recno, std::string& out_err) const {
    out_recno = 0;
    out_err.clear();

    if (!env_ || tag_upper_.empty()) {
        out_err = "no active CDX tag";
        return false;
    }

    auto user_norm = norm_key_(user_key);
    if (user_norm.empty()) {
        out_err = "empty key";
        return false;
    }

    // A numeric tag stores lmdb_key.hpp's numeric form, so the probe is the
    // whole numeric key of the user's number: 30, 30.0 and 30.00 all find 30.
    // Text that is not a number cannot equal a stored value.
    {
        const int f1 = tag_field1_();
        if (f1 > 0 && lmdbkey::is_numeric_type(area_.fields()[static_cast<std::size_t>(f1 - 1)].type)) {
            bool neg = false; std::string digits; int e10 = 0;
            if (!lmdbkey::parse_decimal(user_key, neg, digits, e10)) {
                out_err = "not found";
                return false;
            }
            user_norm = lmdbkey::numeric_key(user_key);
        }
        // A T tag stores datetime_key.hpp's 8 bytes. Text that is no datetime,
        // or lies between two milliseconds, equals no stored value.
        if (f1 > 0 && dtkey::is_datetime_type(area_.fields()[static_cast<std::size_t>(f1 - 1)].type)) {
            std::int32_t day = 0;
            std::uint32_t ms = 0;
            bool between = false;
            if (!dtkey::parse(user_key, day, ms, between) || between) {
                out_err = "not found";
                return false;
            }
            user_norm = dtkey::key(user_key);
        }
    }

    // AIF-169 P4: on a tag over a nullable field every value key starts with
    // the value class byte, so the probe does too. A NULL key starts with the
    // null class byte and can never match a user's seek text.
    const auto norm = nullkey::value_probe(user_norm, tag_keys_carry_class_());

    MDB_cursor* cur = nullptr;
    MDB_txn* txn = nullptr;

    try {
        txn = ensure_ro_txn_();

        MDB_dbi dbi = 0;
        unsigned int flags = 0;
        std::string err;
        if (!open_dbi_for_tag_(txn, tag_upper_, dbi, flags, err)) {
            mdb_txn_abort(txn);
            out_err = err.empty() ? "tag not found" : err;
            return false;
        }

        const bool composite = (flags & MDB_DUPSORT) == 0;

        std::vector<std::uint8_t> seek_bytes(reinterpret_cast<const std::uint8_t*>(norm.data()),
                                             reinterpret_cast<const std::uint8_t*>(norm.data()) + norm.size());

        if (composite) {
            unsigned char z[8]{0};
            seek_bytes.insert(seek_bytes.end(), z, z + 8);
        }

        throw_on_mdb_err_(mdb_cursor_open(txn, dbi, &cur), "mdb_cursor_open");

        MDB_val k{ seek_bytes.size(), seek_bytes.data() };
        MDB_val v{ 0, nullptr };

        int rc = mdb_cursor_get(cur, &k, &v, MDB_SET_RANGE);
        if (rc == MDB_NOTFOUND) {
            mdb_cursor_close(cur);
            mdb_txn_abort(txn);
            out_err = "not found";
            return false;
        }
        throw_on_mdb_err_(rc, "mdb_cursor_get(MDB_SET_RANGE)");

        if (composite) {
            if (k.mv_size < norm.size() ||
                std::memcmp(k.mv_data, norm.data(), norm.size()) != 0) {
                mdb_cursor_close(cur);
                mdb_txn_abort(txn);
                out_err = "not found";
                return false;
            }
        } else {
            if (k.mv_size != norm.size() ||
                std::memcmp(k.mv_data, norm.data(), norm.size()) != 0) {
                mdb_cursor_close(cur);
                mdb_txn_abort(txn);
                out_err = "not found";
                return false;
            }
        }

        std::uint64_t rec = 0;
        if (!decode_recno_from_kv_(k, v, rec)) {
            mdb_cursor_close(cur);
            mdb_txn_abort(txn);
            out_err = "bad recno encoding";
            return false;
        }

        mdb_cursor_close(cur);
        mdb_txn_abort(txn);

        out_recno = rec;
        return true;
    } catch (const std::exception& e) {
        if (cur) mdb_cursor_close(cur);
        if (txn) mdb_txn_abort(txn);
        out_err = e.what();
        return false;
    }
}

bool CdxBackend::stepOrdered(const Key& baseKey, RecNo fromRec, bool forward, int steps,
                             RecNo& outRec, bool& out_located) const {
    outRec = 0;
    out_located = false;
    if (!env_ || tag_upper_.empty()) return false;
    if (steps < 1) return false;

    MDB_txn* txn = nullptr;
    MDB_cursor* cur = nullptr;
    try {
        txn = ensure_ro_txn_();

        MDB_dbi dbi = 0;
        unsigned int flags = 0;
        std::string err;
        if (!open_dbi_for_tag_(txn, tag_upper_, dbi, flags, err)) {
            mdb_txn_abort(txn);
            return false;
        }

        const bool composite = (flags & MDB_DUPSORT) == 0;

        throw_on_mdb_err_(mdb_cursor_open(txn, dbi, &cur), "mdb_cursor_open(step)");

        unsigned char rec8[8]{};
        encode_recno_(static_cast<std::uint64_t>(fromRec), rec8);

        MDB_val k{};
        MDB_val v{};
        int rc;

        // Position exactly on the current index entry (baseKey, fromRec).
        std::vector<std::uint8_t> sk;
        if (composite) {
            // Storage key = baseKey || recno8 ; value = recno8.
            sk.assign(baseKey.begin(), baseKey.end());
            sk.insert(sk.end(), rec8, rec8 + 8);
            k.mv_size = sk.size();
            k.mv_data = sk.data();
            rc = mdb_cursor_get(cur, &k, &v, MDB_SET);
        } else {
            // DUPSORT: key = baseKey ; duplicate data value = recno8.
            sk.assign(baseKey.begin(), baseKey.end());
            k.mv_size = sk.size();
            k.mv_data = sk.data();
            v.mv_size = 8;
            v.mv_data = rec8;
            rc = mdb_cursor_get(cur, &k, &v, MDB_GET_BOTH);
        }

        if (rc == MDB_NOTFOUND) {
            // The current record's key no longer matches the index (edited/stale)
            // or the entry is absent. Let the caller fall back.
            mdb_cursor_close(cur);
            mdb_txn_abort(txn);
            return false;
        }
        throw_on_mdb_err_(rc, "mdb_cursor_get(step position)");
        out_located = true; // current entry found

        // Step up to `steps` positions in full cursor order (spans duplicates and
        // key boundaries) on this ONE cursor. Partial-to-boundary: if the order
        // ends before `steps` are taken, keep the farthest record reached (xBase
        // SKIP-to-EOF semantics). This is what makes a large SKIP one seek + N
        // fast cursor advances rather than N re-seeks.
        std::uint64_t landed = 0;
        bool moved = false;
        for (int i = 0; i < steps; ++i) {
            rc = mdb_cursor_get(cur, &k, &v, forward ? MDB_NEXT : MDB_PREV);
            if (rc == MDB_NOTFOUND) break; // order boundary; keep farthest reached
            throw_on_mdb_err_(rc, "mdb_cursor_get(step move)");

            std::uint64_t r = 0;
            if (!decode_recno_local(v.mv_data, v.mv_size, r)) {
                // Fall back to composite key tail if the value was not the recno.
                if (!(composite && k.mv_size >= 8 &&
                      decode_recno_local(static_cast<const unsigned char*>(k.mv_data) + (k.mv_size - 8), 8, r))) {
                    break; // undecodable entry; stop, keep farthest good
                }
            }
            landed = r;
            moved = true;
        }

        mdb_cursor_close(cur);
        mdb_txn_abort(txn);

        if (!moved) return false; // located, but at the order boundary (no move)
        outRec = static_cast<RecNo>(landed);
        return outRec != 0;
    } catch (...) {
        if (cur) mdb_cursor_close(cur);
        if (txn) mdb_txn_abort(txn);
        return false;
    }
}

IIndexBackend::ValueWalk CdxBackend::walkAfter(RecNo from, const Key& fromKey, bool backward,
                                               const std::function<bool(RecNo)>& visit) const {
    if (!env_ || tag_upper_.empty() || fromKey.empty() || from == 0) return ValueWalk::Unsupported;

    MDB_txn* txn = nullptr;
    MDB_cursor* cur = nullptr;
    try {
        txn = ensure_ro_txn_();

        MDB_dbi dbi = 0;
        unsigned int flags = 0;
        std::string err;
        if (!open_dbi_for_tag_(txn, tag_upper_, dbi, flags, err)) {
            mdb_txn_abort(txn);
            return ValueWalk::Unsupported;
        }
        const bool composite = (flags & MDB_DUPSORT) == 0;
        throw_on_mdb_err_(mdb_cursor_open(txn, dbi, &cur), "mdb_cursor_open(walkAfter)");

        unsigned char rec8[8]{};
        encode_recno_(static_cast<std::uint64_t>(from), rec8);
        MDB_val k{};
        MDB_val v{};
        int rc;
        // Position exactly on (fromKey, from), the same two layouts stepOrdered reads.
        std::vector<std::uint8_t> sk(fromKey.begin(), fromKey.end());
        if (composite) {
            sk.insert(sk.end(), rec8, rec8 + 8);
            k.mv_size = sk.size();
            k.mv_data = sk.data();
            rc = mdb_cursor_get(cur, &k, &v, MDB_SET);
        } else {
            k.mv_size = sk.size();
            k.mv_data = sk.data();
            v.mv_size = 8;
            v.mv_data = rec8;
            rc = mdb_cursor_get(cur, &k, &v, MDB_GET_BOTH);
        }
        if (rc == MDB_NOTFOUND) {
            mdb_cursor_close(cur);
            mdb_txn_abort(txn);
            return ValueWalk::Unsupported;   // not in the index: the caller falls back
        }
        throw_on_mdb_err_(rc, "mdb_cursor_get(walkAfter position)");

        for (;;) {
            rc = mdb_cursor_get(cur, &k, &v, backward ? MDB_PREV : MDB_NEXT);
            if (rc == MDB_NOTFOUND) break;   // order boundary
            throw_on_mdb_err_(rc, "mdb_cursor_get(walkAfter move)");
            std::uint64_t r = 0;
            if (!decode_recno_local(v.mv_data, v.mv_size, r)) {
                if (!(composite && k.mv_size >= 8 &&
                      decode_recno_local(static_cast<const unsigned char*>(k.mv_data) + (k.mv_size - 8), 8, r))) {
                    break;   // undecodable entry: stop, as stepOrdered does
                }
            }
            if (!visit(static_cast<RecNo>(r))) break;
        }
        mdb_cursor_close(cur);
        mdb_txn_abort(txn);
        return ValueWalk::Walked;
    } catch (...) {
        if (cur) mdb_cursor_close(cur);
        if (txn) mdb_txn_abort(txn);
        return ValueWalk::Unsupported;
    }
}

// ---- LmdbCursor -----------------------------------------------------------

CdxBackend::LmdbCursor::LmdbCursor(MDB_txn* ro_txn,
                                   MDB_dbi dbi,
                                   bool composite_mode,
                                   std::vector<std::uint8_t> low,
                                   std::vector<std::uint8_t> high,
                                   bool has_low,
                                   bool has_high)
    : dbi_(dbi),
      composite_(composite_mode),
      low_(std::move(low)),
      high_(std::move(high)),
      has_low_(has_low),
      has_high_(has_high) {
    txn_ = ro_txn;
    throw_on_mdb_err_(mdb_cursor_open(txn_, dbi_, &cur_), "mdb_cursor_open(cursor)");
}

CdxBackend::LmdbCursor::~LmdbCursor() {
    if (cur_) mdb_cursor_close(cur_);
    if (txn_) mdb_txn_abort(txn_);
}

static inline bool decode_recno_from_cursor_key(bool composite, const MDB_val& k, const MDB_val& v, std::uint64_t& out) {
    // RECNO64 / O11: the recno is stored full-width (8 bytes, big-endian since
    // KEY_FORMAT 3; see make_storage_*).
    // Decode it as uint64 and carry it out unnarrowed -- truncating to uint32 here
    // silently mis-landed ordered traversal (TOP/BOTTOM/SKIP/materialize) past 2^32.
    std::uint64_t rec64 = 0;
    if (decode_recno_local(v.mv_data, v.mv_size, rec64)) {
        out = rec64;
        return true;
    }
    if (composite && k.mv_size >= 8 &&
        decode_recno_local(static_cast<const unsigned char*>(k.mv_data) + (k.mv_size - 8), 8, rec64)) {
        out = rec64;
        return true;
    }
    return false;
}

static inline void decode_key_out(bool composite, const MDB_val& k, Key& out) {
    if (composite && k.mv_size > 8) {
        key_from_bytes(out, k.mv_data, k.mv_size - 8);
    } else {
        key_from_bytes(out, k.mv_data, k.mv_size);
    }
}

bool CdxBackend::LmdbCursor::first(Key& outKey, RecNo& outRec) {
    started_ = true;

    MDB_val k{0, nullptr}, v{0, nullptr};
    int rc = MDB_NOTFOUND;

    if (has_low_) {
        k.mv_size = low_.size();
        k.mv_data = low_.data();
        rc = mdb_cursor_get(cur_, &k, &v, MDB_SET_RANGE);
    } else {
        rc = mdb_cursor_get(cur_, &k, &v, MDB_FIRST);
    }

    if (rc == MDB_NOTFOUND) return false;
    throw_on_mdb_err_(rc, "cursor first");

    if (!within_bounds_raw(k, low_, high_, has_low_, has_high_)) return false;

    std::uint64_t r = 0;
    if (!decode_recno_from_cursor_key(composite_, k, v, r)) return false;

    decode_key_out(composite_, k, outKey);
    outRec = static_cast<RecNo>(r);
    return true;
}

bool CdxBackend::LmdbCursor::next(Key& outKey, RecNo& outRec) {
    if (!started_) return first(outKey, outRec);

    MDB_val k{0, nullptr}, v{0, nullptr};
    const int rc = mdb_cursor_get(cur_, &k, &v, MDB_NEXT);
    if (rc == MDB_NOTFOUND) return false;
    throw_on_mdb_err_(rc, "cursor next");

    if (!within_bounds_raw(k, low_, high_, has_low_, has_high_)) return false;

    std::uint64_t r = 0;
    if (!decode_recno_from_cursor_key(composite_, k, v, r)) return false;

    decode_key_out(composite_, k, outKey);
    outRec = static_cast<RecNo>(r);
    return true;
}

bool CdxBackend::LmdbCursor::last(Key& outKey, RecNo& outRec) {
    started_ = true;

    MDB_val k{0, nullptr}, v{0, nullptr};
    int rc = MDB_NOTFOUND;

    if (has_high_) {
        k.mv_size = high_.size();
        k.mv_data = high_.data();
        rc = mdb_cursor_get(cur_, &k, &v, MDB_SET_RANGE);
        if (rc == MDB_NOTFOUND) {
            rc = mdb_cursor_get(cur_, &k, &v, MDB_LAST);
        } else {
            if (cmp_lex(k.mv_data, k.mv_size, high_.data(), high_.size()) > 0) {
                rc = mdb_cursor_get(cur_, &k, &v, MDB_PREV);
            }
        }
    } else {
        rc = mdb_cursor_get(cur_, &k, &v, MDB_LAST);
    }

    if (rc == MDB_NOTFOUND) return false;
    throw_on_mdb_err_(rc, "cursor last");

    if (!within_bounds_raw(k, low_, high_, has_low_, has_high_)) return false;

    std::uint64_t r = 0;
    if (!decode_recno_from_cursor_key(composite_, k, v, r)) return false;

    decode_key_out(composite_, k, outKey);
    outRec = static_cast<RecNo>(r);
    return true;
}

bool CdxBackend::LmdbCursor::prev(Key& outKey, RecNo& outRec) {
    if (!started_) return last(outKey, outRec);

    MDB_val k{0, nullptr}, v{0, nullptr};
    const int rc = mdb_cursor_get(cur_, &k, &v, MDB_PREV);
    if (rc == MDB_NOTFOUND) return false;
    throw_on_mdb_err_(rc, "cursor prev");

    if (!within_bounds_raw(k, low_, high_, has_low_, has_high_)) return false;

    std::uint64_t r = 0;
    if (!decode_recno_from_cursor_key(composite_, k, v, r)) return false;

    decode_key_out(composite_, k, outKey);
    outRec = static_cast<RecNo>(r);
    return true;
}

#endif // XINDEX_HAVE_LMDB

// Both flavors: without LMDB seekRecnoUserKey reports an error, which is
// Unsupported here.
IIndexBackend::ValueWalk CdxBackend::walkValue(const std::string& value, bool backward,
                                               const std::function<bool(RecNo)>& visit) const
{
    if (backward) return ValueWalk::Unsupported;
    std::uint64_t hit = 0;
    std::string err;
    if (!seekRecnoUserKey(value, hit, err)) {
        return err == "not found" ? ValueWalk::Absent : ValueWalk::Unsupported;
    }
    if (hit == 0) return ValueWalk::Unsupported;
    // The caller asking for more (a deleted or unconfirmed landing) needs the
    // entries after the hit, which this exact lookup cannot give.
    return visit(static_cast<RecNo>(hit)) ? ValueWalk::Unsupported : ValueWalk::Walked;
}

} // namespace xindex