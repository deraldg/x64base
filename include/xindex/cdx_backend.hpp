// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns: the CDX index backend (LMDB-backed tags) behind IIndexBackend; map growth on the write path
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// include/xindex/cdx_backend.hpp
#pragma once
/**
 * @file xindex/cdx_backend.hpp
 * @brief CDX container backend implemented as an LMDB environment (<container>.cdx.d) with one named DB per TAG.
 *
 * Ownership:
 *   DbArea -> IndexManager -> CdxBackend -> MDB_env*
 *
 * Notes:
 * - To avoid MDB_BAD_RSLOT from nested read-only transactions, this backend keeps a single shared RO transaction
 *   (ro_txn_) per backend instance. All cursor operations and LMDB SEEK reuse that transaction.
 * - Write transactions are created per-operation (future incremental maintenance).
 */
#include "xindex/index_backend.hpp"

#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// WM-8b (AIF-177): the build mode decides, not whether the header happens to
// be visible. A machine-wide vcpkg integration puts lmdb.h on every MSBuild
// include path and auto-links lmdb.lib, so a LEGACY build (the ODBC driver)
// silently compiled the LMDB backend and then could not load without lmdb.dll.
#if DOTTALK_WITH_INDEX && __has_include(<lmdb.h>)
  #include <lmdb.h>
  #define XINDEX_HAVE_LMDB 1
#else
  #define XINDEX_HAVE_LMDB 0
  struct MDB_env;
  struct MDB_txn;
  struct MDB_cursor;
  using MDB_dbi = unsigned int;
  struct MDB_val { size_t mv_size; void* mv_data; };
#endif

namespace xbase { class DbArea; }

namespace xindex {

struct ITagBackend : public IIndexBackend {
    virtual void setTag(const std::string& tag_upper) = 0;
    virtual std::string activeTag() const = 0;
};

class CdxBackend final : public ITagBackend {
public:
    CdxBackend(xbase::DbArea& area, std::string cdx_container_path);
    ~CdxBackend() override;

    CdxBackend(const CdxBackend&)            = delete;
    CdxBackend& operator=(const CdxBackend&) = delete;

    bool open(const std::string& path) override;
    void close() override;

    void setFingerprint(std::uint32_t fp) override { fingerprint_ = fp; }
    bool wasStale() const override { return stale_; }

    void rebuild() override;

    void upsert(const Key& key, RecNo rec) override;
    void erase (const Key& key, RecNo rec) override;

    // Maintains. CDX-over-LMDB has a full runtime lifecycle: key-field
    // mutations, append, delete and recall all run through the mutation hooks,
    // and COMMIT is documented as deliberately NOT rebuilding it
    // (cmd_commit.cpp header). This is the reference implementation the other
    // backends are measured against.
    bool maintainsIncrementally() const override { return true; }

    std::unique_ptr<Cursor> seek(const Key& key) const override;
    std::unique_ptr<Cursor> scan(const Key& low, const Key& high) const override;

    void setTag(const std::string& tag_upper) override;
    std::string activeTag() const override { return tag_upper_; }
    // Select no tag: the state open() leaves (natural order, open for upkeep).
    // with_tag_switched_ calls it to put "no tag" back (2026-12-19 PT).
#if XINDEX_HAVE_LMDB
    void clearTag() noexcept { tag_upper_.clear(); dbi_ = 0; dbi_flags_ = 0; composite_mode_ = true; }
#else
    void clearTag() noexcept { tag_upper_.clear(); }
#endif

    // Diagnostics helpers (CLI)
#if XINDEX_HAVE_LMDB
    bool isOpen() const noexcept { return env_ != nullptr; }
    bool compositeMode() const noexcept { return composite_mode_; }
#else
    bool isOpen() const noexcept { return false; }
    bool compositeMode() const noexcept { return false; }
#endif
    const std::string& envDir() const noexcept { return env_dir_; }

    // True when the env holds a built tag of this name with at least one key.
    // openCdx asks it of each numeric field before trusting an env whose
    // sidecar predates numeric keys (cdx_meta.hpp key_format).
    bool hasNonEmptyTag(const std::string& tag_upper) const;

    // True when ANY tag in the env holds at least one key. openCdx asks it of
    // an env whose sidecar predates KEY_FORMAT 3 (lmdb_key.hpp): every tag's
    // keys end in the record number, so every built tag has the old tie order.
    bool anyNonEmptyTag() const;

    // The names of the tags that hold at least one key (only the first when
    // first_only). openCdx resolves each to its field to find a T tag built
    // before KEY_FORMAT 4.
    std::vector<std::string> nonEmptyTags(bool first_only = false) const;

    bool seekRecnoUserKey(const std::string& user_key, std::uint64_t& out_recno, std::string& out_err) const;

    // IIndexBackend's keyed value walk (scoping doc section 14), over the
    // exact LMDB lookup above. Forward only: an exact hit is visited once and
    // the walk is Walked if the caller stopped there; a confirmed miss is
    // Absent; a backward walk, a caller wanting the entries past the hit, or
    // any lookup error is Unsupported (the caller's linear walk answers, as
    // SEEK and INDEXSEEK always did here).
    ValueWalk walkValue(const std::string& value, bool backward,
                        const std::function<bool(RecNo)>& visit) const override;

