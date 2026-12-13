// @dottalk.file v1
// subsystem: cnx
// layer: header
// owns: format codec 'cnx' (generated from src/formats/spec/cnx.json)
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// GENERATED FILE -- DO NOT EDIT.
// Source: src/formats/spec/cnx.json (spec 'cnx', version 1)
// Generator: tools/formats/gen_format_codecs.py; drift is a CTest failure.
//
// House CNX container: file header and tag directory entry
// AIF-186 M-b: every on-disk integer is little-endian, on every host.
//
// Include cnx/cnx.hpp, not this file: it is
// included from there, after the carrier structs are declared.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>

#include "xbase/byte_order.hpp"

namespace cnxfile::disk {

// ---- CNXHeader (56 bytes): File header at offset 0.
inline constexpr std::size_t kCNXHeaderSize = 56;
static_assert(sizeof(::cnxfile::CNXHeader) == 56, "CNXHeader: carrier size differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, magic) == 0, "CNXHeader.magic: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, version) == 4, "CNXHeader.version: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, page_size) == 8, "CNXHeader.page_size: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, flags) == 12, "CNXHeader.flags: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, tagdir_offset) == 16, "CNXHeader.tagdir_offset: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, tag_count) == 24, "CNXHeader.tag_count: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, reserved0) == 28, "CNXHeader.reserved0: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, reserved1) == 32, "CNXHeader.reserved1: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, reserved2) == 40, "CNXHeader.reserved2: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::CNXHeader, reserved3) == 48, "CNXHeader.reserved3: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::cnxfile::CNXHeader& r) noexcept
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

inline void encode(const ::cnxfile::CNXHeader& r, unsigned char* p) noexcept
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

inline bool read(std::istream& in, ::cnxfile::CNXHeader& r)
{
    unsigned char b[56];
    if (!in.read(reinterpret_cast<char*>(b), 56)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::cnxfile::CNXHeader& r)
{
    unsigned char b[56];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 56));
}

// ---- TagDirEntry (96 bytes): One per tag, tag_count of them at tagdir_offset.
inline constexpr std::size_t kTagDirEntrySize = 96;
static_assert(sizeof(::cnxfile::TagDirEntry) == 96, "TagDirEntry: carrier size differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, name) == 0, "TagDirEntry.name: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, tag_id) == 32, "TagDirEntry.tag_id: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, flags) == 36, "TagDirEntry.flags: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, collation_id) == 40, "TagDirEntry.collation_id: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, pad0) == 44, "TagDirEntry.pad0: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, expr_hash64) == 48, "TagDirEntry.expr_hash64: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, for_hash64) == 56, "TagDirEntry.for_hash64: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, root_page_off) == 64, "TagDirEntry.root_page_off: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, key_type) == 72, "TagDirEntry.key_type: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, key_len) == 76, "TagDirEntry.key_len: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, stats_rec) == 80, "TagDirEntry.stats_rec: carrier offset differs from the spec");
static_assert(offsetof(::cnxfile::TagDirEntry, updated_ts) == 88, "TagDirEntry.updated_ts: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::cnxfile::TagDirEntry& r) noexcept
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

inline void encode(const ::cnxfile::TagDirEntry& r, unsigned char* p) noexcept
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

inline bool read(std::istream& in, ::cnxfile::TagDirEntry& r)
{
    unsigned char b[96];
    if (!in.read(reinterpret_cast<char*>(b), 96)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::cnxfile::TagDirEntry& r)
{
    unsigned char b[96];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 96));
}

} // namespace cnxfile::disk
