// @dottalk.file v1
// subsystem: memo
// layer: header
// owns: format codec 'dtx' (generated from src/formats/spec/dtx.json)
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// GENERATED FILE -- DO NOT EDIT.
// Source: src/formats/spec/dtx.json (spec 'dtx', version 1)
// Generator: tools/formats/gen_format_codecs.py; drift is a CTest failure.
//
// DTX memo store: file header and object header
// AIF-186 M-b: every on-disk integer is little-endian, on every host.
//
// Include memo/dtx_format.hpp, not this file: it is
// included from there, after the carrier structs are declared.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>

#include "xbase/byte_order.hpp"

namespace dottalk::memo::dtx::disk {

// ---- DtxHeader (4096 bytes): File header at offset 0.
inline constexpr std::size_t kDtxHeaderSize = 4096;
static_assert(sizeof(::dottalk::memo::dtx::DtxHeader) == 4096, "DtxHeader: carrier size differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, magic) == 0, "DtxHeader.magic: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, version_major) == 4, "DtxHeader.version_major: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, version_minor) == 6, "DtxHeader.version_minor: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, header_bytes) == 8, "DtxHeader.header_bytes: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, object_align) == 12, "DtxHeader.object_align: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, file_flags) == 16, "DtxHeader.file_flags: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, next_object_id) == 20, "DtxHeader.next_object_id: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, object_count_live) == 28, "DtxHeader.object_count_live: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, object_count_dead) == 36, "DtxHeader.object_count_dead: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, first_object_offset) == 44, "DtxHeader.first_object_offset: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, append_offset) == 52, "DtxHeader.append_offset: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, reserved_root1) == 60, "DtxHeader.reserved_root1: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, reserved_root2) == 68, "DtxHeader.reserved_root2: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, reserved_root3) == 76, "DtxHeader.reserved_root3: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, header_crc32) == 84, "DtxHeader.header_crc32: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, reserved32) == 88, "DtxHeader.reserved32: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxHeader, reserved) == 92, "DtxHeader.reserved: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::dottalk::memo::dtx::DtxHeader& r) noexcept
{
    std::memcpy(r.magic, p + 0, 4);
    r.version_major = static_cast<decltype(r.version_major)>(::xbase::le::load_u16(p + 4));
    r.version_minor = static_cast<decltype(r.version_minor)>(::xbase::le::load_u16(p + 6));
    r.header_bytes = static_cast<decltype(r.header_bytes)>(::xbase::le::load_u32(p + 8));
    r.object_align = static_cast<decltype(r.object_align)>(::xbase::le::load_u32(p + 12));
    r.file_flags = static_cast<decltype(r.file_flags)>(::xbase::le::load_u32(p + 16));
    r.next_object_id = static_cast<decltype(r.next_object_id)>(::xbase::le::load_u64(p + 20));
    r.object_count_live = static_cast<decltype(r.object_count_live)>(::xbase::le::load_u64(p + 28));
    r.object_count_dead = static_cast<decltype(r.object_count_dead)>(::xbase::le::load_u64(p + 36));
    r.first_object_offset = static_cast<decltype(r.first_object_offset)>(::xbase::le::load_u64(p + 44));
    r.append_offset = static_cast<decltype(r.append_offset)>(::xbase::le::load_u64(p + 52));
    r.reserved_root1 = static_cast<decltype(r.reserved_root1)>(::xbase::le::load_u64(p + 60));
    r.reserved_root2 = static_cast<decltype(r.reserved_root2)>(::xbase::le::load_u64(p + 68));
    r.reserved_root3 = static_cast<decltype(r.reserved_root3)>(::xbase::le::load_u64(p + 76));
    r.header_crc32 = static_cast<decltype(r.header_crc32)>(::xbase::le::load_u32(p + 84));
    r.reserved32 = static_cast<decltype(r.reserved32)>(::xbase::le::load_u32(p + 88));
    std::memcpy(r.reserved, p + 92, 4004);
}

