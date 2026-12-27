// @dottalk.file v1
// subsystem: cnx
// layer: header
// owns: the CNX index backend: ordering, realtime maintenance, save, SET INDEXENGINE SORTED|BPTREE, tree-direct SEEK (DEV-43)
// project: project.x64base.runtime
// lane: XIDX-TXN-02
// owner: member.derald
// status: supported

#pragma once

#include "xindex/index_backend.hpp"
#include "xindex/key_common.hpp"
#include "cnx/cnx_document.hpp"
#include "xindex/cdx_backend.hpp"   // <-- REQUIRED (this defines ITagBackend)
#include "xindex/bptree.hpp"
#include "xindex/sort_key.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace xbase { class DbArea; }

namespace xindex {

class CnxBackend final : public ITagBackend   // ✅ FIXED
{
public:
    CnxBackend(xbase::DbArea& area, std::string cnx_path = {}, std::string tag_upper = {});
    ~CnxBackend() override = default;

    bool open(const std::string& path) override;
    void close() override;

    void setFingerprint(std::uint32_t fp) override { fingerprint_ = fp; }
    bool wasStale() const override { return stale_; }

    void rebuild() override;

    void upsert(const Key& key, RecNo rec) override;
    void erase (const Key& key, RecNo rec) override;

    // Maintains, as of XIDX-TXN-02 M1 (2026-07-31). Before that these were
    // no-ops that set stale_ and returned normally, and this would have been
    // false. Runtime-proven by regression CNXLIVE: after a REPLACE that moves
    // an indexed value, the ordered traversal is correct with NO rebuild
    // between, and L_T6 asserts the maintained ordering is identical to the one
    // a REBUILD produces -- which is the obligation that comes with claiming
    // true here (see IIndexBackend::maintainsIncrementally).
    //
    // SCOPE: this claim is about maintenance across a mutation, NOT durability.
    // Those are separate axes and CNX is the reason the seam has both: from M1
    // until XIDX-TXN-02 M2 the maintained permutation lived only in memory, so
    // the ordering was right all session and reverted on the next load. M2 adds
    // save() below; a caller reasoning about restart asks THAT, not this.
    bool maintainsIncrementally() const override { return true; }

    // XIDX-TXN-02 M2 -- persist the maintained permutation.
    //
    // Append-and-switch: serialize each mutated tag to a fresh RUN1 block,
    // append it, repoint that tag's root_page_off, then write the tag
    // directory. The directory write is the single commit point, so a failure
    // before it leaves the previous block still referenced and intact. This is
    // shadow paging, and it is the same sequence rebuild() already performs --
    // which is why it is the mechanism rather than temp-plus-rename: it needs
    // no rename primitive, and ramfs has none (it has no truncate either).
    bool save(std::string* err = nullptr) override;
    bool refresh(std::string* err = nullptr) override;

    // Classic CNX stores record numbers in 4 bytes -- 32-bit ceiling (RECNO64).
    std::uint64_t maxRecordNumber() const override { return UINT32_MAX; }

    // Keyed lookup on a KEYLESS index (2026-12-08, DEV-43 section 9). A RUN1
    // payload stores no keys, so this binary-searches the permutation and
    // compares the value against the LIVE field of the record at each probe,
    // through the same derive/compare rules rebuild and upsert use -- so a
    // lookup can never disagree with the order. Returns a cursor from the
    // lower bound (first entry not below the value) to the bottom; an empty
    // cursor when the value cannot be located by key. A realtime DELETE takes
    // a record out of the permutation (measured 2026-12-08: 6 entries -> 5),
    // but one deleted before the last build may be in it: the caller skips
    // deleted records.
    std::unique_ptr<Cursor> seek(const Key& key) const override;

    // The lower bound itself, for callers that need to look either side of it
    // (SEEK under SET NEAR on a descending order). False -- caller falls back
    // to a scan -- when there is no active tag, the tag names no field, the
    // index is stale, the value does not derive under the field's type (a
    // blank needle, text for a numeric field, a date that is not YYYYMMDD), or
    // a probe cannot be read. Leaves the record pointer where it found it.
    bool lowerBoundLive(const std::string& value, std::size_t& out_pos) const;

    // Ordered walk from the lower bound of `value` (tree-direct SEEK, approved
    // 2026-12-13 as the first step before INDEXENGINE AUTO). Forward visits the
    // first entry at or after the value, then the next ones in order; backward
    // visits the entry just BEFORE the bound, then earlier ones (descending SET
    // NEAR). visit(recno) returns true to keep walking. Same false cases as
    // lowerBoundLive. Under BPTREE, once the active tag has a session tree,
    // the bound comes from the tree: its keys are in memory, so there are no
    // record reads for the bound and no O(n) refresh of the permutation after
    // edits. Otherwise it is lowerBoundLive + recnoAt, exactly as before.
    bool walkFrom(const std::string& value, bool backward,
                  const std::function<bool(RecNo)>& visit) const;
    // IIndexBackend's neutral form of walkFrom (scoping doc section 14):
    // Walked when walkFrom answered, Unsupported when it could not.
    ValueWalk walkValue(const std::string& value, bool backward,
                        const std::function<bool(RecNo)>& visit) const override;
    // Order walks (section 16). Under BPTREE they walk the session tree's
    // leaf chain: no O(n) refresh of the permutation after edits, and
    // walkAfter finds `from` through its key in O(log n) (the tree is built on
    // first use). Under SORTED walkAll reads the permutation as before and
    // walkAfter is Unsupported (the caller's walk is unchanged).
    ValueWalk walkAll(bool backward, const std::function<bool(RecNo)>& visit) const override;
    ValueWalk walkAfter(RecNo from, const Key& fromKey, bool backward,
                        const std::function<bool(RecNo)>& visit) const override;
    std::size_t entryCount() const;
    RecNo recnoAt(std::size_t pos) const;   // 0 when pos is out of range
    std::unique_ptr<Cursor> scan(const Key& low, const Key& high) const override;

