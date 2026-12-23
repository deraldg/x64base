// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: format codec 'dbf_header' (generated from src/formats/spec/dbf_header.json)
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// GENERATED FILE -- DO NOT EDIT.
// Source: src/formats/spec/dbf_header.json (spec 'dbf_header', version 1)
// Generator: tools/formats/gen_format_codecs.py; drift is a CTest failure.
//
// DBF table header and field descriptor (all flavors)
// AIF-186 M-b: every on-disk integer is little-endian, on every host.
//
// Include xbase_vfp.hpp, not this file: it is
// included from there, after the carrier structs are declared.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <istream>
#include <ostream>

#include "xbase/byte_order.hpp"

namespace xbase::disk {

// ---- HeaderRec (32 bytes): Classic view of the 32-byte base header.
inline constexpr std::size_t kHeaderRecSize = 32;
static_assert(sizeof(::xbase::HeaderRec) == 32, "HeaderRec: carrier size differs from the spec");
static_assert(offsetof(::xbase::HeaderRec, version) == 0, "HeaderRec.version: carrier offset differs from the spec");
static_assert(offsetof(::xbase::HeaderRec, last_updated) == 1, "HeaderRec.last_updated: carrier offset differs from the spec");
static_assert(offsetof(::xbase::HeaderRec, num_of_recs) == 4, "HeaderRec.num_of_recs: carrier offset differs from the spec");
static_assert(offsetof(::xbase::HeaderRec, data_start) == 8, "HeaderRec.data_start: carrier offset differs from the spec");
static_assert(offsetof(::xbase::HeaderRec, cpr) == 10, "HeaderRec.cpr: carrier offset differs from the spec");
static_assert(offsetof(::xbase::HeaderRec, reserved) == 12, "HeaderRec.reserved: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::HeaderRec& r) noexcept
{
    r.version = static_cast<decltype(r.version)>(p[0]);
    std::memcpy(r.last_updated, p + 1, 3);
    r.num_of_recs = static_cast<decltype(r.num_of_recs)>(::xbase::le::load_i32(p + 4));
    r.data_start = static_cast<decltype(r.data_start)>(::xbase::le::load_i16(p + 8));
    r.cpr = static_cast<decltype(r.cpr)>(::xbase::le::load_i16(p + 10));
    std::memcpy(r.reserved, p + 12, 20);
}

inline void encode(const ::xbase::HeaderRec& r, unsigned char* p) noexcept
{
    p[0] = static_cast<unsigned char>(r.version);
    std::memcpy(p + 1, r.last_updated, 3);
    ::xbase::le::store_i32(p + 4, r.num_of_recs);
    ::xbase::le::store_i16(p + 8, r.data_start);
    ::xbase::le::store_i16(p + 10, r.cpr);
    std::memcpy(p + 12, r.reserved, 20);
}

inline bool read(std::istream& in, ::xbase::HeaderRec& r)
{
    unsigned char b[32];
    if (!in.read(reinterpret_cast<char*>(b), 32)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::HeaderRec& r)
{
    unsigned char b[32];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 32));
}

// ---- VfpHeader (32 bytes): VFP view of the 32-byte base header. x64 writes this view.
inline constexpr std::size_t kVfpHeaderSize = 32;
static_assert(sizeof(::xbase::VfpHeader) == 32, "VfpHeader: carrier size differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, version) == 0, "VfpHeader.version: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, yy) == 1, "VfpHeader.yy: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, mm) == 2, "VfpHeader.mm: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, dd) == 3, "VfpHeader.dd: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, num_recs) == 4, "VfpHeader.num_recs: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, header_size) == 8, "VfpHeader.header_size: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, record_size) == 10, "VfpHeader.record_size: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, reserved1) == 12, "VfpHeader.reserved1: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, in_transaction) == 14, "VfpHeader.in_transaction: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, encrypted) == 15, "VfpHeader.encrypted: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, reserved2) == 16, "VfpHeader.reserved2: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, table_flags) == 28, "VfpHeader.table_flags: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, codepage) == 29, "VfpHeader.codepage: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpHeader, reserved3) == 30, "VfpHeader.reserved3: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::VfpHeader& r) noexcept
{
    r.version = static_cast<decltype(r.version)>(p[0]);
    r.yy = static_cast<decltype(r.yy)>(p[1]);
    r.mm = static_cast<decltype(r.mm)>(p[2]);
    r.dd = static_cast<decltype(r.dd)>(p[3]);
    r.num_recs = static_cast<decltype(r.num_recs)>(::xbase::le::load_u32(p + 4));
    r.header_size = static_cast<decltype(r.header_size)>(::xbase::le::load_u16(p + 8));
    r.record_size = static_cast<decltype(r.record_size)>(::xbase::le::load_u16(p + 10));
    std::memcpy(r.reserved1, p + 12, 2);
    r.in_transaction = static_cast<decltype(r.in_transaction)>(p[14]);
    r.encrypted = static_cast<decltype(r.encrypted)>(p[15]);
    std::memcpy(r.reserved2, p + 16, 12);
    r.table_flags = static_cast<decltype(r.table_flags)>(p[28]);
    r.codepage = static_cast<decltype(r.codepage)>(p[29]);
    r.reserved3 = static_cast<decltype(r.reserved3)>(::xbase::le::load_u16(p + 30));
}

