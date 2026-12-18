// @dottalk.file v1
// subsystem: memo
// layer: header
// owns: the strict text read of one x64 memo object id
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: supported
#pragma once

// STRICT MEMO TEXT, ONE OWNER (AIF-206 ruling F-j, 2026-12-15). Two callers
// need the same answer and live in libraries that do not link each other:
// EXPORT ... MEMO TEXT (cli, via cli_memo::read_memo_text_strict) and the
// pydottalk binding (links xbase/memo/xindex only). So the x64 rule lives
// here, header-only, and both call it. Never falls back to the object id and
// never swallows a failure: a blank or never-written slot is empty text, a
// readable text object is its bytes, anything else is a refusal with a reason.

#include "memo/memostore.hpp"

#include <cstdint>
#include <string>

namespace dottalk::memo {

enum class StrictTextAnswer { Text, Refused };

// A NEVER-WRITTEN SLOT. APPEND BLANK space-fills the record, so an x64 memo
// slot nobody has written reads back as eight 0x20 bytes, i.e. this object
// id (measured 2026-12-15: plain EXPORT writes 2314885530818453536 for such a
// row, LIST shows "23148855"). It is a blank memo, not an unreadable one.
inline constexpr std::uint64_t kSpaceFilledMemoSlot = 0x2020202020202020ULL;

inline StrictTextAnswer read_text_strict_by_id(MemoStore* store,
                                               std::uint64_t object_id,
                                               std::string& out,
                                               std::string& reason)
{
    out.clear();
    reason.clear();
    if (object_id == 0 || object_id == kSpaceFilledMemoSlot)
        return StrictTextAnswer::Text;
    if (!store) {
        reason = "memo backend not attached";
        return StrictTextAnswer::Refused;
    }
    MemoPayloadKind kind = MemoPayloadKind::Unknown;
    std::string payload;
    if (!store->get_payload_id(object_id, payload, &kind)) {
        reason = "memo object " + std::to_string(object_id) + " could not be read";
        return StrictTextAnswer::Refused;
    }
    if (kind == MemoPayloadKind::Binary) {
        reason = "memo object " + std::to_string(object_id) + " is binary, not text";
        return StrictTextAnswer::Refused;
    }
    out = std::move(payload);
    return StrictTextAnswer::Text;
}

// THE BLOB READ (DQ-0084 phase B1, 2026-12-18 PT). The pair of the text read
// above for an x64 W field: a blank or never-written slot is the EMPTY BLOB
// (zero bytes; NULL is the null bitmap's business and is decided before this
// is asked), a live Binary object is its bytes exactly, and anything else --
// no store, an unreadable id, a TEXT object behind a BLOB slot -- refuses with
// a reason rather than handing back the id or text as if it were bytes.
enum class StrictBlobAnswer { Bytes, Refused };

inline StrictBlobAnswer read_blob_strict_by_id(MemoStore* store,
                                               std::uint64_t object_id,
                                               std::string& out,
                                               std::string& reason)
{
    out.clear();
    reason.clear();
    if (object_id == 0 || object_id == kSpaceFilledMemoSlot)
        return StrictBlobAnswer::Bytes;
    if (!store) {
        reason = "memo backend not attached";
        return StrictBlobAnswer::Refused;
    }
    MemoPayloadKind kind = MemoPayloadKind::Unknown;
    std::string payload;
    if (!store->get_payload_id(object_id, payload, &kind)) {
        reason = "BLOB object " + std::to_string(object_id) + " could not be read";
        return StrictBlobAnswer::Refused;
    }
    if (kind != MemoPayloadKind::Binary) {
        reason = "object " + std::to_string(object_id) + " behind a BLOB field is text, not bytes";
        return StrictBlobAnswer::Refused;
    }
    out = std::move(payload);
    return StrictBlobAnswer::Bytes;
}

// THE BLOB WRITE (DQ-0084 B4, 2026-12-18 PT; hoisted out of the CLI's
// blob_object_for_bytes so the CLI and pydottalk share one writer). Turns
// `bytes` into the value a W slot stores: "" for the empty BLOB (no object),
// else the decimal id of a Binary object, copy-on-write from `old_id`
// (MemoStore::update_binary_id). `old_id` is the slot's current id; pass 0
// when the cell is NULL, blank or names a missing object. The caller writes
// the stored value into the record. Refuses with a reason, writing nothing.
enum class BlobStoreAnswer { Stored, OverLimit, NoStore, WriteFailed };

inline BlobStoreAnswer store_blob_bytes(MemoStore* store,
                                        std::uint64_t old_id,
                                        const std::string& bytes,
                                        std::uint64_t limit,
                                        std::string& stored_out,
                                        std::string& reason)
{
    stored_out.clear();
    reason.clear();
    if (static_cast<std::uint64_t>(bytes.size()) > limit) return BlobStoreAnswer::OverLimit;
    if (!store) { reason = "memo backend not attached"; return BlobStoreAnswer::NoStore; }
    if (old_id == kSpaceFilledMemoSlot) old_id = 0;
    if (old_id != 0 && !store->exists_id(old_id)) old_id = 0;
    if (bytes.empty()) return BlobStoreAnswer::Stored;
    std::uint64_t new_id = 0;
    std::string err;
    if (!store->update_binary_id(old_id, bytes, new_id, &err) || new_id == 0) {
        reason = "the BLOB store write failed" + (err.empty() ? std::string() : ": " + err);
        return BlobStoreAnswer::WriteFailed;
    }
    stored_out = std::to_string(new_id);
    return BlobStoreAnswer::Stored;
}

} // namespace dottalk::memo