    // REQUIRED by ITagBackend
    void setTag(const std::string& tag_upper) override;
    std::string activeTag() const override;

    bool selectTag(const std::string& tag_upper);
    std::vector<std::string> listTags() const;

    const std::filesystem::path& path() const noexcept { return cnx_path_; }

    // The document. Under SET INDEXENGINE TO BPTREE the session trees are the
    // ordering authority, so a reader of the payloads gets them brought up to
    // date first (sync_payloads_). Every ordered traversal (order_iterator.cpp)
    // reads the order through here, which is why it needed no change: under
    // SORTED this is the same plain accessor it always was.
    const CnxDocument& document() const;
    CnxDocument& document();

    // Engine latched at the last attach (open / tag select): "SORTED" or
    // "BPTREE". Diagnostics and regressions read this.
    std::string engineName() const override;

    // Ruling B-j (owner 2026-12-13): a DTSCHEMA 4 posture records each CNX
    // area's engine as `engine=` on its AREA line, and WORKSPACE LOAD pins
    // that area to it. The pin is OWNED by the area's IndexManager (it must
    // outlive this backend: SET ORDER reopens it), which calls pinEngine on
    // every backend it opens for the pinned container. While pinned, every
    // attach latches the pinned engine instead of the session setting.
    void pinEngine(bool bptree);
    void unpinEngine();
    bool enginePinned() const override { return engine_pin_ >= 0; }

    // INDEXBENCH (ruling B-k). Under BPTREE, build the active tag's session
    // tree now instead of at the first edit, so a benchmark can time "build"
    // honestly. No-op under SORTED. False when the tree could not be built.
    bool prepareEngine();

    // Shape of the active tag's session tree; false under SORTED or before
    // the tree exists.
    bool treeStats(int& height, std::size_t& nodes) const;

    void invalidate();

private:
    class CnxCursor;

    // ---- SET INDEXENGINE TO BPTREE (B+tree reuse step 3) --------------------
    //
    // One session tree per tag, keyed by the SAME sortkey::Entry and ordered by
    // the SAME sortkey::less that REBUILD sorts with. That is the whole
    // correctness argument: the tree cannot disagree with a rebuild about
    // order, because there is no second encoding to drift. Entry carries the
    // recno, so the order is total and duplicates of a value keep record order.
    //
    // key_of maps recno -> the Entry it was inserted under. Erase needs it: by
    // the time the commit seam erases a REPLACEd record, the live field already
    // holds the NEW value, so the old key cannot be re-derived from the table.
    //
    // payload_behind says the tag's InxPayload (the permutation the SORTED
    // path, save() and every positional reader use) no longer matches the
    // tree. It is brought up to date lazily -- once per batch of edits, not
    // once per edit -- by sync_payload_.
    struct EntryLess {
        sortkey::Kind kind{sortkey::Kind::Other};
        bool operator()(const sortkey::Entry& a, const sortkey::Entry& b) const
        {
            return sortkey::less(a, b, kind);
        }
    };
    struct TagTree {
        TagTree(int order, EntryLess less) : tree(order, less) {}
        BasicBPlusTree<EntryLess, sortkey::Entry> tree;
        std::unordered_map<std::uint64_t, sortkey::Entry> key_of{};
        bool payload_behind{false};
    };

    void latch_engine_();
    TagTree* ensure_tree_(CnxTag& tag, const std::string& tag_name,
                          int field1, sortkey::Kind kind);
    void sync_payload_(CnxTag& tag) const;
    void sync_payloads_() const;
    void drop_trees_() noexcept;
    bool upsert_tree_(CnxTag& tag, const std::string& tag_name, RecNo rec);
    bool erase_tree_(CnxTag& tag, const std::string& tag_name, RecNo rec);

private:
    xbase::DbArea& area_;
    std::filesystem::path cnx_path_{};

    CnxDocument doc_{};
    std::string active_tag_upper_{};

    std::uint32_t fingerprint_{0};
    bool stale_{false};

    // Tags whose in-memory permutation has been mutated since the last load or
    // save. Only these are re-appended, so an untouched tag keeps its existing
    // block and its root_page_off: a save costs the tags that changed, not the
    // container. Empty means save() has nothing to do and returns success
    // without opening the file at all.
    std::set<std::string> dirty_tags_{};

    // OI-102: the container as this document was loaded from it or last saved
    // to it. A different one on disk means another program saved since.
    std::string loaded_state_{};
    bool load_document_(std::string* err);
    bool merge_foreign_save_(bool all_tags, std::string* err);
    void rebuild_locked_();

    bool engine_bptree_{false};
    int  engine_pin_{-1};        // B-j: -1 none, 0 SORTED, 1 BPTREE
    mutable std::map<std::string, std::unique_ptr<TagTree>> trees_{};

private:
    static std::string upper_copy_ascii_(std::string s);

    const CnxTag* activeTag_() const noexcept;
    CnxTag* activeTag_() noexcept;
};

} // namespace xindex