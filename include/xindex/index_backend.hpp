// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns: IIndexBackend: the one index interface commands use (SEEK, ordered walk); no command casts to a concrete backend
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include "xindex/key_common.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace xindex {

// Simple cursor interface returning a stream of (Key, RecNo)
struct Cursor {
    virtual ~Cursor() = default;

    // Position to the first record in the cursor's range.
    // Returns false if empty. On true, fills out parameters.
    virtual bool first(Key& outKey, RecNo& outRec) = 0;

    // Advance forward; same return contract as first()
    virtual bool next(Key& outKey, RecNo& outRec) = 0;

    // Position to the last record in the cursor's range.
    // Returns false if empty. On true, fills out parameters.
    virtual bool last(Key& outKey, RecNo& outRec) = 0;

    // Advance backward; same return contract as first()
    virtual bool prev(Key& outKey, RecNo& outRec) = 0;
};

struct IIndexBackend {
    virtual ~IIndexBackend() = default;

    virtual bool open(const std::string& path) = 0;
    virtual void close() = 0;

    virtual void setFingerprint(std::uint32_t /*fp*/) = 0;
    virtual bool wasStale() const = 0;

    virtual void rebuild() = 0;

    virtual void upsert(const Key& key, RecNo rec) = 0;
    virtual void erase(const Key& key, RecNo rec) = 0;

    virtual std::unique_ptr<Cursor> seek(const Key& key) const = 0;
    virtual std::unique_ptr<Cursor> scan(const Key& low, const Key& high) const = 0;

    // KEYED VALUE WALK (2026-12-14 PT, scoping doc section 14). The one
    // backend-neutral way for SEEK / INDEXSEEK to find a user-typed value, so
    // no command casts to a concrete backend. Visits record numbers in index
    // order from where `value` (the user's text, as SEEK normalizes it) would
    // sit -- forward from the first entry not below it, or with `backward`
    // from the last entry below it -- calling `visit` until it returns false
    // or the order ends. Every candidate is still the caller's to confirm
    // against the live field; this only says where to look.
    //
    // Answers:
    //   Walked       the walk ran from the bound (possibly visiting nothing,
    //                at the end of the order).
    //   Absent       the backend KNOWS no entry carries exactly this value;
    //                nothing was visited. Only an exact-lookup backend says
    //                this; with SET NEAR on the caller still walks.
    //   Unsupported  this backend cannot answer this walk; anything `visit`
    //                saw must be discarded and the caller falls back to its
    //                own linear walk. The DEFAULT, so a backend that does not
    //                override changes nothing.
    enum class ValueWalk { Walked, Absent, Unsupported };
    virtual ValueWalk walkValue(const std::string& value, bool backward,
                                const std::function<bool(RecNo)>& visit) const
    {
        (void)value; (void)backward; (void)visit;
        return ValueWalk::Unsupported;
    }

    // ORDER WALKS (2026-12-14 PT, scoping doc section 16). The neutral way for
    // the order pipeline (order_iterator, logical_nav, order_nav) to walk an
    // index without casting to a concrete backend. Same answers as walkValue;
    // the DEFAULT is Unsupported and the caller keeps its own walk.
    //   walkAll    every record in index order (backward: last to first).
    //   walkAfter  the records after `from` in index order (backward: the
    //              records before it, nearest first), `from` itself not
    //              visited. Unsupported when `from` is not in the index.
    //              `fromKey` is `from`'s stored key when the caller has it
    //              (IndexManager::buildActiveTagBaseKeyFromCurrentRecord); a
    //              backend that locates entries by key (CDX: key + recno)
    //              needs it and answers Unsupported on an empty key, one that
    //              locates by record number (CNX) ignores it. Index object
    //              ruling I-c, 2026-12-14 PT.
    virtual ValueWalk walkAll(bool backward, const std::function<bool(RecNo)>& visit) const
    {
        (void)backward; (void)visit;
        return ValueWalk::Unsupported;
    }
    virtual ValueWalk walkAfter(RecNo from, const Key& fromKey, bool backward,
                                const std::function<bool(RecNo)>& visit) const
    {
        (void)from; (void)fromKey; (void)backward; (void)visit;
        return ValueWalk::Unsupported;
    }

