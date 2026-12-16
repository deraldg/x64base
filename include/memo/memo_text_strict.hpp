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

} // namespace dottalk::memo