inline void encode(const ::xbase::VfpHeader& r, unsigned char* p) noexcept
{
    p[0] = static_cast<unsigned char>(r.version);
    p[1] = static_cast<unsigned char>(r.yy);
    p[2] = static_cast<unsigned char>(r.mm);
    p[3] = static_cast<unsigned char>(r.dd);
    ::xbase::le::store_u32(p + 4, r.num_recs);
    ::xbase::le::store_u16(p + 8, r.header_size);
    ::xbase::le::store_u16(p + 10, r.record_size);
    std::memcpy(p + 12, r.reserved1, 2);
    p[14] = static_cast<unsigned char>(r.in_transaction);
    p[15] = static_cast<unsigned char>(r.encrypted);
    std::memcpy(p + 16, r.reserved2, 12);
    p[28] = static_cast<unsigned char>(r.table_flags);
    p[29] = static_cast<unsigned char>(r.codepage);
    ::xbase::le::store_u16(p + 30, r.reserved3);
}

inline bool read(std::istream& in, ::xbase::VfpHeader& r)
{
    unsigned char b[32];
    if (!in.read(reinterpret_cast<char*>(b), 32)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::VfpHeader& r)
{
    unsigned char b[32];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 32));
}

// ---- FieldRec (32 bytes): Classic view of a 32-byte field descriptor.
inline constexpr std::size_t kFieldRecSize = 32;
static_assert(sizeof(::xbase::FieldRec) == 32, "FieldRec: carrier size differs from the spec");
static_assert(offsetof(::xbase::FieldRec, field_name) == 0, "FieldRec.field_name: carrier offset differs from the spec");
static_assert(offsetof(::xbase::FieldRec, field_type) == 11, "FieldRec.field_type: carrier offset differs from the spec");
static_assert(offsetof(::xbase::FieldRec, field_data_address) == 12, "FieldRec.field_data_address: carrier offset differs from the spec");
static_assert(offsetof(::xbase::FieldRec, field_length) == 16, "FieldRec.field_length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::FieldRec, decimal_places) == 17, "FieldRec.decimal_places: carrier offset differs from the spec");
static_assert(offsetof(::xbase::FieldRec, reserved) == 18, "FieldRec.reserved: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::FieldRec& r) noexcept
{
    std::memcpy(r.field_name, p + 0, 11);
    r.field_type = static_cast<decltype(r.field_type)>(static_cast<char>(p[11]));
    r.field_data_address = static_cast<decltype(r.field_data_address)>(::xbase::le::load_u32(p + 12));
    r.field_length = static_cast<decltype(r.field_length)>(p[16]);
    r.decimal_places = static_cast<decltype(r.decimal_places)>(p[17]);
    std::memcpy(r.reserved, p + 18, 14);
}

inline void encode(const ::xbase::FieldRec& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.field_name, 11);
    p[11] = static_cast<unsigned char>(r.field_type);
    ::xbase::le::store_u32(p + 12, r.field_data_address);
    p[16] = static_cast<unsigned char>(r.field_length);
    p[17] = static_cast<unsigned char>(r.decimal_places);
    std::memcpy(p + 18, r.reserved, 14);
}

inline bool read(std::istream& in, ::xbase::FieldRec& r)
{
    unsigned char b[32];
    if (!in.read(reinterpret_cast<char*>(b), 32)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::FieldRec& r)
{
    unsigned char b[32];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 32));
}

// ---- VfpField (32 bytes): VFP view of a 32-byte field descriptor. x64 writes this view.
inline constexpr std::size_t kVfpFieldSize = 32;
static_assert(sizeof(::xbase::VfpField) == 32, "VfpField: carrier size differs from the spec");
static_assert(offsetof(::xbase::VfpField, name) == 0, "VfpField.name: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpField, type) == 11, "VfpField.type: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpField, displacement) == 12, "VfpField.displacement: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpField, length) == 16, "VfpField.length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpField, decimals) == 17, "VfpField.decimals: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpField, flags) == 18, "VfpField.flags: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpField, autoinc_next) == 19, "VfpField.autoinc_next: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpField, autoinc_step) == 23, "VfpField.autoinc_step: carrier offset differs from the spec");
static_assert(offsetof(::xbase::VfpField, reserved) == 24, "VfpField.reserved: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::VfpField& r) noexcept
{
    std::memcpy(r.name, p + 0, 11);
    r.type = static_cast<decltype(r.type)>(static_cast<char>(p[11]));
    r.displacement = static_cast<decltype(r.displacement)>(::xbase::le::load_u32(p + 12));
    r.length = static_cast<decltype(r.length)>(p[16]);
    r.decimals = static_cast<decltype(r.decimals)>(p[17]);
    r.flags = static_cast<decltype(r.flags)>(p[18]);
    r.autoinc_next = static_cast<decltype(r.autoinc_next)>(::xbase::le::load_u32(p + 19));
    r.autoinc_step = static_cast<decltype(r.autoinc_step)>(p[23]);
    std::memcpy(r.reserved, p + 24, 8);
}

inline void encode(const ::xbase::VfpField& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.name, 11);
    p[11] = static_cast<unsigned char>(r.type);
    ::xbase::le::store_u32(p + 12, r.displacement);
    p[16] = static_cast<unsigned char>(r.length);
    p[17] = static_cast<unsigned char>(r.decimals);
    p[18] = static_cast<unsigned char>(r.flags);
    ::xbase::le::store_u32(p + 19, r.autoinc_next);
    p[23] = static_cast<unsigned char>(r.autoinc_step);
    std::memcpy(p + 24, r.reserved, 8);
}

