// @dottalk.file v1
// subsystem: cdx
// layer: header
// owns: format codec 'cdx' (generated from src/formats/spec/cdx.json)
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// GENERATED FILE -- DO NOT EDIT.
// Source: src/formats/spec/cdx.json (spec 'cdx', version 1)
// Generator: tools/formats/gen_format_codecs.py; drift is a CTest failure.
//
// House CDX container: file header, table bind, tag directory entry
// AIF-186 M-b: every on-disk integer is little-endian, on every host.
//
// Include cdx/cdx.hpp, not this file: it is
// included from there, after the carrier structs are declared.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>

#include "xbase/byte_order.hpp"

namespace cdxfile::disk {

// ---- CDXHeader (56 bytes): File header at offset 0.
inline constexpr std::size_t kCDXHeaderSize = 56;
static_assert(sizeof(::cdxfile::CDXHeader) == 56, "CDXHeader: carrier size differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, magic) == 0, "CDXHeader.magic: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, version) == 4, "CDXHeader.version: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, page_size) == 8, "CDXHeader.page_size: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, flags) == 12, "CDXHeader.flags: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, tagdir_offset) == 16, "CDXHeader.tagdir_offset: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, tag_count) == 24, "CDXHeader.tag_count: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, reserved0) == 28, "CDXHeader.reserved0: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, reserved1) == 32, "CDXHeader.reserved1: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, reserved2) == 40, "CDXHeader.reserved2: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::CDXHeader, reserved3) == 48, "CDXHeader.reserved3: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::cdxfile::CDXHeader& r) noexcept
{
    r.magic = static_cast<decltype(r.magic)>(::xbase::le::load_u32(p + 0));
    r.version = static_cast<decltype(r.version)>(::xbase::le::load_u32(p + 4));
    r.page_size = static_cast<decltype(r.page_size)>(::xbase::le::load_u32(p + 8));
    r.flags = static_cast<decltype(r.flags)>(::xbase::le::load_u32(p + 12));
    r.tagdir_offset = static_cast<decltype(r.tagdir_offset)>(::xbase::le::load_u64(p + 16));
    r.tag_count = static_cast<decltype(r.tag_count)>(::xbase::le::load_u32(p + 24));
    r.reserved0 = static_cast<decltype(r.reserved0)>(::xbase::le::load_u32(p + 28));
    r.reserved1 = static_cast<decltype(r.reserved1)>(::xbase::le::load_u64(p + 32));
    r.reserved2 = static_cast<decltype(r.reserved2)>(::xbase::le::load_u64(p + 40));
    r.reserved3 = static_cast<decltype(r.reserved3)>(::xbase::le::load_u64(p + 48));
}

inline void encode(const ::cdxfile::CDXHeader& r, unsigned char* p) noexcept
{
    ::xbase::le::store_u32(p + 0, r.magic);
    ::xbase::le::store_u32(p + 4, r.version);
    ::xbase::le::store_u32(p + 8, r.page_size);
    ::xbase::le::store_u32(p + 12, r.flags);
    ::xbase::le::store_u64(p + 16, r.tagdir_offset);
    ::xbase::le::store_u32(p + 24, r.tag_count);
    ::xbase::le::store_u32(p + 28, r.reserved0);
    ::xbase::le::store_u64(p + 32, r.reserved1);
    ::xbase::le::store_u64(p + 40, r.reserved2);
    ::xbase::le::store_u64(p + 48, r.reserved3);
}

inline bool read(std::istream& in, ::cdxfile::CDXHeader& r)
{
    unsigned char b[56];
    if (!in.read(reinterpret_cast<char*>(b), 56)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::cdxfile::CDXHeader& r)
{
    unsigned char b[56];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 56));
}

// ---- TableBind (144 bytes): Identity of the table the container was built for, at offset 56.
inline constexpr std::size_t kTableBindSize = 144;
static_assert(sizeof(::cdxfile::TableBind) == 144, "TableBind: carrier size differs from the spec");
static_assert(offsetof(::cdxfile::TableBind, table_uuid) == 0, "TableBind.table_uuid: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TableBind, schema_hash64) == 16, "TableBind.schema_hash64: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TableBind, record_len) == 24, "TableBind.record_len: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TableBind, field_count) == 28, "TableBind.field_count: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TableBind, table_basename) == 32, "TableBind.table_basename: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TableBind, build_dbftime) == 72, "TableBind.build_dbftime: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TableBind, _pad) == 80, "TableBind._pad: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::cdxfile::TableBind& r) noexcept
{
    std::memcpy(r.table_uuid, p + 0, 16);
    r.schema_hash64 = static_cast<decltype(r.schema_hash64)>(::xbase::le::load_u64(p + 16));
    r.record_len = static_cast<decltype(r.record_len)>(::xbase::le::load_u32(p + 24));
    r.field_count = static_cast<decltype(r.field_count)>(::xbase::le::load_u32(p + 28));
    std::memcpy(r.table_basename, p + 32, 40);
    r.build_dbftime = static_cast<decltype(r.build_dbftime)>(::xbase::le::load_u64(p + 72));
    std::memcpy(r._pad, p + 80, 64);
}

