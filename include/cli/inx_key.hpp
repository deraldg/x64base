// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-169
// owner: member.derald
// status: supported
#pragma once

// THE BYTES OF A 2INX KEY (DQ-0083, owner "fix" 2026-12-18 PT).
//
// A 2INX is a sorted file of FIXED-SIZE (key, recno) entries; every reader
// (order_nav stepping, INDEXSEEK's binary search, the relation hop) finds
// entry i at entries_off + i * (keylen + 4). Until this header the two writers
// disagreed and both were wrong for numbers:
//
//   INDEX ON  padded only C keys; a numeric key was get()'s trimmed text
//             ("1", "10"), so entries were not fixed-size and every reader
//             walked garbage past the first short key. Measured 2026-12-17 PT
//             by the RELSEEKINX work.
//   REINDEX   padded every key on the RIGHT, so numbers ordered as text:
//             1, 10, 100, 2 (and -5 above 3).
//
// ONE BUILDER now, used by INDEX ON and REINDEX and by every probe. It is the
// house's existing order-preserving key, xindex/lmdb_key.hpp base_key_text
// (dogfood: the LMDB tags fixed the same text-order bug on 2026-12-06):
//
//   C        upper-cased, cut or padded with spaces to the field length
//            (the bytes INDEX ON always wrote, so a C 2INX is unchanged)
//   N F I B Y  lmdbkey::numeric_key: kNumericKeyLen (34) bytes whose byte
//            order is numeric order, negatives included; blank = all spaces,
//            below every value. keylen in the header is 34, not the field
//            length.
//   others   cut or padded with spaces to the field length.
//
// A nullable field's class byte (inx_null.hpp) goes in front, unchanged.
//
// VERSION. Files written with these keys say version 3 in the header. A
// version-2 file over a numeric field holds the old text keys, so readers
// that compare key bytes refuse it with "rebuild with REINDEX or INDEX ON";
// a C, D or L 2INX of version 2 has the same bytes and stays valid.

#include "xbase.hpp"
#include "xindex/lmdb_key.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace dottalk::inxkey {

inline constexpr std::uint16_t kVersion = 3;            // written by both builders
inline constexpr std::uint16_t kFirstEncodedVersion = 3; // numeric keys encoded from here

inline bool is_numeric(char type) noexcept { return xindex::lmdbkey::is_numeric_type(type); }

// The key length without the null class byte.
inline std::size_t base_length(const xbase::FieldDef& fd) noexcept
{
    return xindex::lmdbkey::base_key_length(fd.type, static_cast<std::size_t>(fd.length));
}

// The base key (no class byte) for a cell's get() text, or for a probe value.
inline std::string base_key(const xbase::FieldDef& fd, const std::string& raw)
{
    return xindex::lmdbkey::base_key_text(fd.type, static_cast<std::size_t>(fd.length), raw);
}

// True when a 2INX of this version holds keys a reader can compare against
// base_key() probes: always for non-numeric fields, version 3+ for numerics.
inline bool version_keys_comparable(const xbase::FieldDef& fd, std::uint16_t version) noexcept
{
    return !is_numeric(fd.type) || version >= kFirstEncodedVersion;
}

// A stored base key read back as text (trailing spaces trimmed for text keys;
// numeric keys decoded; a blank numeric reads ""). False for bytes that are
// not a key of this field.
inline bool key_text(const xbase::FieldDef& fd, const std::string& key, std::string& out)
{
    if (is_numeric(fd.type)) return xindex::lmdbkey::numeric_key_text(key, out);
    out = key;
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return true;
}

} // namespace dottalk::inxkey
