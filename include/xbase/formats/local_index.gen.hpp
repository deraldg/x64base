// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns: format codec 'local_index' (generated from src/formats/spec/local_index.json)
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// GENERATED FILE -- DO NOT EDIT.
// Source: src/formats/spec/local_index.json (spec 'local_index', version 1)
// Generator: tools/formats/gen_format_codecs.py; drift is a CTest failure.
//
// Local index stub (SCX and SIX): file header and tag descriptor
// AIF-186 M-b: every on-disk integer is little-endian, on every host.
//
// Include xindex/local_index_stub.hpp, not this file: it is
// included from there, after the carrier structs are declared.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>

#include "xbase/byte_order.hpp"

namespace xindex::disk {

// ---- LocalIndexHeader (56 bytes): File header at offset 0.
inline constexpr std::size_t kLocalIndexHeaderSize = 56;
static_assert(sizeof(::xindex::LocalIndexHeader) == 56, "LocalIndexHeader: carrier size differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, family) == 0, "LocalIndexHeader.family: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, format) == 4, "LocalIndexHeader.format: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, version) == 8, "LocalIndexHeader.version: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, fp.codec_version) == 12, "LocalIndexHeader.fp.codec_version: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, fp.cpr) == 16, "LocalIndexHeader.fp.cpr: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, fp.field_count) == 20, "LocalIndexHeader.fp.field_count: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, fp.key_hash) == 24, "LocalIndexHeader.fp.key_hash: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, tag_count) == 28, "LocalIndexHeader.tag_count: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, tag_dir_offset) == 32, "LocalIndexHeader.tag_dir_offset: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, reserved0) == 40, "LocalIndexHeader.reserved0: carrier offset differs from the spec");
static_assert(offsetof(::xindex::LocalIndexHeader, reserved1) == 48, "LocalIndexHeader.reserved1: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xindex::LocalIndexHeader& r) noexcept
{
    std::memcpy(r.family, p + 0, 4);
    r.format = static_cast<decltype(r.format)>(::xbase::le::load_u32(p + 4));
    r.version = static_cast<decltype(r.version)>(::xbase::le::load_u32(p + 8));
    r.fp.codec_version = static_cast<decltype(r.fp.codec_version)>(::xbase::le::load_u32(p + 12));
    r.fp.cpr = static_cast<decltype(r.fp.cpr)>(::xbase::le::load_u32(p + 16));
    r.fp.field_count = static_cast<decltype(r.fp.field_count)>(::xbase::le::load_u32(p + 20));
    r.fp.key_hash = static_cast<decltype(r.fp.key_hash)>(::xbase::le::load_u32(p + 24));
    r.tag_count = static_cast<decltype(r.tag_count)>(::xbase::le::load_u32(p + 28));
    r.tag_dir_offset = static_cast<decltype(r.tag_dir_offset)>(::xbase::le::load_u64(p + 32));
    r.reserved0 = static_cast<decltype(r.reserved0)>(::xbase::le::load_u64(p + 40));
    r.reserved1 = static_cast<decltype(r.reserved1)>(::xbase::le::load_u64(p + 48));
}

inline void encode(const ::xindex::LocalIndexHeader& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.family, 4);
    ::xbase::le::store_u32(p + 4, r.format);
    ::xbase::le::store_u32(p + 8, r.version);
    ::xbase::le::store_u32(p + 12, r.fp.codec_version);
    ::xbase::le::store_u32(p + 16, r.fp.cpr);
    ::xbase::le::store_u32(p + 20, r.fp.field_count);
    ::xbase::le::store_u32(p + 24, r.fp.key_hash);
    ::xbase::le::store_u32(p + 28, r.tag_count);
    ::xbase::le::store_u64(p + 32, r.tag_dir_offset);
    ::xbase::le::store_u64(p + 40, r.reserved0);
    ::xbase::le::store_u64(p + 48, r.reserved1);
}

inline bool read(std::istream& in, ::xindex::LocalIndexHeader& r)
{
    unsigned char b[56];
    if (!in.read(reinterpret_cast<char*>(b), 56)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xindex::LocalIndexHeader& r)
{
    unsigned char b[56];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 56));
}

// ---- TagDesc (56 bytes): One per tag.
inline constexpr std::size_t kTagDescSize = 56;
static_assert(sizeof(::xindex::TagDesc) == 56, "TagDesc: carrier size differs from the spec");
static_assert(offsetof(::xindex::TagDesc, name) == 0, "TagDesc.name: carrier offset differs from the spec");
static_assert(offsetof(::xindex::TagDesc, field_index1) == 32, "TagDesc.field_index1: carrier offset differs from the spec");
static_assert(offsetof(::xindex::TagDesc, flags) == 36, "TagDesc.flags: carrier offset differs from the spec");
static_assert(offsetof(::xindex::TagDesc, root_offset) == 40, "TagDesc.root_offset: carrier offset differs from the spec");
static_assert(offsetof(::xindex::TagDesc, entry_count) == 48, "TagDesc.entry_count: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xindex::TagDesc& r) noexcept
{
    std::memcpy(r.name, p + 0, 32);
    r.field_index1 = static_cast<decltype(r.field_index1)>(::xbase::le::load_u32(p + 32));
    r.flags = static_cast<decltype(r.flags)>(::xbase::le::load_u32(p + 36));
    r.root_offset = static_cast<decltype(r.root_offset)>(::xbase::le::load_u64(p + 40));
    r.entry_count = static_cast<decltype(r.entry_count)>(::xbase::le::load_u64(p + 48));
}

inline void encode(const ::xindex::TagDesc& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.name, 32);
    ::xbase::le::store_u32(p + 32, r.field_index1);
    ::xbase::le::store_u32(p + 36, r.flags);
    ::xbase::le::store_u64(p + 40, r.root_offset);
    ::xbase::le::store_u64(p + 48, r.entry_count);
}

inline bool read(std::istream& in, ::xindex::TagDesc& r)
{
    unsigned char b[56];
    if (!in.read(reinterpret_cast<char*>(b), 56)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xindex::TagDesc& r)
{
    unsigned char b[56];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 56));
}

} // namespace xindex::disk