inline void encode(const ::cdxfile::TableBind& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.table_uuid, 16);
    ::xbase::le::store_u64(p + 16, r.schema_hash64);
    ::xbase::le::store_u32(p + 24, r.record_len);
    ::xbase::le::store_u32(p + 28, r.field_count);
    std::memcpy(p + 32, r.table_basename, 40);
    ::xbase::le::store_u64(p + 72, r.build_dbftime);
    std::memcpy(p + 80, r._pad, 64);
}

inline bool read(std::istream& in, ::cdxfile::TableBind& r)
{
    unsigned char b[144];
    if (!in.read(reinterpret_cast<char*>(b), 144)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::cdxfile::TableBind& r)
{
    unsigned char b[144];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 144));
}

// ---- TagDirEntry (96 bytes): One per tag, tag_count of them at tagdir_offset.
inline constexpr std::size_t kTagDirEntrySize = 96;
static_assert(sizeof(::cdxfile::TagDirEntry) == 96, "TagDirEntry: carrier size differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, name) == 0, "TagDirEntry.name: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, tag_id) == 32, "TagDirEntry.tag_id: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, flags) == 36, "TagDirEntry.flags: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, collation_id) == 40, "TagDirEntry.collation_id: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, pad0) == 44, "TagDirEntry.pad0: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, expr_hash64) == 48, "TagDirEntry.expr_hash64: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, for_hash64) == 56, "TagDirEntry.for_hash64: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, root_page_off) == 64, "TagDirEntry.root_page_off: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, key_type) == 72, "TagDirEntry.key_type: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, key_len) == 76, "TagDirEntry.key_len: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, stats_rec) == 80, "TagDirEntry.stats_rec: carrier offset differs from the spec");
static_assert(offsetof(::cdxfile::TagDirEntry, updated_ts) == 88, "TagDirEntry.updated_ts: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::cdxfile::TagDirEntry& r) noexcept
{
    std::memcpy(r.name, p + 0, 32);
    r.tag_id = static_cast<decltype(r.tag_id)>(::xbase::le::load_u32(p + 32));
    r.flags = static_cast<decltype(r.flags)>(::xbase::le::load_u32(p + 36));
    r.collation_id = static_cast<decltype(r.collation_id)>(::xbase::le::load_u32(p + 40));
    std::memcpy(r.pad0, p + 44, 4);
    r.expr_hash64 = static_cast<decltype(r.expr_hash64)>(::xbase::le::load_u64(p + 48));
    r.for_hash64 = static_cast<decltype(r.for_hash64)>(::xbase::le::load_u64(p + 56));
    r.root_page_off = static_cast<decltype(r.root_page_off)>(::xbase::le::load_u64(p + 64));
    r.key_type = static_cast<decltype(r.key_type)>(::xbase::le::load_u32(p + 72));
    r.key_len = static_cast<decltype(r.key_len)>(::xbase::le::load_u32(p + 76));
    r.stats_rec = static_cast<decltype(r.stats_rec)>(::xbase::le::load_u64(p + 80));
    r.updated_ts = static_cast<decltype(r.updated_ts)>(::xbase::le::load_u64(p + 88));
}

inline void encode(const ::cdxfile::TagDirEntry& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.name, 32);
    ::xbase::le::store_u32(p + 32, r.tag_id);
    ::xbase::le::store_u32(p + 36, r.flags);
    ::xbase::le::store_u32(p + 40, r.collation_id);
    std::memcpy(p + 44, r.pad0, 4);
    ::xbase::le::store_u64(p + 48, r.expr_hash64);
    ::xbase::le::store_u64(p + 56, r.for_hash64);
    ::xbase::le::store_u64(p + 64, r.root_page_off);
    ::xbase::le::store_u32(p + 72, r.key_type);
    ::xbase::le::store_u32(p + 76, r.key_len);
    ::xbase::le::store_u64(p + 80, r.stats_rec);
    ::xbase::le::store_u64(p + 88, r.updated_ts);
}

inline bool read(std::istream& in, ::cdxfile::TagDirEntry& r)
{
    unsigned char b[96];
    if (!in.read(reinterpret_cast<char*>(b), 96)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::cdxfile::TagDirEntry& r)
{
    unsigned char b[96];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 96));
}

} // namespace cdxfile::disk