inline bool read(std::istream& in, ::xbase::VfpField& r)
{
    unsigned char b[32];
    if (!in.read(reinterpret_cast<char*>(b), 32)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::VfpField& r)
{
    unsigned char b[32];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 32));
}

// ---- Dbase2Header (8 bytes): dBASE II header, up to the first field descriptor. Read only.
inline constexpr std::size_t kDbase2HeaderSize = 8;
static_assert(sizeof(::xbase::Dbase2Header) == 8, "Dbase2Header: carrier size differs from the spec");
static_assert(offsetof(::xbase::Dbase2Header, version) == 0, "Dbase2Header.version: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Header, num_recs) == 1, "Dbase2Header.num_recs: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Header, mm) == 3, "Dbase2Header.mm: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Header, dd) == 4, "Dbase2Header.dd: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Header, yy) == 5, "Dbase2Header.yy: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Header, record_size) == 6, "Dbase2Header.record_size: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::Dbase2Header& r) noexcept
{
    r.version = static_cast<decltype(r.version)>(p[0]);
    r.num_recs = static_cast<decltype(r.num_recs)>(::xbase::le::load_u16(p + 1));
    r.mm = static_cast<decltype(r.mm)>(p[3]);
    r.dd = static_cast<decltype(r.dd)>(p[4]);
    r.yy = static_cast<decltype(r.yy)>(p[5]);
    r.record_size = static_cast<decltype(r.record_size)>(::xbase::le::load_u16(p + 6));
}

inline void encode(const ::xbase::Dbase2Header& r, unsigned char* p) noexcept
{
    p[0] = static_cast<unsigned char>(r.version);
    ::xbase::le::store_u16(p + 1, r.num_recs);
    p[3] = static_cast<unsigned char>(r.mm);
    p[4] = static_cast<unsigned char>(r.dd);
    p[5] = static_cast<unsigned char>(r.yy);
    ::xbase::le::store_u16(p + 6, r.record_size);
}

inline bool read(std::istream& in, ::xbase::Dbase2Header& r)
{
    unsigned char b[8];
    if (!in.read(reinterpret_cast<char*>(b), 8)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::Dbase2Header& r)
{
    unsigned char b[8];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 8));
}

// ---- Dbase2Field (16 bytes): dBASE II field descriptor. The list ends with 0x0D, or after 32 fields. Read only.
inline constexpr std::size_t kDbase2FieldSize = 16;
static_assert(sizeof(::xbase::Dbase2Field) == 16, "Dbase2Field: carrier size differs from the spec");
static_assert(offsetof(::xbase::Dbase2Field, name) == 0, "Dbase2Field.name: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Field, type) == 11, "Dbase2Field.type: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Field, length) == 12, "Dbase2Field.length: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Field, data_address) == 13, "Dbase2Field.data_address: carrier offset differs from the spec");
static_assert(offsetof(::xbase::Dbase2Field, decimals) == 15, "Dbase2Field.decimals: carrier offset differs from the spec");

inline void decode(const unsigned char* p, ::xbase::Dbase2Field& r) noexcept
{
    std::memcpy(r.name, p + 0, 11);
    r.type = static_cast<decltype(r.type)>(static_cast<char>(p[11]));
    r.length = static_cast<decltype(r.length)>(p[12]);
    r.data_address = static_cast<decltype(r.data_address)>(::xbase::le::load_u16(p + 13));
    r.decimals = static_cast<decltype(r.decimals)>(p[15]);
}

inline void encode(const ::xbase::Dbase2Field& r, unsigned char* p) noexcept
{
    std::memcpy(p + 0, r.name, 11);
    p[11] = static_cast<unsigned char>(r.type);
    p[12] = static_cast<unsigned char>(r.length);
    ::xbase::le::store_u16(p + 13, r.data_address);
    p[15] = static_cast<unsigned char>(r.decimals);
}

inline bool read(std::istream& in, ::xbase::Dbase2Field& r)
{
    unsigned char b[16];
    if (!in.read(reinterpret_cast<char*>(b), 16)) return false;
    decode(b, r);
    return true;
}

inline bool write(std::ostream& out, const ::xbase::Dbase2Field& r)
{
    unsigned char b[16];
    encode(r, b);
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(b), 16));
}

} // namespace xbase::disk