    // ENGINE REPORT (B-j). Which in-memory engine serves this index and
    // whether a WORKSPACE LOAD pinned it. Empty and false for a backend with
    // one engine (B-j: shown only where more than one engine is possible).
    virtual std::string engineName() const { return {}; }
    virtual bool enginePinned() const { return false; }


    // RECNO64 capability report: the largest record number this backend can store
    // and return without truncation. 64-bit backends (CDX/LMDB, B+tree) support the
    // full range (default). Classic 32-bit on-disk formats (CNX, legacy .inx)
    // override this so an x64 table bound to an insufficient backend can be
    // rejected with a clear error instead of silently truncating record numbers
    // beyond UINT32_MAX. Reporting only -- not intense classic-32 support.
    virtual std::uint64_t maxRecordNumber() const { return UINT64_MAX; }
    bool supportsWideRecords() const { return maxRecordNumber() > UINT32_MAX; }

    // MAINTENANCE capability report -- the second capability axis of the open
    // index API, and a sibling of maxRecordNumber() above.
    //
    // Answers "can this backend keep itself CORRECT across a single record
    // mutation, through upsert/erase, without a full rebuild?" It does NOT
    // answer "which backend is this", and callers must not infer it from the
    // concrete type. Deciding maintenance policy by asking `isCdx()` or
    // `isCnx()` is what this replaces: that phrasing has to be revisited every
    // time a backend is added or gains a capability, and it was already wrong
    // once -- CNX gained working upsert/erase (XIDX-TXN-02 M1) while the commit
    // seam still classed it as rebuild-only.
    //
    // THE DEFAULT IS FALSE, AND THAT IS DELIBERATE. False is the safe answer:
    // a backend that does not override this gets a full rebuild, which is slow
    // but correct. If the default were true, forgetting to override would leave
    // a silently stale index that reports success -- the exact failure shape
    // this codebase treats as its most common defect. Cost of the safe default
    // is wasted work; cost of the unsafe default is wrong data.
    //
    // Returning true is a CLAIM, and it carries obligations:
    //   - upsert() and erase() must actually maintain, not set a stale flag
    //     and return normally.
    //   - the maintained ordering must be identical to the ordering a
    //     rebuild() would produce, or a REBUILD will silently change results.
    //   - wasStale() must report honestly when maintenance could not happen.
    // Prove those with a runtime regression before flipping this to true.
    virtual bool maintainsIncrementally() const { return false; }

    // DURABILITY. Write any maintained-but-unpersisted state to the container.
    //
    // A THIRD, INDEPENDENT AXIS. maintainsIncrementally() says the index stays
    // correct across a mutation; it says nothing about whether that correctness
    // survives a close. CNX proves the two come apart: it maintained correctly
    // from XIDX-TXN-02 M1 while its permutation lived only in memory, so the
    // ordering was right all session and reverted on the next load. Callers
    // asking "is this durable" must ask here, not there.
    //
    // DEFAULT IS NO-OP SUCCESS, and that asymmetry with maintainsIncrementally()
    // is deliberate. There, silence means "cannot maintain" and the caller must
    // do the work itself, so false is the safe answer. Here, a backend with
    // nothing to persist -- one that writes through on every mutation, like
    // CDX/LMDB -- has already met the obligation, and returning false would
    // report a failure that did not happen. NOTHING TO SAVE IS SUCCESS. This is
    // the same lesson beginBulkWrite() had to be taught the hard way: refusing
    // an operation a backend does not need is not safety, it is a false alarm
    // that denies the caller a path it was entitled to.
    //
    // Implementations must be idempotent: saving twice with no intervening
    // mutation must be harmless, because close-time and commit-time saves can
    // both fire for the same edit.
    //
    // On false, *err (when non-null) carries a reportable reason. The caller
    // should treat the index as needing a rebuild.
    virtual bool save(std::string* err = nullptr) { (void)err; return true; }

    // OTHER WRITERS (OI-102). A backend that holds the index in memory calls
    // this moment "before I maintain it": take over what another program saved
    // since it was loaded. The default is success with nothing to do, right for
    // a backend whose store is shared by every program (CDX/LMDB). False means
    // the index could not be read again; it is then stale.
    virtual bool refresh(std::string* err = nullptr) { (void)err; return true; }
};

} // namespace xindex