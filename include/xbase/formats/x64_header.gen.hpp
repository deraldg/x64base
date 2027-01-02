// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: format codec 'x64_header' (generated from src/formats/spec/x64_header.json)
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// GENERATED FILE -- DO NOT EDIT.
// Source: src/formats/spec/x64_header.json (spec 'x64_header', version 1)
// Generator: tools/formats/gen_format_codecs.py; drift is a CTest failure.
//
// x64 table header extension, metadata locator and field metadata
// AIF-186 M-b: every on-disk integer is little-endian, on every host.
//
// Include xbase_64.hpp, not this file: it is
// included from there, after the carrier structs are declared.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>

#include "xbase/byte_order.hpp"

namespace xbase::disk {

// ---- LargeHeaderExtension (64 bytes): Follows the base header at file offset 32.
inline constexpr std::size_t kLargeHeaderExtensionSize = 64;
static_assert(sizeof(::xbase::LargeHeaderExtension) == 64, "LargeHeaderExtension: carrier size differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, record_count) == 0, "LargeHeaderExtension.record_count: carrier offset differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, data_start_64) == 8, "LargeHeaderExtension.data_start_64: carrier offset differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, record_size_64) == 16, "LargeHeaderExtension.record_size_64: carrier offset differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, autoq_next) == 24, "LargeHeaderExtension.autoq_next: carrier offset differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, table_flags) == 32, "LargeHeaderExtension.table_flags: carrier offset differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, null_bitmap_bytes) == 36, "LargeHeaderExtension.null_bitmap_bytes: carrier offset differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, write_generation) == 40, "LargeHeaderExtension.write_generation: carrier offset differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, protect_change) == 48, "LargeHeaderExtension.protect_change: carrier offset differs from the spec");
static_assert(offsetof(::xbase::LargeHeaderExtension, protect_read) == 56, "LargeHeaderExtension.protect_read: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::LargeHeaderExtension& r) noexcept
{
    r.record_count = static_cast<decltype(r.record_count)>(::xbase::le::load_u64(p + 0));
    r.data_start_64 = static_cast<decltype(r.data_start_64)>(::xbase::le::load_u64(p + 8));
    r.record_size_64 = static_cast<decltype(r.record_size_64)>(::xbase::le::load_u64(p + 16));
    r.autoq_next = static_cast<decltype(r.autoq_next)>(::xbase::le::load_u64(p + 24));
    r.table_flags = static_cast<decltype(r.table_flags)>(::xbase::le::load_u32(p + 32));
    r.null_bitmap_bytes = static_cast<decltype(r.null_bitmap_bytes)>(::xbase::le::load_u32(p + 36));
    r.write_generation = static_cast<decltype(r.write_generation)>(::xbase::le::load_u64(p + 40));
    r.protect_change = static_cast<decltype(r.protect_change)>(::xbase::le::load_u64(p + 48));
    r.protect_read = static_cast<decltype(r.protect_read)>(::xbase::le::load_u64(p + 56));
}

inline void encode(const ::xbase::LargeHeaderExtension& r, unsigned char* p) noexcept
{
    ::xbase::le::store_u64(p + 0, r.record_count);
    ::xbase::le::store_u64(p + 8, r.data_start_64);
    ::xbase::le::store_u64(p + 16, r.record_size_64);
    ::xbase::le::store_u64(p + 24, r.autoq_next);
    ::xbase::le::store_u32(p + 32, r.table_flags);
    ::xbase::le::store_u32(p + 36, r.null_bitmap_bytes);
    ::xbase::le::store_u64(p + 40, r.write_generation);
    ::xbase::le::store_u64(p + 48, r.protect_change);
    ::xbase::le::store_u64(p + 56, r.protect_read);
}

inline bool read(std::istream& in, ::xbase::LargeHeaderExtension& r)
{
    unsigned char b[64];
    if (!in.read(reinterpret_cast<char*>(b), 64)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::LargeHeaderExtension& r)
{
    unsigned char b[64];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 64));
}