    // Ordered relative step. Locate the exact index entry (baseKey, fromRec) and
    // move `steps` positions (>=1) forward/backward in full index (cursor) order
    // on a single cursor, returning the landing record number. All-or-nothing.
    // `out_located` is set true once the current entry was found, so the caller
    // can distinguish an order boundary (located, no move) from a lookup miss
    // (not located -> caller may fall back). O(log n + steps).
    bool stepOrdered(const Key& baseKey, RecNo fromRec, bool forward, int steps,
                     RecNo& outRec, bool& out_located) const;

    // IIndexBackend's order walk from a record (index object ruling I-c,
    // 2026-12-14 PT): position exactly on (fromKey, from) like stepOrdered,
    // then visit the neighbours on the same cursor until `visit` stops or the
    // order ends. Read-only. Unsupported on an empty key, or when the entry is
    // not in the index (an edited or stale key): the caller falls back.
    ValueWalk walkAfter(RecNo from, const Key& fromKey, bool backward,
                        const std::function<bool(RecNo)>& visit) const override;

    // Bulk write mode. While a bulk transaction is open, erase()/upsert() append
    // to it and do NOT commit per call; the caller commits once via commitBulk().
    // Turns a bulk DELETE/RECALL from N per-row LMDB commits (one fsync each)
    // into O(1) commits. Multi-tag safe (each op opens its tag DBI in the shared
    // txn). beginBulk is idempotent; on any error the caller should abortBulk()
    // and treat the index as needing a rebuild.
    bool beginBulk(std::string* err);
    bool commitBulk(std::string* err);
    void abortBulk() noexcept;
    bool inBulk() const noexcept;

private:
    xbase::DbArea& area_;

    std::string cdx_path_;
    std::string env_dir_;

    std::string tag_upper_;
    std::uint32_t fingerprint_{0};
    bool stale_{false};

#if XINDEX_HAVE_LMDB
    MDB_env* env_{nullptr};
    bool env_open_{false};

    // One shared read-only transaction per backend (prevents MDB_BAD_RSLOT from nested ro txns).
    mutable MDB_txn* ro_txn_{nullptr};

    // Non-null while a bulk write op batches erase/upsert into one transaction.
    MDB_txn* bulk_txn_{nullptr};

    // dbi cache by tag name (upper)
    std::unordered_map<std::string, MDB_dbi> dbis_{};
    MDB_dbi dbi_{0};
    unsigned int dbi_flags_{0};
    bool composite_mode_{true};

    static void throw_on_mdb_err_(int rc, const char* what);
    // OI-076: the single-transaction bodies of rebuild/upsert/erase. The
    // public methods retry one of these once after growing a full map.
    void rebuild_once_();
    void upsert_once_(const Key& key, RecNo rec);
    void erase_once_(const Key& key, RecNo rec);

    static std::string trim_copy_(const std::string& s);
    static std::string upper_copy_(std::string s);
    static void rtrim_lmdb_key_(std::string& s);
    static std::string norm_key_(std::string s);

    // AIF-169 P4: the 1-based field the active tag keys (0 if none), and
    // whether that field's keys carry the NULL class byte (xindex/null_key.hpp).
    int  tag_field1_() const;
    bool tag_keys_carry_class_() const;

    static void encode_recno_(std::uint64_t v, unsigned char out8[8]);
    static bool decode_recno_(const void* p, size_t n, std::uint64_t& out);

    static std::string bytes_to_string_(const MDB_val& v);

    bool open_env_dir_(const std::string& env_dir, std::string* err);
    void close_env_() noexcept;

    MDB_txn* ensure_ro_txn_() const;
    void reset_ro_txn_() const noexcept;

    MDB_txn* begin_rw_txn_() const;
    static void end_txn_abort_(MDB_txn* txn) noexcept;
    static void end_txn_commit_(MDB_txn* txn);

    bool open_dbi_for_tag_(MDB_txn* txn,
                           const std::string& tag_upper,
                           MDB_dbi& out_dbi,
                           unsigned int& out_flags,
                           std::string& err) const;

    std::string base_key_from_kv_(const MDB_val& k) const;
    bool decode_recno_from_kv_(const MDB_val& k, const MDB_val& v, std::uint64_t& out_recno) const;

    class LmdbCursor final : public Cursor {
    public:
        LmdbCursor(MDB_txn* ro_txn,
                   MDB_dbi dbi,
                   bool composite_mode,
                   std::vector<std::uint8_t> low,
                   std::vector<std::uint8_t> high,
                   bool has_low,
                   bool has_high);
        ~LmdbCursor() override;

        bool first(Key& outKey, RecNo& outRec) override;
        bool next (Key& outKey, RecNo& outRec) override;
        bool last (Key& outKey, RecNo& outRec) override;
        bool prev (Key& outKey, RecNo& outRec) override;

    private:
        MDB_dbi  dbi_{0};
        bool composite_{true};

        MDB_txn* txn_{nullptr};  // non-owning; owned by CdxBackend::ro_txn_
        MDB_cursor* cur_{nullptr};

        bool started_{false};

        std::vector<std::uint8_t> low_{};
        std::vector<std::uint8_t> high_{};
        bool has_low_{false};
        bool has_high_{false};
    };
#else
    void close_env_() noexcept {}
#endif
};

} // namespace xindex
