// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns: index manager: opens and maintains a table's indexes, structural CDX/CNX upkeep, CNX engine recorded in DTSCHEMA 4
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
/**
 * @file index_manager.hpp
 * @brief Per-DbArea index ownership + legacy shim used by src/xindex/cli_wrappers.cpp.
 *
 * Current direction:
 *   - Keep the OO API primary.
 *   - Let callers mutate indexes through IndexManager lifecycle hooks.
 *   - Preserve legacy xbase call sites that still pass only recno.
 *   - For now, keyed lifecycle hooks operate only on the currently active backend/tag.
 *   - Multi-tag container maintenance is now available through snapshot helpers.
 */
#include "xindex/index_backend.hpp"
#include "xindex/cdx_backend.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace xindex {

class IndexManager final {
public:
    struct Spec final {
        std::string cdx;
        std::string tag;
    };

    struct ActiveState final {
        Spec spec_;
        const Spec& spec() const noexcept { return spec_; }
    };

    // Snapshot of keys across one or more tags.
    struct DeleteSnapshotEntry final {
        std::string tag_upper;
        Key key;
    };
    using DeleteSnapshot = std::vector<DeleteSnapshotEntry>;

    explicit IndexManager(xbase::DbArea& area);
    ~IndexManager();

    IndexManager(const IndexManager&)            = delete;
    IndexManager& operator=(const IndexManager&) = delete;

    // ---- OO core API -------------------------------------------------------
    void close() noexcept;

    bool openCdx(const std::string& cdx_container_path,
                 const std::string& tag_upper = {},
                 std::string* err = nullptr);

    bool openCnx(const std::string& cnx_path,
                 const std::string& tag_upper = {},
                 std::string* err = nullptr);

    bool setTag(const std::string& tag_upper, std::string* err = nullptr);
    // Select no tag on the LMDB CDX backend (the state openCdx(path, "")
    // leaves); other backends always report a tag and are left as they are.
    void clearTag() noexcept;

    bool isCdx() const noexcept;
    bool isCnx() const noexcept;
    bool hasBackend() const noexcept { return static_cast<bool>(backend_); }
    const std::string& containerPath() const noexcept { return container_path_; }
    std::string activeTag() const;

    IIndexBackend* backend() noexcept { return backend_.get(); }
    const IIndexBackend* backend() const noexcept { return backend_.get(); }

    // Ruling B-j (owner 2026-12-13): WORKSPACE LOAD pins THIS AREA's CNX
    // container to the engine its posture recorded (`engine=` on the AREA
    // line). The pin lives here, on the area's manager, and not on the
    // backend, because SET ORDER closes and reopens the backend on every tag
    // change; every openCnx of the SAME container re-applies it. Opening a
    // different container clears it, and it dies with the manager when the
    // table closes. Under it the session's SET INDEXENGINE does not reach
    // this area.
    void pinCnxEngine(const std::string& cnx_path, bool bptree);
    int  cnxEnginePin() const noexcept { return pin_engine_; }   // -1, 0 SORTED, 1 BPTREE

    // Capability passthrough -- see IIndexBackend::maintainsIncrementally.
    // Ask THIS, not isCdx()/isCnx(), when deciding between incremental
    // maintenance and a rebuild.
    //
    // No backend attached returns false: there is nothing to maintain, so a
    // caller choosing a policy should take the legacy path rather than assume
    // the index is being kept correct by someone else.
    bool maintainsIncrementally() const noexcept {
        return backend_ && backend_->maintainsIncrementally();
    }

    // Durability passthrough -- see IIndexBackend::save. Separate question from
    // maintainsIncrementally() above: that one asks whether the index stays
    // correct across a mutation, this one asks whether that correctness has
    // been written down.
    //
    // No backend attached returns TRUE, and the asymmetry with
    // maintainsIncrementally() (which returns false) is intended: there, the
    // caller must be told to do the work itself; here, there is genuinely
    // nothing to persist, and reporting a failure would be a false alarm.
    // OI-102: take over what another program saved. Call before maintaining.
    bool refreshIndex(std::string* err = nullptr) {
        return backend_ ? backend_->refresh(err) : true;
    }

    bool saveIndex(std::string* err = nullptr) {
        return backend_ ? backend_->save(err) : true;
    }

    // RECNO64 capability report. Largest record number the active backend can hold
    // without truncation (full 64-bit when no backend is attached). Callers indexing
    // a record beyond a legacy 32-bit backend's capacity should gate on
    // recordNumberFitsBackend() and reject with a clear error rather than truncate.
    std::uint64_t backendMaxRecordNumber() const noexcept {
        return backend_ ? backend_->maxRecordNumber() : UINT64_MAX;
    }
    bool recordNumberFitsBackend(RecNo rec) const noexcept {
        return rec <= backendMaxRecordNumber();
    }

    std::unique_ptr<Cursor> seek(const Key& key) const;
    std::unique_ptr<Cursor> scan(const Key& low, const Key& high) const;

