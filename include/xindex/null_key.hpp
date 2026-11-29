// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-169
// owner: member.derald
// status: supported
#pragma once

// NULL IN AN INDEX KEY (AIF-169 P4, owner "go" 2026-11-29).
//
// Until P4 every key builder read the cell with get(), and get() of a NULL is
// "", so a NULL was keyed exactly like a blank: it sorted among the blanks, a
// SEEK for blank could land on it, and changing a blank to NULL did not move
// the row. The owner's rulings fix the meaning:
//
//   R3  a blank in a nullable column is a VALUE, distinct from NULL;
//   R4 (card 2026-11-29)  NULL is the LOWEST value: first under ASC, last
//       under DESC;
//   R5  native commands stay VFP-style, and an equality seek never lands on a
//       NULL row.
//
// THE ONE RULE, used by every builder that stores key bytes (the LMDB-backed
// CDX: IndexManager's seam keys, CdxBackend::rebuild, BUILDLMDB) and by every
// probe that has to match them (SEEK's keyed fast path, SQLSEL's join probe):
//
//   A tag over a field that is NOT nullable keys exactly as before. Same bytes,
//   so no existing index changes and nothing needs a rebuild.
//
//   A tag over a NULLABLE field puts one class byte in front of every key:
//       kNullClass  (0x00) followed by keylen 0x00 bytes   -- a NULL cell
//       kValueClass (0x01) followed by the usual key        -- any value,
//                                                              blank included
//   so every NULL sorts below every value, NULL and blank can never collide,
//   and both classes have the same fixed length.
//
// This is the form Visual FoxPro uses for nullable index keys (a one-byte
// null indicator ahead of the key), which is why the design doc calls it the
// gold standard.
//
// Backends that store only record numbers (CNX, native CDX-V64) order by
// re-reading the live table and need no key bytes; they use cell_is_null()
// to put a NULL first in their own comparator.
//
// OLD TAGS. A nullable field's LMDB tag built before P4 holds unprefixed keys.
// The format tells them apart without a stamp: a P4 key always starts with
// 0x00 or 0x01, and an old key starts with its first character, which is a
// space (0x20) or higher for any blank or text value. looks_unprefixed()
// reads that from the LAST key, the largest one, and the tag refuses with a
// rebuild instruction instead of answering from mixed formats.

#include "xbase.hpp"
#include "xindex/key_common.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace xindex::nullkey {

inline constexpr std::uint8_t kNullClass  = 0x00;
inline constexpr std::uint8_t kValueClass = 0x01;

// Does a tag over this field carry the class byte? A property of the TABLE.
inline bool field_keys_carry_class(const xbase::DbArea& A, int field1) noexcept
{
    return field1 > 0 && A.fieldIsNullable(field1);
}

// Is this cell NULL in the row as get() would read it (the staged row)?
inline bool cell_is_null(const xbase::DbArea& A, int field1) noexcept
{
    return field1 > 0 && A.fieldIsNullable(field1) && A.fieldIsNull(field1);
}

// The stored key for a VALUE whose base key bytes are `base`.
inline Key value_key(const Key& base, bool carries_class)
{
    if (!carries_class) return base;
    Key out;
    out.reserve(base.size() + 1);
    out.push_back(kValueClass);
    out.insert(out.end(), base.begin(), base.end());
    return out;
}

// The stored key for a NULL cell on a field whose value keys are keylen long.
inline Key null_key(std::size_t keylen)
{
    return Key(keylen + 1, kNullClass);   // kNullClass, then keylen 0x00 bytes
}

// A user's seek text, already normalized, as the prefix a stored value key
// starts with.
inline std::string value_probe(const std::string& norm, bool carries_class)
{
    if (!carries_class) return norm;
    std::string out;
    out.reserve(norm.size() + 1);
    out.push_back(static_cast<char>(kValueClass));
    out += norm;
    return out;
}

// True when a stored key on a class-carrying tag was written without the
// class byte (a tag built before P4).
inline bool looks_unprefixed(const void* data, std::size_t size) noexcept
{
    if (!data || size == 0) return false;
    const auto first = *static_cast<const std::uint8_t*>(data);
    return first > kValueClass;
}

} // namespace xindex::nullkey