inline void encode(const ::dottalk::memo::dtx::DtxHeader& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.magic, 4);
    ::xbase::le::store_u16(p + 4, r.version_major);
    ::xbase::le::store_u16(p + 6, r.version_minor);
    ::xbase::le::store_u32(p + 8, r.header_bytes);
    ::xbase::le::store_u32(p + 12, r.object_align);
    ::xbase::le::store_u32(p + 16, r.file_flags);
    ::xbase::le::store_u64(p + 20, r.next_object_id);
    ::xbase::le::store_u64(p + 28, r.object_count_live);
    ::xbase::le::store_u64(p + 36, r.object_count_dead);
    ::xbase::le::store_u64(p + 44, r.first_object_offset);
    ::xbase::le::store_u64(p + 52, r.append_offset);
    ::xbase::le::store_u64(p + 60, r.reserved_root1);
    ::xbase::le::store_u64(p + 68, r.reserved_root2);
    ::xbase::le::store_u64(p + 76, r.reserved_root3);
    ::xbase::le::store_u32(p + 84, r.header_crc32);
    ::xbase::le::store_u32(p + 88, r.reserved32);
    std::memcpy(p + 92, r.reserved, 4004);
}

inline bool read(std::istream& in, ::dottalk::memo::dtx::DtxHeader& r)
{
    unsigned char b[4096];
    if (!in.read(reinterpret_cast<char*>(b), 4096)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::dottalk::memo::dtx::DtxHeader& r)
{
    unsigned char b[4096];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 4096));
}

// ---- DtxObjectHeader (56 bytes): Precedes every object's payload.
inline constexpr std::size_t kDtxObjectHeaderSize = 56;
static_assert(sizeof(::dottalk::memo::dtx::DtxObjectHeader) == 56, "DtxObjectHeader: carrier size differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, tag) == 0, "DtxObjectHeader.tag: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, state) == 4, "DtxObjectHeader.state: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, kind) == 6, "DtxObjectHeader.kind: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, object_id) == 8, "DtxObjectHeader.object_id: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, payload_bytes) == 16, "DtxObjectHeader.payload_bytes: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, logical_bytes) == 24, "DtxObjectHeader.logical_bytes: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, payload_crc32) == 32, "DtxObjectHeader.payload_crc32: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, reserved32) == 36, "DtxObjectHeader.reserved32: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, previous_version_of) == 40, "DtxObjectHeader.previous_version_of: carrier offset differs from the spec");
static_assert(offsetof(::dottalk::memo::dtx::DtxObjectHeader, reserved64) == 48, "DtxObjectHeader.reserved64: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::dottalk::memo::dtx::DtxObjectHeader& r) noexcept
{
    std::memcpy(r.tag, p + 0, 4);
    r.state = static_cast<decltype(r.state)>(::xbase::le::load_u16(p + 4));
    r.kind = static_cast<decltype(r.kind)>(::xbase::le::load_u16(p + 6));
    r.object_id = static_cast<decltype(r.object_id)>(::xbase::le::load_u64(p + 8));
    r.payload_bytes = static_cast<decltype(r.payload_bytes)>(::xbase::le::load_u64(p + 16));
    r.logical_bytes = static_cast<decltype(r.logical_bytes)>(::xbase::le::load_u64(p + 24));
    r.payload_crc32 = static_cast<decltype(r.payload_crc32)>(::xbase::le::load_u32(p + 32));
    r.reserved32 = static_cast<decltype(r.reserved32)>(::xbase::le::load_u32(p + 36));
    r.previous_version_of = static_cast<decltype(r.previous_version_of)>(::xbase::le::load_u64(p + 40));
    r.reserved64 = static_cast<decltype(r.reserved64)>(::xbase::le::load_u64(p + 48));
}

inline void encode(const ::dottalk::memo::dtx::DtxObjectHeader& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.tag, 4);
    ::xbase::le::store_u16(p + 4, r.state);
    ::xbase::le::store_u16(p + 6, r.kind);
    ::xbase::le::store_u64(p + 8, r.object_id);
    ::xbase::le::store_u64(p + 16, r.payload_bytes);
    ::xbase::le::store_u64(p + 24, r.logical_bytes);
    ::xbase::le::store_u32(p + 32, r.payload_crc32);
    ::xbase::le::store_u32(p + 36, r.reserved32);
    ::xbase::le::store_u64(p + 40, r.previous_version_of);
    ::xbase::le::store_u64(p + 48, r.reserved64);
}

inline bool read(std::istream& in, ::dottalk::memo::dtx::DtxObjectHeader& r)
{
    unsigned char b[56];
    if (!in.read(reinterpret_cast<char*>(b), 56)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::dottalk::memo::dtx::DtxObjectHeader& r)
{
    unsigned char b[56];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 56));
}

} // namespace dottalk::memo::dtx::disk