    bool lmdbSeekUserKey(const std::string& user_key,
                         std::uint64_t& out_recno,
                         std::string& out_err) const;

    // ---- Canonical active-tag key helpers ---------------------------------
    int  activeTagFieldIndex1() const;
    bool activeTagMatchesField(int field1) const;

    Key buildActiveTagBaseKeyFromString(const std::string& raw_value) const;
    Key buildActiveTagBaseKeyFromCurrentRecord() const;

    // ---- Multi-tag snapshot/apply helpers ---------------------------------
    DeleteSnapshot capture_delete_snapshot_for_current_record() const;
    bool apply_delete_snapshot(const DeleteSnapshot& snap, RecNo rec);
    bool apply_replace_snapshot(const DeleteSnapshot& before,
                                const DeleteSnapshot& after,
                                RecNo rec);
    bool apply_insert_snapshot(const DeleteSnapshot& snap, RecNo rec);

    // Order generation (2026-12-14 PT, scoping doc section 15): counts every
    // index mutation through this manager (insert, replace, delete snapshot)
    // and every backend close/reopen. A cache of the order's record list
    // (order_nav's SKIP cache) is current only while this has not moved;
    // REPLACE changes the order without changing RECCOUNT(), so the record
    // count alone cannot tell.
    std::uint64_t orderGeneration() const noexcept { return edits_; }

    // ---- Bulk write batching (CDX only) -----------------------------------
    // Batches per-row erase/upsert index writes into one LMDB transaction for a
    // bulk DELETE/RECALL. No-op / false for non-CDX backends (they keep their
    // per-row behavior). Caller: beginBulkWrite() -> loop -> commitBulkWrite();
    // abortBulkWrite() on error, then treat the index as needing a rebuild.
    bool beginBulkWrite(std::string* err = nullptr);
    bool commitBulkWrite(std::string* err = nullptr);
    void abortBulkWrite() noexcept;

    // ---- OO mutation wrappers ---------------------------------------------
    bool replace_active_field_value(int field1,
                                    const std::string& old_value,
                                    const std::string& new_value,
                                    RecNo rec);

    bool append_active_field_value(int field1,
                                   const std::string& value,
                                   RecNo rec);

    bool delete_active_field_value(int field1,
                                   const std::string& value,
                                   RecNo rec);

    // ---- Legacy shim API ---------------------------------------------------
    bool set_active(const std::string& tagName);
    std::optional<ActiveState> active() const;
    bool has_active() const { return hasBackend(); }
    void clear_active() { close(); }
    std::vector<std::string> listTags() const;
    bool load_for_table(const std::string& path_or_dbf);
    bool load_json(const std::string& inx_path);
    void set_direction(bool /*descending*/) noexcept {}

    // ---- Record lifecycle hooks -------------------------------------------
    void on_append(const Key& key, RecNo rec) {
        if (!backend_) return;
        backend_->upsert(key, rec);
    }

    void on_delete(const Key& key, RecNo rec) {
        if (!backend_) return;
        backend_->erase(key, rec);
    }

    void on_replace(const Key& old_key,
                    const Key& new_key,
                    RecNo rec) {
        if (!backend_) return;
        if (old_key == new_key) return;

        backend_->upsert(new_key, rec);
        try {
            backend_->erase(old_key, rec);
        } catch (...) {
            try {
                backend_->erase(new_key, rec);
            } catch (...) {
            }
            throw;
        }
    }

    // ---- Legacy compatibility overloads -----------------------------------
    void on_append(RecNo /*rec*/) {}
    void on_delete(RecNo /*rec*/) {}
    void on_replace(RecNo /*rec*/) {}

private:
    xbase::DbArea& area_;
    std::unique_ptr<IIndexBackend> backend_{};
    std::string container_path_{};
    std::string tag_upper_{};
    std::string pin_path_{};        // B-j: container the engine pin is for
    int         pin_engine_{-1};    // B-j: -1 none, 0 SORTED, 1 BPTREE
    std::uint64_t edits_{0};        // orderGeneration()

    // DQ-0050 (2026-12-17 PT): the tags a CDX container DECLARES, read from its tag
    // directory (cdxfile::read_tagdir, as CDX TAGS reads it), cached and re-read when
    // the .cdx file changes. Index upkeep walks these, not the field names: a tag on a
    // field longer than 10 bytes is named by the field's descriptor token
    // (CUSTOMER_C for Customer_Code), which no field name equals. Empty when the
    // directory cannot be read; callers then fall back to the field names.
    std::vector<std::string> cdx_tag_names_() const;
    mutable std::string tagdir_path_{};
    mutable std::int64_t tagdir_stamp_{0};
    mutable std::uintmax_t tagdir_size_{0};
    mutable std::vector<std::string> tagdir_names_{};

    void apply_engine_pin_();
    static std::string to_upper_copy_ascii_(std::string s);
};

} // namespace xindex