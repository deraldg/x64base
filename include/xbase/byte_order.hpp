// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: on-disk byte order primitives
// project: project.x64base.mainframe
// lane: byte_order_boundary
// owner: member.derald
// status: supported

#pragma once
// Explicit little-endian load/store for on-disk integers (AIF-186, ruling M-b:
// every on-disk integer is little-endian, on every host).
//
// These are written with shifts on unsigned bytes, NOT memcpy of a host integer,
// so they are correct on a big-endian host (s390x) by construction and need no
// #if. A compiler turns each into one load or store on a little-endian host.
//
// Do not call these from format code by hand when a generated codec exists:
// the codecs in include/xbase/formats/*.gen.hpp are generated from the format
// specs in src/formats/spec/ and are the authority (ruling M-a2, item 1). These
// primitives are what the generated code is made of.

#include <cstdint>

namespace xbase::le {

inline std::uint16_t load_u16(const unsigned char* p) noexcept
{
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

inline std::uint32_t load_u32(const unsigned char* p) noexcept
{
    return static_cast<std::uint32_t>(p[0])
         | (static_cast<std::uint32_t>(p[1]) << 8)
         | (static_cast<std::uint32_t>(p[2]) << 16)
         | (static_cast<std::uint32_t>(p[3]) << 24);
}

inline std::uint64_t load_u64(const unsigned char* p) noexcept
{
    return static_cast<std::uint64_t>(load_u32(p))
         | (static_cast<std::uint64_t>(load_u32(p + 4)) << 32);
}

inline void store_u16(unsigned char* p, std::uint16_t v) noexcept
{
    p[0] = static_cast<unsigned char>(v);
    p[1] = static_cast<unsigned char>(v >> 8);
}

inline void store_u32(unsigned char* p, std::uint32_t v) noexcept
{
    p[0] = static_cast<unsigned char>(v);
    p[1] = static_cast<unsigned char>(v >> 8);
    p[2] = static_cast<unsigned char>(v >> 16);
    p[3] = static_cast<unsigned char>(v >> 24);
}

inline void store_u64(unsigned char* p, std::uint64_t v) noexcept
{
    store_u32(p, static_cast<std::uint32_t>(v));
    store_u32(p + 4, static_cast<std::uint32_t>(v >> 32));
}

// Signed forms go through the unsigned ones: two's complement is guaranteed
// from C++20, so the bit pattern round-trips exactly.
inline std::int16_t load_i16(const unsigned char* p) noexcept { return static_cast<std::int16_t>(load_u16(p)); }
inline std::int32_t load_i32(const unsigned char* p) noexcept { return static_cast<std::int32_t>(load_u32(p)); }
inline std::int64_t load_i64(const unsigned char* p) noexcept { return static_cast<std::int64_t>(load_u64(p)); }
inline void store_i16(unsigned char* p, std::int16_t v) noexcept { store_u16(p, static_cast<std::uint16_t>(v)); }
inline void store_i32(unsigned char* p, std::int32_t v) noexcept { store_u32(p, static_cast<std::uint32_t>(v)); }
inline void store_i64(unsigned char* p, std::int64_t v) noexcept { store_u64(p, static_cast<std::uint64_t>(v)); }

} // namespace xbase::le