// ---- X64MetaLocator (16 bytes): Reserved locator for the metadata block; not written today.
inline constexpr std::size_t kX64MetaLocatorSize = 16;
static_assert(sizeof(::xbase::X64MetaLocator) == 16, "X64MetaLocator: carrier size differs from the spec");
static_assert(offsetof(::xbase::X64MetaLocator, meta_offset) == 0, "X64MetaLocator.meta_offset: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaLocator, meta_length) == 8, "X64MetaLocator.meta_length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaLocator, meta_version) == 12, "X64MetaLocator.meta_version: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaLocator, meta_flags) == 14, "X64MetaLocator.meta_flags: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::X64MetaLocator& r) noexcept
{
    r.meta_offset = static_cast<decltype(r.meta_offset)>(::xbase::le::load_u64(p + 0));
    r.meta_length = static_cast<decltype(r.meta_length)>(::xbase::le::load_u32(p + 8));
    r.meta_version = static_cast<decltype(r.meta_version)>(::xbase::le::load_u16(p + 12));
    r.meta_flags = static_cast<decltype(r.meta_flags)>(::xbase::le::load_u16(p + 14));
}

inline void encode(const ::xbase::X64MetaLocator& r, unsigned char* p) noexcept
{
    ::xbase::le::store_u64(p + 0, r.meta_offset);
    ::xbase::le::store_u32(p + 8, r.meta_length);
    ::xbase::le::store_u16(p + 12, r.meta_version);
    ::xbase::le::store_u16(p + 14, r.meta_flags);
}

inline bool read(std::istream& in, ::xbase::X64MetaLocator& r)
{
    unsigned char b[16];
    if (!in.read(reinterpret_cast<char*>(b), 16)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::X64MetaLocator& r)
{
    unsigned char b[16];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 16));
}

// ---- X64MetaHeader (44 bytes): Opens the metadata block.
inline constexpr std::size_t kX64MetaHeaderSize = 44;
static_assert(sizeof(::xbase::X64MetaHeader) == 44, "X64MetaHeader: carrier size differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, magic) == 0, "X64MetaHeader.magic: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, version) == 4, "X64MetaHeader.version: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, flags) == 6, "X64MetaHeader.flags: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, total_length) == 8, "X64MetaHeader.total_length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, table_name_offset) == 12, "X64MetaHeader.table_name_offset: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, table_name_length) == 16, "X64MetaHeader.table_name_length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, reserved0) == 18, "X64MetaHeader.reserved0: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, field_entry_offset) == 20, "X64MetaHeader.field_entry_offset: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, field_count) == 24, "X64MetaHeader.field_count: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, string_pool_offset) == 28, "X64MetaHeader.string_pool_offset: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, string_pool_length) == 32, "X64MetaHeader.string_pool_length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, checksum) == 36, "X64MetaHeader.checksum: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64MetaHeader, reserved1) == 40, "X64MetaHeader.reserved1: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::X64MetaHeader& r) noexcept
{
    std::memcpy(r.magic, p + 0, 4);
    r.version = static_cast<decltype(r.version)>(::xbase::le::load_u16(p + 4));
    r.flags = static_cast<decltype(r.flags)>(::xbase::le::load_u16(p + 6));
    r.total_length = static_cast<decltype(r.total_length)>(::xbase::le::load_u32(p + 8));
    r.table_name_offset = static_cast<decltype(r.table_name_offset)>(::xbase::le::load_u32(p + 12));
    r.table_name_length = static_cast<decltype(r.table_name_length)>(::xbase::le::load_u16(p + 16));
    r.reserved0 = static_cast<decltype(r.reserved0)>(::xbase::le::load_u16(p + 18));
    r.field_entry_offset = static_cast<decltype(r.field_entry_offset)>(::xbase::le::load_u32(p + 20));
    r.field_count = static_cast<decltype(r.field_count)>(::xbase::le::load_u32(p + 24));
    r.string_pool_offset = static_cast<decltype(r.string_pool_offset)>(::xbase::le::load_u32(p + 28));
    r.string_pool_length = static_cast<decltype(r.string_pool_length)>(::xbase::le::load_u32(p + 32));
    r.checksum = static_cast<decltype(r.checksum)>(::xbase::le::load_u32(p + 36));
    r.reserved1 = static_cast<decltype(r.reserved1)>(::xbase::le::load_u32(p + 40));
}

inline void encode(const ::xbase::X64MetaHeader& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.magic, 4);
    ::xbase::le::store_u16(p + 4, r.version);
    ::xbase::le::store_u16(p + 6, r.flags);
    ::xbase::le::store_u32(p + 8, r.total_length);
    ::xbase::le::store_u32(p + 12, r.table_name_offset);
    ::xbase::le::store_u16(p + 16, r.table_name_length);
    ::xbase::le::store_u16(p + 18, r.reserved0);
    ::xbase::le::store_u32(p + 20, r.field_entry_offset);
    ::xbase::le::store_u32(p + 24, r.field_count);
    ::xbase::le::store_u32(p + 28, r.string_pool_offset);
    ::xbase::le::store_u32(p + 32, r.string_pool_length);
    ::xbase::le::store_u32(p + 36, r.checksum);
    ::xbase::le::store_u32(p + 40, r.reserved1);
}

