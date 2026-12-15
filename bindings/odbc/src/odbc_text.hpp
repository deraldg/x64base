// @dottalk.file v1
// subsystem: bindings
// layer: header
// owns: the ODBC driver's one internal text type and every crossing of the API boundary
// project: project.x64base.odbc
// lane: AIF-203
// owner: member.derald
// status: experimental
//
// AIF-203 L2 (ruling LX-c). Inside the driver, text is UTF-16 in std::u16string.
// That is what the Windows Driver Manager and unixODBC pass (SQLWCHAR is two
// bytes on both); iODBC passes four-byte SQLWCHAR (UCS-4), and every function
// here that takes or gives SQLWCHAR units is a template on the unit type so the
// same source serves it (phase L6). Before L2 the driver kept std::wstring,
// whose unit is two bytes on Windows and four on Linux, and copied it out by
// SQLWCHAR count: it compiled on Linux and returned garbage.
//
// No Windows API, no iconv, no locale: the codec is here and unit-tested
// (bindings/odbc/tests/odbc_text_test.cpp). Behavior is the driver's
// behavior before L2, unit for unit, on Windows.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace x64text {

using wch = char16_t;
using wtext = std::u16string;

// Code units in a NUL-terminated SQLWCHAR string, stopping at `max` (the
// driver's wcsnlen_s / wcslen).
template<class W>
std::size_t sql_len(const W* p, std::size_t max = static_cast<std::size_t>(-1)) {
    std::size_t n = 0;
    while (n < max && p[n] != 0) ++n;
    return n;
}

inline void append_utf16(wtext& out, std::uint32_t cp) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x10000) { out.push_back(static_cast<wch>(cp)); return; }
    cp -= 0x10000;
    out.push_back(static_cast<wch>(0xD800 + (cp >> 10)));
    out.push_back(static_cast<wch>(0xDC00 + (cp & 0x3FF)));
}

// `n` SQLWCHAR units from the application, as driver text. Two-byte units are
// copied unit for unit (unpaired surrogates kept, as before L2); four-byte
// units are code points (iODBC) and become UTF-16.
template<class W>
wtext from_sql(const W* p, std::size_t n) {
    static_assert(sizeof(W) == 2 || sizeof(W) == 4, "SQLWCHAR must be 2 or 4 bytes");
    wtext out;
    if constexpr (sizeof(W) == 2) {
        out.resize(n);
        for (std::size_t i = 0; i < n; ++i) out[i] = static_cast<wch>(p[i]);
    } else {
        out.reserve(n);
        for (std::size_t i = 0; i < n; ++i) append_utf16(out, static_cast<std::uint32_t>(p[i]));
    }
    return out;
}

// Driver text as SQLWCHAR units for the application (the inverse of from_sql).
template<class W>
std::basic_string<W> to_sql(const wtext& s) {
    static_assert(sizeof(W) == 2 || sizeof(W) == 4, "SQLWCHAR must be 2 or 4 bytes");
    std::basic_string<W> out;
    if constexpr (sizeof(W) == 2) {
        out.resize(s.size());
        for (std::size_t i = 0; i < s.size(); ++i) out[i] = static_cast<W>(s[i]);
    } else {
        out.reserve(s.size());
        for (std::size_t i = 0; i < s.size(); ++i) {
            std::uint32_t cp = s[i];
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (s[i + 1] - 0xDC00);
                ++i;
            } else if (cp >= 0xD800 && cp <= 0xDFFF) {
                cp = 0xFFFD;
            }
            out.push_back(static_cast<W>(cp));
        }
    }
    return out;
}

// Strict UTF-8 -> UTF-16, the rules of MultiByteToWideChar(CP_UTF8,
// MB_ERR_INVALID_CHARS) that the driver used before L2: an overlong form, an
// encoded surrogate, a value above U+10FFFF, a stray or missing continuation
// byte all fail the whole conversion. False leaves `out` unspecified.
inline bool utf8_to_utf16(std::string_view in, wtext& out) {
    out.clear();
    out.reserve(in.size());
    std::size_t i = 0;
    while (i < in.size()) {
        const auto b0 = static_cast<unsigned char>(in[i]);
        if (b0 < 0x80) { out.push_back(static_cast<wch>(b0)); ++i; continue; }
        int extra; std::uint32_t cp; std::uint32_t min;
        if (b0 >= 0xC2 && b0 <= 0xDF) { extra = 1; cp = b0 & 0x1F; min = 0x80; }
        else if (b0 >= 0xE0 && b0 <= 0xEF) { extra = 2; cp = b0 & 0x0F; min = 0x800; }
        else if (b0 >= 0xF0 && b0 <= 0xF4) { extra = 3; cp = b0 & 0x07; min = 0x10000; }
        else return false;
        if (i + static_cast<std::size_t>(extra) >= in.size()) return false;
        for (int k = 1; k <= extra; ++k) {
            const auto b = static_cast<unsigned char>(in[i + static_cast<std::size_t>(k)]);
            if ((b & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (b & 0x3F);
        }
        if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
        append_utf16(out, cp);
        i += static_cast<std::size_t>(extra) + 1;
    }
    return true;
}

// Engine bytes as driver text, one byte to one unit, exactly as the driver's
// std::wstring(s.begin(), s.end()) did on Windows before L2: `char` is signed
// on x86 and x64, so a byte 0x80-0xFF becomes U+FF80-U+FFFF. Kept for parity
// (ruling LX-m); the question of the right code page belongs to AIF-177.
inline wtext widen_bytes(std::string_view s) {
    wtext out(s.size(), u'\0');
    for (std::size_t i = 0; i < s.size(); ++i) out[i] = static_cast<wch>(s[i]);
    return out;
}

// Driver text as bytes, one unit to one byte (the inverse construction the
// driver used for ASCII names: std::string(w.begin(), w.end())).
inline std::string narrow_units(const wtext& s) {
    std::string out(s.size(), '\0');
    for (std::size_t i = 0; i < s.size(); ++i) out[i] = static_cast<char>(s[i]);
    return out;
}

// Upper case for ASCII letters only, which is what towupper does in the "C"
// locale the driver never changes.
inline wch upper_ascii(wch c) { return (c >= u'a' && c <= u'z') ? static_cast<wch>(c - (u'a' - u'A')) : c; }
inline void upper_ascii_in_place(wtext& s) { for (auto& c : s) c = upper_ascii(c); }

// iswspace: the Unicode White_Space characters in the BMP.
inline bool is_space(wch c) {
    switch (c) {
    case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x20: case 0x85: case 0xA0:
    case 0x1680: case 0x2028: case 0x2029: case 0x202F: case 0x205F: case 0x3000:
        return true;
    default:
        return c >= 0x2000 && c <= 0x200A;
    }
}

// Decimal text of an integer (std::to_wstring).
template<class I>
wtext number(I value) {
    static_assert(std::is_integral_v<I>, "integers only");
    const auto s = std::to_string(value);
    return wtext(s.begin(), s.end());
}

// Length of a NUL-terminated driver literal (std::wcslen).
inline std::size_t length(const wch* p) { return sql_len(p); }

} // namespace x64text
