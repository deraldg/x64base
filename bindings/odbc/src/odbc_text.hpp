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
// behavior before L2, unit for unit, on Windows -- except narrow engine text,
// which 0.3.6 decodes as the ANSI code page (MW1, LX-m; see cp1252_unit).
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

// The driver's behavior up to 0.3.5, kept only so the unit test can show
// the old defect: std::wstring(s.begin(), s.end()) SIGN-EXTENDS a signed
// `char`, so a byte 0x80-0xFF became U+FF80-U+FFFF (0xE9 e-acute arrived as
// U+FFE9). The driver no longer calls it: engine text crosses through
// x64odbc_platform::ansi_to_utf16 (0.3.6, LX-m fixed).
inline wtext widen_bytes(std::string_view s) {
    wtext out(s.size(), u'\0');
    for (std::size_t i = 0; i < s.size(); ++i) out[i] = static_cast<wch>(s[i]);
    return out;
}

// Windows-1252 bytes as UTF-16 (AIF-177 MW1 / AIF-203 LX-m, fixed 2026-12-15
// PT, ODBC 0.3.6). MW1 rules narrow engine text is the ANSI code page both
// ways; on Windows the driver asks the process code page (odbc_platform.hpp,
// ansi_to_utf16), and this table is what it uses where there is no ANSI code
// page (Linux) and the fallback if the Windows call fails. Bytes 0x00-0x7F and
// 0xA0-0xFF are the same numbers in Unicode; 0x80-0x9F carry the 1252
// punctuation (euro, curly quotes, dashes ...). The five bytes 1252 leaves
// undefined (0x81 0x8D 0x8F 0x90 0x9D) map to U+0081 etc., which is what
// MultiByteToWideChar(1252) returns for them (checked in odbc_text_test).
inline wch cp1252_unit(unsigned char b) {
    static constexpr char16_t k80[32] = {
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
        0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};
    return (b >= 0x80 && b <= 0x9F) ? static_cast<wch>(k80[b - 0x80]) : static_cast<wch>(b);
}

inline wtext cp1252_to_utf16(std::string_view s) {
    wtext out(s.size(), u'\0');
    for (std::size_t i = 0; i < s.size(); ++i) out[i] = cp1252_unit(static_cast<unsigned char>(s[i]));
    return out;
}

// ODBC 0.3.8 (AIF-177 MW1, AIF-203): the inverse, for SQL_C_WCHAR parameters
// written into C fields. Every unit cp1252_unit produces maps back to its
// byte, so cp1252_to_utf16 then utf16_to_cp1252 is the identity on all 256
// bytes (odbc_text_test). A character Windows-1252 cannot hold -- and any
// surrogate -- returns false: the value is refused, never stored as '?'.
inline bool utf16_to_cp1252(const wtext& in, std::string& out) {
    out.clear();
    out.reserve(in.size());
    for (const wch c : in) {
        if (c < 0x80 || (c >= 0xA0 && c <= 0xFF)) { out.push_back(static_cast<char>(c)); continue; }
        bool found = false;
        for (unsigned b = 0x80; b <= 0x9F; ++b) {
            if (cp1252_unit(static_cast<unsigned char>(b)) == c) { out.push_back(static_cast<char>(b)); found = true; break; }
        }
        if (!found) return false;
    }
    return true;
}

// Strict UTF-16 -> UTF-8, for SQL_C_WCHAR parameters written into memo
// fields (memo text is UTF-8, MW1). An unpaired surrogate fails the whole
// conversion (22018), the mirror of utf8_to_utf16 refusing an encoded one.
inline bool utf16_to_utf8(const wtext& in, std::string& out) {
    out.clear();
    out.reserve(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        std::uint32_t cp = in[i];
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 >= in.size() || in[i + 1] < 0xDC00 || in[i + 1] > 0xDFFF) return false;
            cp = 0x10000 + ((cp - 0xD800) << 10) + (in[i + 1] - 0xDC00);
            ++i;
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            return false;
        }
        if (cp < 0x80) out.push_back(static_cast<char>(cp));
        else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    }
    return true;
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
