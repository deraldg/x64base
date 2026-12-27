// @dottalk.file v1
// subsystem: xindex
// layer: helper
// owns: the CNX index backend: ordering, realtime maintenance, save, SET INDEXENGINE SORTED|BPTREE, BPTBULK, tree-direct SEEK (DEV-43)
// project: project.x64base.runtime
// lane: XIDX-TXN-02
// owner: member.derald
// status: supported

#include "cnx/cnx_backend.hpp"

#include "xbase.hpp"
#include "xbase_locks.hpp"
#include "xbase/ramfs.hpp"
#include "xbase_field_getters.hpp"   // AIF-157: the ONE field resolver
#include "cnx/cnx.hpp"
#include "xindex/null_key.hpp"   // AIF-169 P4: NULL sorts first
#include "xindex/sort_key.hpp"   // shared with EDU IDX typed keys
#include "xindex/index_engine.hpp"   // SET INDEXENGINE (B+tree reuse step 3)

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace xindex {

namespace {

static void append_u32_le_(std::vector<std::uint8_t>& out, std::uint32_t v)
{
    out.push_back(static_cast<std::uint8_t>( v        & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >>  8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

static std::string upper_copy_ascii_local_(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

// AIF-157 -- ONE RESOLVER. This was a byte-for-byte copy of the same hand-rolled
// matcher in cdx_native_backend.cpp, which is how the tree came to hold FIVE
// answers to "which field does this tag name": the standard resolver
// (xfg::resolve_field_index_std, used by REPLACE, LOCATE, ADDTAG, TUPLE and the
// expression evaluator), BUILDLMDB's textio::ieq loop, IndexManager's untrimmed
// compare, and this function twice.
//
// It matters most HERE. CNX is the backend that gained realtime maintenance
// (XIDX-TXN-02 M1), so this resolver is consulted on the upsert path of every
// indexed edit -- see tag_field_and_kind_ below, whose caller sets stale_ and
// returns when this reports 0. A tag named by its x64 descriptor-token alias,
// which ADDTAG accepts and REPLACE resolves, reported 0 here and took the
// "cannot maintain" branch on a backend that can.
static int field_index_for_tag_(const xbase::DbArea& A, const std::string& tag_upper)
{
    try {
        const int idx0 = xfg::resolve_field_index_std(A, tag_upper);
        if (idx0 >= 0) return idx0 + 1; // 1-based
    } catch (...) {
    }
    return 0;
}

// The ordering rules live in xindex/sort_key.hpp, shared with the EDU IDX sort
// lab's typed keys (2026-12-08). These local names are kept so the REBUILD,
// realtime and keyed-SEEK paths below read exactly as they did.
using SortKind_ = sortkey::Kind;
using SortEntry_ = sortkey::Entry;

static SortKind_ sort_kind_for_field_type_(char t)
{
    return sortkey::kind_for_field_type(t);
}

static SortEntry_ derive_sort_entry_(const std::string& raw,
                                     SortKind_ kind,
                                     std::uint64_t recno,
                                     bool is_null)
{
    return sortkey::derive(raw, kind, recno, is_null);
}

static bool sort_entry_less_(const SortEntry_& a, const SortEntry_& b, SortKind_ kind)
{
    return sortkey::less(a, b, kind);
}

// Read ONE record's key. Moves the record pointer, so every caller saves and
// restores it. Verifies the landing recno rather than trusting gotoRec's return
// type, so a refused seek cannot silently key off the wrong record.
static bool read_sort_entry_for_recno_(xbase::DbArea& A,
                                       int field1,
                                       SortKind_ kind,
                                       std::uint64_t recno,
                                       SortEntry_& out)
{
    if (recno == 0) return false;

    (void)A.gotoRec(static_cast<int>(recno));
    if (A.recno() != static_cast<int>(recno)) return false;

    std::string raw;
    try {
        raw = A.get(field1);
    } catch (...) {
        raw.clear();
    }

    out = derive_sort_entry_(raw, kind, recno, xindex::nullkey::cell_is_null(A, field1));
    return true;
}

// Resolve a tag to its 1-based field index and sort kind. Returns false when the
// tag names no field on this table, which is the one case realtime maintenance
// legitimately cannot serve.
static bool tag_field_and_kind_(xbase::DbArea& A,
                                const std::string& tag_upper,
                                int& out_field1,
                                SortKind_& out_kind)
{
    out_field1 = field_index_for_tag_(A, tag_upper);
    if (out_field1 <= 0) return false;

    try {
        const auto defs = A.fields();
        if (static_cast<std::size_t>(out_field1) > defs.size()) return false;
        out_kind = sort_kind_for_field_type_(defs[static_cast<std::size_t>(out_field1 - 1)].type);
    } catch (...) {
        return false;
    }

    return true;
}

static std::vector<std::uint32_t> collect_sorted_recnos_for_tag_(xbase::DbArea& A,
                                                                  const std::string& tag_upper)
{
    std::vector<std::uint32_t> out;

    const int field1 = field_index_for_tag_(A, tag_upper);
    if (field1 <= 0) {
        return out;
    }

    const auto defs = A.fields();
    const auto& fdef = defs[static_cast<std::size_t>(field1 - 1)];
    const SortKind_ kind = sort_kind_for_field_type_(fdef.type);

    std::vector<SortEntry_> rows;
    rows.reserve(static_cast<std::size_t>(A.recCount()));

    if (A.top()) {
        do {
            const int rn = A.recno();
            if (rn <= 0) continue;

            std::string raw;
            try {
                raw = A.get(field1);
            } catch (...) {
                raw.clear();
            }

            rows.push_back(derive_sort_entry_(raw, kind, static_cast<std::uint64_t>(rn),
                                              xindex::nullkey::cell_is_null(A, field1)));
        } while (A.skip(1));
    }

    std::stable_sort(rows.begin(), rows.end(),
        [kind](const SortEntry_& a, const SortEntry_& b) {
            return sort_entry_less_(a, b, kind);
        });

    out.reserve(rows.size());
    for (const auto& r : rows) {
        out.push_back(r.recno);
    }

    return out;
}

static std::string key_to_string_safe(const Key& k)
{
    return std::string(k.begin(), k.end());
}

} // namespace

class CnxBackend::CnxCursor final : public Cursor {
public:
    CnxCursor(const InxPayload* payload,
              std::optional<std::size_t> first_pos,
              std::optional<std::size_t> last_pos)
        : payload_(payload), first_pos_(first_pos), last_pos_(last_pos)
    {
    }

    bool first(Key& outKey, RecNo& outRec) override
    {
        if (!payload_ || !first_pos_ || !last_pos_ || *first_pos_ > *last_pos_) {
            valid_ = false;
            return false;
        }
        pos_ = *first_pos_;
        valid_ = true;
        return fill_(outKey, outRec);
    }

    bool next(Key& outKey, RecNo& outRec) override
    {
        if (!valid_ || !payload_ || !last_pos_) return false;
        if (pos_ >= *last_pos_) {
            valid_ = false;
            return false;
        }
        ++pos_;
        return fill_(outKey, outRec);
    }

    bool last(Key& outKey, RecNo& outRec) override
    {
        if (!payload_ || !first_pos_ || !last_pos_ || *first_pos_ > *last_pos_) {
            valid_ = false;
            return false;
        }
        pos_ = *last_pos_;
        valid_ = true;
        return fill_(outKey, outRec);
    }

    bool prev(Key& outKey, RecNo& outRec) override
    {
        if (!valid_ || !payload_ || !first_pos_) return false;
        if (pos_ <= *first_pos_) {
            valid_ = false;
            return false;
        }
        --pos_;
        return fill_(outKey, outRec);
    }

private:
    bool fill_(Key& outKey, RecNo& outRec)
    {
        if (!payload_ || pos_ >= payload_->size()) return false;
        const auto& e = payload_->entryAt(pos_);
        outKey = Key{};
        outRec = static_cast<RecNo>(e.recno);
        return true;
    }

private:
    const InxPayload* payload_{nullptr};
    std::optional<std::size_t> first_pos_{};
    std::optional<std::size_t> last_pos_{};
    std::size_t pos_{0};
    bool valid_{false};
};

std::string CnxBackend::upper_copy_ascii_(std::string s)
{
    return upper_copy_ascii_local_(std::move(s));
}

CnxBackend::CnxBackend(xbase::DbArea& area, std::string cnx_path, std::string tag_upper)
    : area_(area),
      cnx_path_(std::move(cnx_path)),
      active_tag_upper_(upper_copy_ascii_(std::move(tag_upper)))
{
}

const CnxTag* CnxBackend::activeTag_() const noexcept
{
    if (!active_tag_upper_.empty()) {
        const_cast<CnxDocument&>(doc_).selectTagByName(active_tag_upper_);
    }
    return doc_.activeTag();
}

CnxTag* CnxBackend::activeTag_() noexcept
{
    if (!active_tag_upper_.empty()) {
        doc_.selectTagByName(active_tag_upper_);
    }
    return doc_.activeTag();
}

// ---- Several programs, one container (OI-102) -------------------------------
//
// A CNX is loaded whole and saved whole, so two programs that maintain the same
// one must not save over each other. Three rules:
//   1. Only one program writes the container at a time (ContainerLock_).
//   2. Every save changes the container's state (state_of_): blocks are only
//      appended, so a tag written again always gets a new root offset.
//   3. A save that finds a state it did not load does not trust the order it
//      holds. It works the tags it owes out again from the table, which every
//      program has written its rows to first.

// The lock file is <container>.lock, by the same rules as a table's: stale ones
// of dead programs are taken over. An owner of its own per hold, so two
// connections of one program exclude each other too.
class ContainerLock_ {
public:
    explicit ContainerLock_(const std::string& container)
    {
        if (xbase::ramfs::is_virtual(container)) { held_ = true; return; }
        path_ = container + ".lock";
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        for (int step = 2;; step = std::min(step * 2, 50)) {
            auto failure = xbase::locks::PathLockFailure::None;
            if (xbase::locks::try_lock_path(path_, owner_, &error_, &failure)) {
                held_ = locked_ = true;
                error_.clear();
                return;
            }
            if (failure == xbase::locks::PathLockFailure::Io ||
                std::chrono::steady_clock::now() >= until) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(step));
        }
    }
    ~ContainerLock_()
    {
        try { if (locked_) (void)xbase::locks::unlock_path(path_, owner_, nullptr); } catch (...) {}
    }
    ContainerLock_(const ContainerLock_&) = delete;
    ContainerLock_& operator=(const ContainerLock_&) = delete;
    bool held() const noexcept { return held_; }
    const std::string& error() const noexcept { return error_; }

private:
    std::string path_;
    std::string error_;
    xbase::locks::Owner owner_ = xbase::locks::new_owner(xbase::locks::current_owner().member);
    bool held_{false};
    bool locked_{false};
};

static std::string state_of_(cnxfile::CNXHandle* h, bool& dirty)
{
    cnxfile::CNXHeader hdr{};
    std::vector<cnxfile::TagInfo> tags;
    if (!cnxfile::read_header(h, hdr) || !cnxfile::read_tagdir(h, tags)) return {};
    dirty = (hdr.flags & cnxfile::CNX_HDRF_DIRTY) != 0;
    std::string out = std::to_string(hdr.tagdir_offset);
    for (const auto& t : tags) {
        out += '|' + t.name + ':' + std::to_string(t.root_page_off) + ':' +
               std::to_string(t.stats_rec) + ':' + std::to_string(t.updated_ts);
    }
    return out;
}

// Empty when it cannot be read. Never creates the file (cnxfile::open would).
static std::string state_on_disk_(const std::string& path, bool& dirty)
{
    std::error_code ec;
    if (!xbase::ramfs::is_virtual(path) && !std::filesystem::exists(path, ec)) return {};
    cnxfile::CNXHandle* h = nullptr;
    if (!cnxfile::open(path, h) || !h) return {};
    std::string out = state_of_(h, dirty);
    cnxfile::close(h);
    return out;
}

// Loads the document as ONE save left it. Another program may save while the
// tags are read, so the state is read before and after and must agree; a
// container marked dirty is one being saved now, or one whose writer died. The
// lock tells those apart: it is free only when nobody is saving.
bool CnxBackend::load_document_(std::string* err)
{
    const std::string path = cnx_path_.string();
    for (int attempt = 0; attempt < 5; ++attempt) {
        bool dirty_before = false, dirty_after = false;
        const std::string before = state_on_disk_(path, dirty_before);
        if (!doc_.open(cnx_path_, area_, err)) return false;
        const std::string after = state_on_disk_(path, dirty_after);
        if (!dirty_before && !dirty_after && before == after) {
            loaded_state_ = after;
            return true;
        }
        if (dirty_before || dirty_after) break;
    }

    const ContainerLock_ lock(path);
    if (!lock.held()) {
        if (err) *err = "the index is being saved by another program (" + lock.error() + ")";
        return false;
    }
    if (!doc_.open(cnx_path_, area_, err)) return false;
    bool dirty = false;
    loaded_state_ = state_on_disk_(path, dirty);
    // Recovery, after the document is known to load: an interrupted save left
    // the directory pointing at the PREVIOUS blocks, which are intact, so this
    // is not repairing corruption -- it is discarding an ordering we cannot
    // prove. The rebuild reloads doc_ and clears the flag on its way through.
    if (dirty) {
        std::cout << "[CNX DIRTY] container was not cleanly saved; rebuilding: "
                  << path << "\n";
        try {
            rebuild_locked_();
        } catch (const std::exception& ex) {
            std::cout << "[CNX DIRTY] rebuild failed: " << ex.what() << "\n";
            if (err) *err = ex.what();
            return false;
        }
    }
    return true;
}

// Before this program maintains the index: take over what others saved. With
// edits of its own still owed it keeps its order, and save() settles both.
bool CnxBackend::refresh(std::string* err)
{
    if (cnx_path_.empty() || doc_.empty() || stale_ || !dirty_tags_.empty()) return true;
    bool dirty = false;
    if (state_on_disk_(cnx_path_.string(), dirty) == loaded_state_ && !dirty) return true;

    // Rows another program appended: the new order names them, and an area
    // that does not count them cannot read them to compare keys.
    (void)area_.adoptGrownRecordCount();
    drop_trees_();
    if (!load_document_(err)) {
        stale_ = true;
        return false;
    }
    if (!active_tag_upper_.empty()) (void)doc_.selectTagByName(active_tag_upper_);
    return true;
}

bool CnxBackend::open(const std::string& path)
{
    if (!doc_.empty() && path == cnx_path_.string() && !stale_) {
        if (!active_tag_upper_.empty()) {
            (void)doc_.selectTagByName(active_tag_upper_);
        }
        latch_engine_();
        return true;
    }

    // A reload replaces every payload, so any session tree describes a
    // document that is about to stop existing. Owed edits are kept by
    // dirty_tags_ only for the CURRENT document; a reopen of a different (or
    // stale) container has already decided to trust the file instead.
    drop_trees_();

    cnx_path_ = path;

    std::string err;
    if (!load_document_(&err)) {
        return false;
    }

    if (!active_tag_upper_.empty()) {
        (void)doc_.selectTagByName(active_tag_upper_);
    } else if (doc_.tagCount() > 0) {
        (void)doc_.selectTagByIndex(0);
        if (const CnxTag* t = doc_.activeTag()) {
            active_tag_upper_ = upper_copy_ascii_(t->tagName());
        }
    }

    latch_engine_();
    stale_ = false;
    return true;
}

void CnxBackend::close()
{
    // Save-on-close, one half of the M2 durability trigger (COMMIT is the
    // other). Best-effort by necessity: close() returns void and runs on
    // teardown paths with nowhere to report to. That is acceptable ONLY
    // because a failed save leaves CNX_HDRF_DIRTY set in the container, so the
    // next open rebuilds instead of trusting it. The cost of losing this race
    // is a rebuild, not a wrong answer.
    if (!dirty_tags_.empty()) {
        std::string err;
        if (!save(&err)) {
            std::cout << "[CNX SAVE FAILED] " << err << "\n";
        }
    }

    drop_trees_();
    doc_.clear();
    cnx_path_.clear();
    active_tag_upper_.clear();
    dirty_tags_.clear();
    loaded_state_.clear();
    stale_ = false;
}

void CnxBackend::invalidate()
{
    stale_ = true;
}

// Serialize one tag's ordering as a RUN1 block.
//
// SHARED BY rebuild() AND save() ON PURPOSE. They write the same bytes for the
// same ordering, so the only difference between "rebuilt from the table" and
// "maintained in memory then persisted" is where the recno vector came from --
// never the encoding. This is the same anti-drift argument that made
// derive_sort_entry_/sort_entry_less_ shared: two writers of one format WILL
// diverge, and the divergence shows up as a container that reads back subtly
// wrong long after the change that caused it.
static void build_run1_block_(std::uint32_t tag_id,
                              const std::vector<std::uint32_t>& recnos,
                              std::vector<std::uint8_t>& out)
{
    out.clear();
    out.reserve(32 + recnos.size() * 4);

    out.push_back('R');
    out.push_back('U');
    out.push_back('N');
    out.push_back('1');

    append_u32_le_(out, 1u);       // version
    append_u32_le_(out, tag_id);
    append_u32_le_(out, 0u);       // flags
    append_u32_le_(out, 0u);       // reserved0
    append_u32_le_(out, static_cast<std::uint32_t>(recnos.size()));
    append_u32_le_(out, 0u);       // reserved1

    append_u32_le_(out, static_cast<std::uint32_t>(32u + recnos.size() * 4u));

    for (std::uint32_t r : recnos) {
        append_u32_le_(out, r);
    }
}

void CnxBackend::rebuild()
{
    if (cnx_path_.empty()) {
        throw std::runtime_error("CNX rebuild: no container path");
    }
    const ContainerLock_ lock(cnx_path_.string());
    if (!lock.held()) {
        throw std::runtime_error("CNX rebuild: the index is being saved by another program (" +
                                 lock.error() + ")");
    }
    rebuild_locked_();
}

void CnxBackend::rebuild_locked_()
{
    (void)area_.adoptGrownRecordCount();   // OI-102: index every row the file holds

    cnxfile::CNXHandle* h = nullptr;
    if (!cnxfile::open(cnx_path_.string(), h) || !h) {
        throw std::runtime_error("CNX rebuild: unable to open CNX");
    }

    std::vector<cnxfile::TagInfo> tags;
    if (!cnxfile::read_tagdir(h, tags)) {
        cnxfile::close(h);
        throw std::runtime_error("CNX rebuild: read_tagdir failed");
    }

    const int saved_recno = area_.recno();

    try {
        for (auto& tag : tags) {
            const std::string tag_name = upper_copy_ascii_(tag.name);

            std::vector<std::uint32_t> recnos =
                collect_sorted_recnos_for_tag_(area_, tag_name);

            if (recnos.empty() && area_.recCount() > 0) {
                cnxfile::close(h);
                throw std::runtime_error(
                    "CNX rebuild: tag field not found or no rows for tag " + tag_name);
            }

            std::vector<std::uint8_t> block;
            build_run1_block_(static_cast<std::uint32_t>(tag.tag_id), recnos, block);

            // Capture start offset before append for diagnostics.
            std::uint64_t root_off = 0;
            if (!cnxfile::append_bytes(h, block.data(), block.size(), root_off)) {
                cnxfile::close(h);
                throw std::runtime_error("CNX rebuild: append_bytes failed");
            }

            // Immediate verify: does root_off actually point at RUN1?
            std::uint8_t verify_hdr[4]{};
            bool verify_ok = cnxfile::read_at(h, root_off, verify_hdr, sizeof(verify_hdr));

            std::cout << "[VERIFY WRITE] tag=" << tag_name
                      << " root=" << root_off
                      << " read_ok=" << (verify_ok ? "yes" : "no")
                      << " hdr="
                      << static_cast<char>(verify_hdr[0])
                      << static_cast<char>(verify_hdr[1])
                      << static_cast<char>(verify_hdr[2])
                      << static_cast<char>(verify_hdr[3])
                      << "\n";

            tag.root_page_off = root_off;
            tag.stats_rec     = static_cast<std::uint64_t>(recnos.size());
            tag.updated_ts    = static_cast<std::uint64_t>(std::time(nullptr));

            std::cout << "[CNX REBUILD] tag=" << tag_name
                      << " recs=" << recnos.size()
                      << " root=" << root_off << "\n";
        }

        if (!cnxfile::write_tagdir(h, tags)) {
            cnxfile::close(h);
            throw std::runtime_error("CNX rebuild: write_tagdir failed");
        }

        cnxfile::close(h);

        if (saved_recno > 0) {
            (void)area_.gotoRec(saved_recno);
        }

        invalidate();
        drop_trees_();   // the rebuilt payloads are the truth now
        doc_.clear();

        std::string err;
        if (!doc_.open(cnx_path_, area_, &err)) {
            throw std::runtime_error("CNX rebuild: reopen failed: " + err);
        }

        if (!active_tag_upper_.empty()) {
            (void)doc_.selectTagByName(active_tag_upper_);
        }

        // A rebuild just wrote every tag from the table, so nothing is owed.
        // Not clearing this would make the next save() re-append blocks
        // identical to the ones rebuild() has already committed.
        dirty_tags_.clear();
        bool dirty = false;
        loaded_state_ = state_on_disk_(cnx_path_.string(), dirty);

        stale_ = false;
        std::cout << "[CNX REBUILD COMPLETE]\n";
    } catch (...) {
        cnxfile::close(h);
        if (saved_recno > 0) {
            (void)area_.gotoRec(saved_recno);
        }
        throw;
    }
}

// XIDX-TXN-02 M1 -- realtime CNX maintenance.
//
// These were no-ops that set stale_ and returned NORMALLY, so every CNX edit
// left the order wrong while reporting success. They now maintain the loaded
// permutation, which is what makes an ordered traversal immediately after a
// REPLACE correct. Realtime is a property of the in-memory payload; persisting
// it is a separate milestone (see PERSISTENCE below).
//
// HOW A KEYLESS INDEX IS MAINTAINED. A CNX RUN1 payload stores 4 bytes per
// recno and NO keys (cnx_document.cpp:81 -> InxEntry{"", rn}); CnxCursor::fill_
// confirms it by returning outKey = Key{}. So entries_ is a PERMUTATION, and
// there is nothing stored to binary-search against. The table is the ordering
// authority instead -- exactly as it is for a rebuild -- so upsert locates its
// insertion point by comparing the edited record's live field value against the
// live field value of the record at each probe position. About log2(n) record
// reads per edit, no key storage, no format change.
//
// This is why the first attempt failed, and the failure is worth keeping: it
// routed through key-ordered InxPayload mutators, and against an all-empty-key
// vector lower_bound always returns end(), so the delete removed nothing and
// the insert appended at the bottom. Measured as
// "emitted_del=1 emitted_ins=1 ... leftStale=no" with the traversal order
// unchanged -- broken AND silent, strictly worse than broken and honest.
//
// WHY THE SEAM'S KEY IS IGNORED. apply_replace_snapshot supplies before/after
// keys, but those are normalized by the capture path, not by
// derive_sort_entry_. Ordering by one and rebuilding by the other would let a
// REBUILD disagree with an in-session edit. Reading the field through the SAME
// helper a rebuild uses makes the two agree by construction rather than by
// review. erase locates by recno for the same reason: it needs no key at all,
// so it cannot disagree about one.
//
// ORDERING WITHIN apply_replace_snapshot. Deletes are emitted before inserts,
// so by the time upsert probes, rec is already out of the permutation and
// cannot be encountered as its own comparand. An insert with no matching
// delete (APPEND, or a tag absent from the before-image) is equally safe: rec
// was not in the permutation to begin with.
//
// WHY stale_ IS NOT SET ON THE SUCCESS PATH. stale_ means "the index does not
// reflect the table." Once the permutation carries the edit that is false, and
// apply_replace_snapshot reports a false->true wasStale() transition as
// "record written, but index update failed". Leaving stale_ set would warn
// about maintenance that now happens. When maintenance is genuinely NOT
// possible -- no document, no active tag, tag names no field, a probe that
// cannot be read -- stale_ IS set and the warning fires correctly.
//
// PERSISTENCE IS DELIBERATELY NOT HERE. A RAM-resident container has no
// durability requirement: it cannot outlive its process, so there is nothing a
// torn write could corrupt, and RAM/vdisk tables are the case this milestone
// exists to serve. A disk-resident container still needs a persist-once-at-
// close/commit step; until that lands, an edited disk CNX is correct for the
// session and reverts to its last rebuilt order afterwards. Writing per edit
// was rejected: RUN1 is 4 bytes per recno, so one tag block for a 1M-row table
// is about 4 MB, and appending that on every single-record edit is not realtime
// at any useful scale. See
// XIDX_TXN_02_M0_ADDENDUM_PERSISTENCE_SEAM_V1_20260731.md.
//
// .inx AND .idx ARE UNTOUCHED. Their formats and their code are not this lane's
// to change. Everything above is CNX-owned and reaches InxPayload only through
// its EXISTING public surface -- entries() to read, fromEntries1Inx() to
// rebuild one. The cost is an O(n) vector copy per edit, which is a knowingly
// accepted first cut: it is correct, it is contained, and it can be optimized
// behind this same seam without touching the INX side.
void CnxBackend::upsert(const Key& key, RecNo rec)
{
    (void)key;   // ordering authority is the live field value, not the seam key

    CnxTag* tag = activeTag_();
    if (!tag) {
        stale_ = true;
        return;
    }

    const std::string tag_name = upper_copy_ascii_(tag->tagName());

    // SET INDEXENGINE TO BPTREE: O(log n) through the session tree instead of
    // the O(n) copy below. Same derive/compare rules, so the same order.
    if (engine_bptree_) {
        if (!upsert_tree_(*tag, tag_name, rec)) stale_ = true;
        return;
    }

    int field1 = 0;
    SortKind_ kind = SortKind_::Other;
    if (!tag_field_and_kind_(area_, tag_name, field1, kind)) {
        stale_ = true;
        return;
    }

    const int saved_recno = area_.recno();
    bool ok = false;

    try {
        SortEntry_ target{};
        if (read_sort_entry_for_recno_(area_, field1, kind, rec, target)) {
            std::vector<InxEntry> entries = tag->payload().entries();

            // Lower-bound over the permutation: find the first position whose
            // record does NOT sort before the edited record.
            std::size_t lo = 0;
            std::size_t hi = entries.size();
            bool probes_ok = true;

            while (lo < hi) {
                const std::size_t mid = lo + (hi - lo) / 2;

                SortEntry_ probe{};
                if (!read_sort_entry_for_recno_(area_, field1, kind,
                                                entries[mid].recno, probe)) {
                    probes_ok = false;
                    break;
                }

                if (sort_entry_less_(probe, target, kind)) lo = mid + 1;
                else                                       hi = mid;
            }

            if (probes_ok) {
                entries.insert(entries.begin() + static_cast<std::ptrdiff_t>(lo),
                               InxEntry{std::string{}, rec});
                tag->payload() = InxPayload::fromEntries1Inx(tag_name, entries);
                dirty_tags_.insert(tag_name);
                ok = true;
            }
        }
    } catch (...) {
        ok = false;
    }

    if (saved_recno > 0) {
        (void)area_.gotoRec(saved_recno);
    }

    if (!ok) stale_ = true;
}

void CnxBackend::erase(const Key& key, RecNo rec)
{
    (void)key;   // located by recno; a keyless payload has no key to match on

    CnxTag* tag = activeTag_();
    if (!tag) {
        stale_ = true;
        return;
    }

    const std::string tag_name = upper_copy_ascii_(tag->tagName());

    // BPTREE: located through key_of, O(log n). A tag that names no field and
    // has no tree yet cannot be built into one; the linear path below serves
    // it exactly as before, and there is no tree for it to disagree with.
    if (engine_bptree_) {
        int field1 = 0;
        SortKind_ kind = SortKind_::Other;
        if (trees_.count(tag_name) != 0 ||
            tag_field_and_kind_(area_, tag_name, field1, kind)) {
            if (!erase_tree_(*tag, tag_name, rec)) stale_ = true;
            return;
        }
    }

    std::vector<InxEntry> entries = tag->payload().entries();

    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].recno != rec) continue;

        entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
        tag->payload() = InxPayload::fromEntries1Inx(tag_name, entries);
        dirty_tags_.insert(tag_name);
        return;
    }

    // Absent is not a failure: a record that was never indexed, or was already
    // removed, needs no maintenance. Setting stale_ here would warn on every
    // edit to an unindexed record.
}

// XIDX-TXN-02 M2 -- persist the maintained permutation (append-and-switch).
//
// SEQUENCE, and the order is the whole design:
//
//   1. set CNX_HDRF_DIRTY and flush the header  -- container is now suspect
//   2. append a fresh RUN1 block per mutated tag -- old blocks still referenced
//   3. write the tag directory                   -- SINGLE COMMIT POINT; this
//      repoints every changed tag at once and clears CNX_HDRF_DIRTY
//
// Interrupted before step 3, the directory still points at the previous blocks,
// which were never touched, and the dirty flag says so. Interrupted after, the
// new blocks are live. There is no window in which a tag points at a partially
// written block. That is shadow paging, and it is why this needs no temp file
// and no rename -- which matters because ramfs has neither (and does not
// truncate either: ramfs.cpp:259-263 returns an existing RamFile unchanged, so
// an in-place rewrite would leave the tail of a longer previous version).
//
// DURABILITY BOUNDARY, stated rather than implied: this protects against
// PROCESS death, not power loss. cnxfile has no fsync, so step 3 reaching the
// OS before step 2 is prevented only by both going through the same stream in
// order. Power-loss safety needs an fsync barrier between 2 and 3 plus one
// after 3, and that is an addition to the cnxfile I/O layer, not to this
// function. Do not read the dirty flag as more than it is.
//
// WHY NOT CnxDocument::save(). That member exists and is a stub. Writing
// through cnxfile here keeps save() byte-identical to rebuild() by sharing
// build_run1_block_, which is the property worth having; routing through a
// second serializer is how the two would drift. The stub stays a stub, and
// stays on the record as one.
bool CnxBackend::save(std::string* err)
{
    auto fail = [&](const std::string& m) -> bool {
        if (err) *err = m;
        return false;
    };

    // Nothing owed is success, and it costs no file open. See
    // IIndexBackend::save on why this is not reported as a failure.
    if (dirty_tags_.empty()) return true;

    // BPTREE: the trees hold the order; write their leaves, as RUN1, exactly
    // as the SORTED path writes its permutation. The file cannot tell which
    // engine maintained it.
    sync_payloads_();

    if (cnx_path_.empty()) return fail("CNX save: no container path");

    // OI-102: one program at a time, and never over an order this document was
    // not loaded from. The rules are above ContainerLock_.
    const ContainerLock_ lock(cnx_path_.string());
    if (!lock.held()) {
        return fail("CNX save: another program is saving the index (" + lock.error() +
                    "); run REBUILD");
    }
    {
        bool dirty = false;
        const std::string now = state_on_disk_(cnx_path_.string(), dirty);
        if ((dirty || now != loaded_state_) && !merge_foreign_save_(dirty, err)) {
            stale_ = true;
            return false;
        }
    }

    cnxfile::CNXHandle* h = nullptr;
    if (!cnxfile::open(cnx_path_.string(), h) || !h) {
        return fail("CNX save: unable to open container: " + cnx_path_.string());
    }

    std::vector<cnxfile::TagInfo> tags;
    if (!cnxfile::read_tagdir(h, tags)) {
        cnxfile::close(h);
        return fail("CNX save: read_tagdir failed");
    }

    // Step 1. Publish "suspect" BEFORE touching anything.
    cnxfile::CNXHeader hdr{};
    if (!cnxfile::read_header(h, hdr)) {
        cnxfile::close(h);
        return fail("CNX save: read_header failed");
    }
    hdr.flags |= cnxfile::CNX_HDRF_DIRTY;
    if (!cnxfile::flush_header(h, hdr)) {
        cnxfile::close(h);
        return fail("CNX save: could not mark container dirty");
    }

    try {
        // Step 2. Append one fresh block per mutated tag.
        for (auto& tag : tags) {
            const std::string tag_name = upper_copy_ascii_(tag.name);
            if (dirty_tags_.find(tag_name) == dirty_tags_.end()) continue;

            const CnxTag* src = nullptr;
            for (const auto& t : doc_.tags()) {
                if (upper_copy_ascii_(t.tagName()) == tag_name) { src = &t; break; }
            }

            // Mutated but no longer loaded: leave the existing block alone
            // rather than write an ordering we cannot see. The tag keeps its
            // last good root_page_off.
            if (!src) continue;

            const std::vector<InxEntry>& entries = src->payload().entries();

            std::vector<std::uint32_t> recnos;
            recnos.reserve(entries.size());
            for (const auto& e : entries) {
                recnos.push_back(static_cast<std::uint32_t>(e.recno));
            }

            std::vector<std::uint8_t> block;
            build_run1_block_(static_cast<std::uint32_t>(tag.tag_id), recnos, block);

            std::uint64_t root_off = 0;
            if (!cnxfile::append_bytes(h, block.data(), block.size(), root_off)) {
                throw std::runtime_error("CNX save: append_bytes failed for tag " + tag_name);
            }

            tag.root_page_off = root_off;
            tag.stats_rec     = static_cast<std::uint64_t>(recnos.size());
            tag.updated_ts    = static_cast<std::uint64_t>(std::time(nullptr));

            std::cout << "[CNX SAVE] tag=" << tag_name
                      << " recs=" << recnos.size()
                      << " root=" << root_off << "\n";
        }

        // Step 3. Commit. Unconditional even when nothing was appended, so the
        // dirty flag raised in step 1 is always cleared on a successful pass.
        if (!cnxfile::write_tagdir(h, tags)) {
            throw std::runtime_error("CNX save: write_tagdir failed");
        }
    } catch (const std::exception& ex) {
        cnxfile::close(h);
        // dirty_tags_ deliberately NOT cleared: the work is still owed, and a
        // later save or a rebuild must still do it. The container is left with
        // CNX_HDRF_DIRTY set, which is the correct report.
        return fail(ex.what());
    } catch (...) {
        cnxfile::close(h);
        return fail("CNX save: unknown failure");
    }

    bool dirty = false;
    loaded_state_ = state_of_(h, dirty);
    cnxfile::close(h);
    dirty_tags_.clear();
    return true;
}

// The container holds another program's save. Take its order for every tag this
// program did not touch, and work the touched ones out from the table, where
// both programs' rows are. The caller holds the container lock. `all_tags` when
// the container was marked dirty: then none of its orders is vouched for.
bool CnxBackend::merge_foreign_save_(bool all_tags, std::string* err)
{
    (void)area_.adoptGrownRecordCount();
    drop_trees_();
    if (!doc_.open(cnx_path_, area_, err)) return false;
    if (!active_tag_upper_.empty()) (void)doc_.selectTagByName(active_tag_upper_);

    const std::uint64_t saved_recno = area_.recno64();
    const bool was_eof = area_.eof();
    for (auto& tag : doc_.tags()) {
        const std::string name = upper_copy_ascii_(tag.tagName());
        if (!all_tags && dirty_tags_.count(name) == 0) continue;
        const auto recnos = collect_sorted_recnos_for_tag_(area_, name);
        if (recnos.empty() && area_.recCount64() > 0) {   // names no field: leave it
            dirty_tags_.erase(name);
            continue;
        }
        std::vector<InxEntry> entries;
        entries.reserve(recnos.size());
        for (const std::uint32_t r : recnos) entries.push_back(InxEntry{std::string{}, r});
        tag.payload() = InxPayload::fromEntries1Inx(name, entries);
        dirty_tags_.insert(name);
    }
    if (was_eof) (void)area_.gotoEof();
    else if (saved_recno > 0) (void)area_.gotoRec64(saved_recno);
    return true;
}

// KEYED LOOKUP ON A KEYLESS INDEX (2026-12-08). This used to hand the key to
// InxPayload::seekFirstGe, which compares it against the STORED keys -- and a
// CNX payload stores none (every entry is InxEntry{"", rn}), so it could not
// locate anything and the SEEK command never called it: SEEK under a CNX order
// walked the table in physical order, O(n). This is the same move upsert makes:
// a lower bound over the permutation with the live field value as the
// comparand, through derive_sort_entry_/sort_entry_less_. The needle carries
// recno 0, so among equal values the bound lands on the first (lowest recno),
// which is also what the scan used to find. About log2(n) record reads.
bool CnxBackend::lowerBoundLive(const std::string& value, std::size_t& out_pos) const
{
    out_pos = 0;
    if (stale_) return false;

    // Positional, so it reads the flat permutation. Under BPTREE that costs one
    // O(n) refresh after a batch of edits, then nothing until the next edit.
    sync_payloads_();

    const CnxTag* tag = activeTag_();
    if (!tag) return false;

    int field1 = 0;
    SortKind_ kind = SortKind_::Other;
    if (!tag_field_and_kind_(area_, upper_copy_ascii_(tag->tagName()), field1, kind)) {
        return false;
    }

    const SortEntry_ target = derive_sort_entry_(value, kind, 0, false);
    if (!target.valid) return false;   // blank or not of the field's type: scan

    const InxPayload& payload = tag->payload();
    const int saved_recno = area_.recno();
    bool ok = true;
    std::size_t lo = 0;
    std::size_t hi = payload.size();

    try {
        while (lo < hi) {
            const std::size_t mid = lo + (hi - lo) / 2;
            SortEntry_ probe{};
            if (!read_sort_entry_for_recno_(area_, field1, kind,
                                            payload.entryAt(mid).recno, probe)) {
                ok = false;
                break;
            }
            if (sort_entry_less_(probe, target, kind)) lo = mid + 1;
            else                                       hi = mid;
        }
    } catch (...) {
        ok = false;
    }

    if (saved_recno > 0) {
        (void)area_.gotoRec(saved_recno);
    }

    if (!ok) return false;
    out_pos = lo;
    return true;
}

bool CnxBackend::walkFrom(const std::string& value, bool backward,
                          const std::function<bool(RecNo)>& visit) const
{
    if (stale_) return false;
    const CnxTag* tag = activeTag_();
    if (!tag) return false;
    const std::string tag_name = upper_copy_ascii_(tag->tagName());

    const auto found = engine_bptree_ ? trees_.find(tag_name) : trees_.end();
    if (found == trees_.end()) {
        // SORTED, or BPTREE before the first edit built a tree (the payload is
        // then current, so the flat route costs no refresh).
        std::size_t pos = 0;
        if (!lowerBoundLive(value, pos)) return false;
        const InxPayload& payload = tag->payload();
        if (!backward) {
            for (std::size_t i = pos; i < payload.size(); ++i)
                if (!visit(static_cast<RecNo>(payload.entryAt(i).recno))) break;
        } else {
            for (std::size_t i = pos; i-- > 0; )
                if (!visit(static_cast<RecNo>(payload.entryAt(i).recno))) break;
        }
        return true;
    }

    int field1 = 0;
    SortKind_ kind = SortKind_::Other;
    if (!tag_field_and_kind_(area_, tag_name, field1, kind)) return false;
    const SortEntry_ target = derive_sort_entry_(value, kind, 0, false);
    if (!target.valid) return false;   // blank or not of the field's type: scan

    const auto& tree = found->second->tree;
    auto c = tree.lowerBound(target);  // recno 0: lands on the first equal value
    if (backward) {
        if (c.valid()) c.prev();
        else           c = tree.last();
        for (; c.valid(); c.prev())
            if (!visit(c.value())) break;
    } else {
        for (; c.valid(); c.next())
            if (!visit(c.value())) break;
    }
    return true;
}

CnxBackend::ValueWalk CnxBackend::walkValue(const std::string& value, bool backward,
                                            const std::function<bool(RecNo)>& visit) const
{
    return walkFrom(value, backward, visit) ? ValueWalk::Walked : ValueWalk::Unsupported;
}

CnxBackend::ValueWalk CnxBackend::walkAll(bool backward,
                                          const std::function<bool(RecNo)>& visit) const
{
    if (stale_) return ValueWalk::Unsupported;
    const CnxTag* tag = activeTag_();
    if (!tag) return ValueWalk::Unsupported;
    const auto found = engine_bptree_ ? trees_.find(upper_copy_ascii_(tag->tagName())) : trees_.end();
    if (found != trees_.end()) {
        const auto& tree = found->second->tree;
        if (!backward) {
            for (auto c = tree.first(); c.valid(); c.next())
                if (!visit(c.value())) break;
        } else {
            for (auto c = tree.last(); c.valid(); c.prev())
                if (!visit(c.value())) break;
        }
        return ValueWalk::Walked;
    }
    // SORTED, or BPTREE before a tree exists (the permutation is current).
    sync_payloads_();
    const auto& entries = tag->payload().entries();
    if (!backward) {
        for (const auto& e : entries)
            if (!visit(static_cast<RecNo>(e.recno))) break;
    } else {
        for (auto it = entries.rbegin(); it != entries.rend(); ++it)
            if (!visit(static_cast<RecNo>(it->recno))) break;
    }
    return ValueWalk::Walked;
}

CnxBackend::ValueWalk CnxBackend::walkAfter(RecNo from, const Key& /*fromKey: CNX locates by recno*/,
                                            bool backward,
                                            const std::function<bool(RecNo)>& visit) const
{
    if (stale_ || !engine_bptree_) return ValueWalk::Unsupported;
    const CnxTag* tag = activeTag_();
    if (!tag) return ValueWalk::Unsupported;
    const std::string tag_name = upper_copy_ascii_(tag->tagName());
    auto found = trees_.find(tag_name);
    if (found == trees_.end()) {
        // Build the session tree on first use: one O(n) build, then every
        // walk is O(log n). The tree is a cache of this index (trees_ is
        // mutable for the same reason sync_payload_ is const), so this is a
        // logically const operation.
        if (!const_cast<CnxBackend*>(this)->prepareEngine()) return ValueWalk::Unsupported;
        found = trees_.find(tag_name);
        if (found == trees_.end()) return ValueWalk::Unsupported;
    }
    const TagTree& t = *found->second;
    const auto key = t.key_of.find(static_cast<std::uint64_t>(from));
    if (key == t.key_of.end()) return ValueWalk::Unsupported;   // not in this index
    auto c = t.tree.lowerBound(key->second, from);
    if (!c.valid() || c.value() != from) return ValueWalk::Unsupported;
    if (!backward) {
        for (c.next(); c.valid(); c.next())
            if (!visit(c.value())) break;
    } else {
        for (c.prev(); c.valid(); c.prev())
            if (!visit(c.value())) break;
    }
    return ValueWalk::Walked;
}

std::size_t CnxBackend::entryCount() const
{
    sync_payloads_();
    const CnxTag* tag = activeTag_();
    return tag ? tag->payload().size() : 0;
}

RecNo CnxBackend::recnoAt(std::size_t pos) const
{
    sync_payloads_();
    const CnxTag* tag = activeTag_();
    if (!tag || pos >= tag->payload().size()) return 0;
    return static_cast<RecNo>(tag->payload().entryAt(pos).recno);
}

std::unique_ptr<Cursor> CnxBackend::seek(const Key& key) const
{
    sync_payloads_();
    const CnxTag* tag = activeTag_();
    if (!tag) return nullptr;

    const InxPayload& payload = tag->payload();

    std::size_t pos = 0;
    if (!lowerBoundLive(key_to_string_safe(key), pos) || pos >= payload.size()) {
        return std::make_unique<CnxCursor>(&payload, std::nullopt, std::nullopt);
    }

    return std::make_unique<CnxCursor>(&payload, pos, payload.bottomPos());
}

std::unique_ptr<Cursor> CnxBackend::scan(const Key& low, const Key& high) const
{
    sync_payloads_();
    const CnxTag* tag = activeTag_();
    if (!tag) return nullptr;

    const InxPayload& payload = tag->payload();
    const std::string low_key = key_to_string_safe(low);
    const std::string high_key = key_to_string_safe(high);

    std::optional<std::size_t> first = payload.entries().empty()
        ? std::nullopt
        : payload.seekFirstGe(low_key);

    std::optional<std::size_t> last = payload.bottomPos();

    (void)high_key;

    return std::make_unique<CnxCursor>(&payload, first, last);
}

void CnxBackend::setTag(const std::string& tag_upper)
{
    const std::string want = upper_copy_ascii_(tag_upper);
    (void)doc_.selectTagByName(want);
    active_tag_upper_ = want;
    latch_engine_();
}

bool CnxBackend::selectTag(const std::string& tag_upper)
{
    const std::string want = upper_copy_ascii_(tag_upper);
    if (!doc_.selectTagByName(want)) return false;
    active_tag_upper_ = want;
    latch_engine_();
    return true;
}

std::string CnxBackend::activeTag() const
{
    if (const CnxTag* t = activeTag_()) {
        return t->tagName();
    }
    return std::string{};
}

std::vector<std::string> CnxBackend::listTags() const
{
    std::vector<std::string> out;
    out.reserve(doc_.tagCount());
    for (const auto& t : doc_.tags()) {
        out.push_back(t.tagName());
    }
    return out;
}

// ---------------------------------------------------------------------------
// SET INDEXENGINE TO BPTREE -- B+tree reuse step 3 (owner card 2026-12-13,
// "Go as planned"). Design and the reasons for it: the TagTree comment in
// cnx_backend.hpp and docs/maintenance/BPTREE_REUSE_IDX_MINIDB_SCOPING_V1.md
// section 8.
// ---------------------------------------------------------------------------

std::string CnxBackend::engineName() const
{
    return engine_bptree_ ? "BPTREE" : "SORTED";
}

// Read the session setting at attach. Leaving BPTREE hands the order back to
// the payloads (synced first, so nothing maintained is lost) and drops the
// trees; entering it builds nothing yet -- a tree is built on first need, so a
// read-only session pays nothing for the choice.
void CnxBackend::latch_engine_()
{
    const bool want = engine_pin_ >= 0
        ? engine_pin_ == 1
        : engine::get() == engine::IndexEngine::Bptree;
    if (engine_bptree_ && !want) {
        sync_payloads_();
        drop_trees_();
    }
    engine_bptree_ = want;
}

void CnxBackend::pinEngine(bool bptree)
{
    engine_pin_ = bptree ? 1 : 0;
    latch_engine_();
}

void CnxBackend::unpinEngine()
{
    engine_pin_ = -1;
    latch_engine_();
}

bool CnxBackend::prepareEngine()
{
    if (!engine_bptree_) return true;
    CnxTag* tag = activeTag_();
    if (!tag) return false;
    const std::string tag_name = upper_copy_ascii_(tag->tagName());
    int field1 = 0;
    SortKind_ kind = SortKind_::Other;
    if (!tag_field_and_kind_(area_, tag_name, field1, kind)) return false;
    return ensure_tree_(*tag, tag_name, field1, kind) != nullptr;
}

bool CnxBackend::treeStats(int& height, std::size_t& nodes) const
{
    height = 0;
    nodes = 0;
    if (!engine_bptree_) return false;
    const CnxTag* tag = activeTag_();
    if (!tag) return false;
    auto found = trees_.find(upper_copy_ascii_(tag->tagName()));
    if (found == trees_.end()) return false;
    height = found->second->tree.height();
    nodes = found->second->tree.nodeCount();
    return true;
}

void CnxBackend::drop_trees_() noexcept
{
    trees_.clear();
}

// Build a tag's tree from its CURRENT permutation, keying each record by its
// live field value through the same helper a rebuild uses: n record reads,
// then one bottom-up bulk load (BPTBULK, scoping doc section 13) in place of
// n O(log n) inserts. The file's permutation is usually already in live order
// (it is right after a save), so the sort runs only when it is not.
CnxBackend::TagTree* CnxBackend::ensure_tree_(CnxTag& tag, const std::string& tag_name,
                                              int field1, SortKind_ kind)
{
    auto found = trees_.find(tag_name);
    if (found != trees_.end()) return found->second.get();

    auto t = std::make_unique<TagTree>(engine::kSessionTreeOrder, EntryLess{kind});

    const int saved_recno = area_.recno();
    bool ok = true;
    bool dropped = false;   // the file held a recno twice
    std::vector<std::pair<SortEntry_, RecNo>> sorted;
    try {
        const auto& entries = tag.payload().entries();
        sorted.reserve(entries.size());
        t->key_of.reserve(entries.size());
        for (const auto& e : entries) {
            const std::uint64_t rn = static_cast<std::uint64_t>(e.recno);
            if (t->key_of.count(rn) != 0) {   // a duplicate in the file
                dropped = true;
                continue;
            }
            SortEntry_ se{};
            if (!read_sort_entry_for_recno_(area_, field1, kind, rn, se)) {
                ok = false;
                break;
            }
            t->key_of.emplace(rn, se);
            sorted.emplace_back(std::move(se), static_cast<RecNo>(rn));
        }
    } catch (...) {
        ok = false;
    }
    if (saved_recno > 0) {
        (void)area_.gotoRec(saved_recno);
    }
    if (!ok) return nullptr;

    // bulkLoad refuses input that is not strictly ascending in (key, recno),
    // leaving the tree empty; then the file disagreed with the live values.
    bool in_file_order = t->tree.bulkLoad(sorted);
    if (!in_file_order) {
        const EntryLess less{kind};
        std::sort(sorted.begin(), sorted.end(), [&](const auto& a, const auto& b) {
            if (less(a.first, b.first)) return true;
            if (less(b.first, a.first)) return false;
            return a.second < b.second;
        });
        if (!t->tree.bulkLoad(sorted)) return nullptr;
    }

    // The tree's order is the live order. The payload is behind it unless the
    // file already listed every record once, in exactly that order.
    t->payload_behind = dropped || !in_file_order;

    TagTree* raw = t.get();
    trees_.emplace(tag_name, std::move(t));
    return raw;
}

bool CnxBackend::upsert_tree_(CnxTag& tag, const std::string& tag_name, RecNo rec)
{
    int field1 = 0;
    SortKind_ kind = SortKind_::Other;
    if (!tag_field_and_kind_(area_, tag_name, field1, kind)) return false;

    TagTree* t = ensure_tree_(tag, tag_name, field1, kind);
    if (!t) return false;

    const int saved_recno = area_.recno();
    SortEntry_ target{};
    bool ok = false;
    try {
        ok = read_sort_entry_for_recno_(area_, field1, kind, rec, target);
    } catch (...) {
        ok = false;
    }
    if (saved_recno > 0) {
        (void)area_.gotoRec(saved_recno);
    }
    if (!ok) return false;

    // An upsert of a record already in the tree MOVES it. The SORTED path
    // would insert a second copy, which no rebuild produces; one entry per
    // record is the rebuild's answer, so it is this one's.
    auto prior = t->key_of.find(rec);
    if (prior != t->key_of.end()) {
        if (!t->tree.erase(prior->second, rec)) return false;
        t->key_of.erase(prior);
    }

    if (!t->tree.insert(target, rec)) return false;
    t->key_of.emplace(rec, target);
    t->payload_behind = true;
    dirty_tags_.insert(tag_name);
    return true;
}

bool CnxBackend::erase_tree_(CnxTag& tag, const std::string& tag_name, RecNo rec)
{
    TagTree* t = nullptr;
    auto found = trees_.find(tag_name);
    if (found != trees_.end()) {
        t = found->second.get();
    } else {
        int field1 = 0;
        SortKind_ kind = SortKind_::Other;
        if (!tag_field_and_kind_(area_, tag_name, field1, kind)) return false;
        t = ensure_tree_(tag, tag_name, field1, kind);
        if (!t) return false;
    }

    auto k = t->key_of.find(rec);
    if (k == t->key_of.end()) return true;   // absent is not a failure (see erase)

    // key_of holds the key the record went IN under, which is what the tree
    // is ordered by. A miss here means the tree and its map disagree: that is
    // a broken index, reported as stale rather than papered over.
    if (!t->tree.erase(k->second, rec)) return false;
    t->key_of.erase(k);
    t->payload_behind = true;
    dirty_tags_.insert(tag_name);
    return true;
}

// Bring one tag's permutation up to date with its tree: walk the leaves, top
// to bottom, into the same keyless InxEntry{"", recno} shape the file loads as.
void CnxBackend::sync_payload_(CnxTag& tag) const
{
    auto found = trees_.find(upper_copy_ascii_(tag.tagName()));
    if (found == trees_.end() || !found->second->payload_behind) return;

    TagTree& t = *found->second;
    std::vector<InxEntry> entries;
    entries.reserve(t.tree.size());
    for (auto c = t.tree.first(); c.valid(); c.next()) {
        entries.push_back(InxEntry{std::string{}, c.value()});
    }
    tag.payload() = InxPayload::fromEntries1Inx(upper_copy_ascii_(tag.tagName()), entries);
    t.payload_behind = false;
}

void CnxBackend::sync_payloads_() const
{
    if (trees_.empty()) return;
    // The payloads are part of the document this const reader is about to
    // look at; bringing them up to date changes no observable order, so the
    // const_cast follows the same reasoning as activeTag_() above.
    for (auto& tag : const_cast<CnxDocument&>(doc_).tags()) {
        sync_payload_(tag);
    }
}

const CnxDocument& CnxBackend::document() const
{
    sync_payloads_();
    return doc_;
}

CnxDocument& CnxBackend::document()
{
    sync_payloads_();
    return doc_;
}

} // namespace xindex