inline bool read(std::istream& in, ::xbase::X64MetaHeader& r)
{
    unsigned char b[44];
    if (!in.read(reinterpret_cast<char*>(b), 44)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::X64MetaHeader& r)
{
    unsigned char b[44];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 44));
}

// ---- X64FieldNameEntry (12 bytes): One field's long name (block version 1).
inline constexpr std::size_t kX64FieldNameEntrySize = 12;
static_assert(sizeof(::xbase::X64FieldNameEntry) == 12, "X64FieldNameEntry: carrier size differs from the spec");
static_assert(offsetof(::xbase::X64FieldNameEntry, field_index) == 0, "X64FieldNameEntry.field_index: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64FieldNameEntry, name_offset) == 4, "X64FieldNameEntry.name_offset: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64FieldNameEntry, name_length) == 8, "X64FieldNameEntry.name_length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64FieldNameEntry, flags) == 10, "X64FieldNameEntry.flags: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::X64FieldNameEntry& r) noexcept
{
    r.field_index = static_cast<decltype(r.field_index)>(::xbase::le::load_u32(p + 0));
    r.name_offset = static_cast<decltype(r.name_offset)>(::xbase::le::load_u32(p + 4));
    r.name_length = static_cast<decltype(r.name_length)>(::xbase::le::load_u16(p + 8));
    r.flags = static_cast<decltype(r.flags)>(::xbase::le::load_u16(p + 10));
}

inline void encode(const ::xbase::X64FieldNameEntry& r, unsigned char* p) noexcept
{
    ::xbase::le::store_u32(p + 0, r.field_index);
    ::xbase::le::store_u32(p + 4, r.name_offset);
    ::xbase::le::store_u16(p + 8, r.name_length);
    ::xbase::le::store_u16(p + 10, r.flags);
}

inline bool read(std::istream& in, ::xbase::X64FieldNameEntry& r)
{
    unsigned char b[12];
    if (!in.read(reinterpret_cast<char*>(b), 12)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::X64FieldNameEntry& r)
{
    unsigned char b[12];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 12));
}

// ---- X64FieldMetaEntry (16 bytes): One field's long name and true length (later block versions).
inline constexpr std::size_t kX64FieldMetaEntrySize = 16;
static_assert(sizeof(::xbase::X64FieldMetaEntry) == 16, "X64FieldMetaEntry: carrier size differs from the spec");
static_assert(offsetof(::xbase::X64FieldMetaEntry, field_index) == 0, "X64FieldMetaEntry.field_index: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64FieldMetaEntry, name_offset) == 4, "X64FieldMetaEntry.name_offset: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64FieldMetaEntry, name_length) == 8, "X64FieldMetaEntry.name_length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64FieldMetaEntry, flags) == 10, "X64FieldMetaEntry.flags: carrier offset differs from the spec");
static_assert(offsetof(::xbase::X64FieldMetaEntry, field_length) == 12, "X64FieldMetaEntry.field_length: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::X64FieldMetaEntry& r) noexcept
{
    r.field_index = static_cast<decltype(r.field_index)>(::xbase::le::load_u32(p + 0));
    r.name_offset = static_cast<decltype(r.name_offset)>(::xbase::le::load_u32(p + 4));
    r.name_length = static_cast<decltype(r.name_length)>(::xbase::le::load_u16(p + 8));
    r.flags = static_cast<decltype(r.flags)>(::xbase::le::load_u16(p + 10));
    r.field_length = static_cast<decltype(r.field_length)>(::xbase::le::load_u32(p + 12));
}

inline void encode(const ::xbase::X64FieldMetaEntry& r, unsigned char* p) noexcept
{
    ::xbase::le::store_u32(p + 0, r.field_index);
    ::xbase::le::store_u32(p + 4, r.name_offset);
    ::xbase::le::store_u16(p + 8, r.name_length);
    ::xbase::le::store_u16(p + 10, r.flags);
    ::xbase::le::store_u32(p + 12, r.field_length);
}

inline bool read(std::istream& in, ::xbase::X64FieldMetaEntry& r)
{
    unsigned char b[16];
    if (!in.read(reinterpret_cast<char*>(b), 16)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::X64FieldMetaEntry& r)
{
    unsigned char b[16];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 16));
}

} // namespace xbase::disk
