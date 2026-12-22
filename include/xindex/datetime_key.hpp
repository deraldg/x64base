// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns: the index key of a T (datetime) field
// project: project.x64base.runtime
// lane: AIF-211
// owner: member.derald
// status: supported
#pragma once

// THE KEY OF A DATETIME (T) FIELD (DQ-0250 step 2, owner card "Approve all"
// 2026-12-22 PT, ruling MS-e).
//
// A T field is 8 bytes on disk but its text is 14 characters
// (YYYYMMDDHHMMSS). The CDX and INX key builders cut a key to the FIELD
// LENGTH, so a T tag held only the date: rows of one day came back in record
// order and SEEK for an exact time said Not found.
//
// The key is 8 bytes, the same length as before, whose byte order is time
// order:
//
//   bytes 0-3   Julian day number, big-endian
//   bytes 4-7   milliseconds of the day, big-endian
//
// A blank or unreadable value is 8 zero bytes, below every value (every real
// day number is above zero), the rule every backend follows: NULL, blank,
// values. The class byte of a nullable field (null_key.hpp) goes in front.
//
// Text accepted: YYYYMMDD (midnight) or YYYYMMDDHHMMSS, then an optional
// fraction .f, .ff, .fff or finer. A fraction finer than a millisecond is no
// stored value, so it is reported as inexact and the key is the NEXT
// millisecond: the right place for a lower bound, equal to nothing.

#include <cstddef>
#include <cstdint>
#include <string>

namespace xindex::dtkey {

inline constexpr std::size_t kKeyLen = 8;

inline bool is_datetime_type(char t) noexcept { return t == 'T' || t == 't'; }

namespace detail {

inline std::int32_t julian_day(int y, int m, int d) noexcept
{
    const int a = (14 - m) / 12;
    const int yy = y + 4800 - a;
    const int mm = m + 12 * a - 3;
    return d + (153 * mm + 2) / 5 + 365 * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
}

inline void civil_from_julian_day(std::int32_t jdn, int& y, int& m, int& d) noexcept
{
    const std::int64_t a = static_cast<std::int64_t>(jdn) + 32044;
    const std::int64_t b = (4 * a + 3) / 146097;
    const std::int64_t c = a - (146097 * b) / 4;
    const std::int64_t e = (4 * c + 3) / 1461;
    const std::int64_t f = c - (1461 * e) / 4;
    const std::int64_t g = (5 * f + 2) / 153;
    d = static_cast<int>(f - (153 * g + 2) / 5 + 1);
    m = static_cast<int>(g + 3 - 12 * (g / 10));
    y = static_cast<int>(100 * b + e - 4800 + g / 10);
}

inline void put_be32(std::string& out, std::uint32_t v)
{
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<char>(static_cast<unsigned char>(v >> shift)));
}

inline std::uint32_t get_be32(const std::string& s, std::size_t at) noexcept
{
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i)
        v = (v << 8) | static_cast<unsigned char>(s[at + i]);
    return v;
}

} // namespace detail

// Reads datetime text. False when it is blank or not a datetime.
inline bool parse(const std::string& raw, std::int32_t& jdn, std::uint32_t& ms, bool& inexact)
{
    std::size_t b = 0, e = raw.size();
    const auto space = [](char c) { return c == ' ' || c == '\0' || (c >= 9 && c <= 13); };
    while (b < e && space(raw[b])) ++b;
    while (e > b && space(raw[e - 1])) --e;

    std::size_t digits = 0;
    while (b + digits < e && raw[b + digits] >= '0' && raw[b + digits] <= '9') ++digits;
    if (digits != 8 && digits != 14) return false;

    const auto num = [&](std::size_t off, std::size_t n) {
        int v = 0;
        for (std::size_t i = 0; i < n; ++i) v = v * 10 + (raw[b + off + i] - '0');
        return v;
    };
    const int y = num(0, 4), m = num(4, 2), d = num(6, 2);
    static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12 || d < 1) return false;
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if (d > kDays[m - 1] + (m == 2 && leap ? 1 : 0)) return false;

    int hh = 0, mi = 0, ss = 0;
    if (digits == 14) {
        hh = num(8, 2); mi = num(10, 2); ss = num(12, 2);
        if (hh > 23 || mi > 59 || ss > 59) return false;
    }

    std::uint32_t frac = 0;
    inexact = false;
    std::size_t p = b + digits;
    if (p < e) {
        if (digits != 14 || raw[p] != '.' || p + 1 == e) return false;
        std::size_t place = 0;
        for (++p; p < e; ++p, ++place) {
            const char c = raw[p];
            if (c < '0' || c > '9') return false;
            if (place < 3) frac = frac * 10 + static_cast<std::uint32_t>(c - '0');
            else if (c != '0') inexact = true;
        }
        for (; place < 3; ++place) frac *= 10;
    }

    jdn = detail::julian_day(y, m, d);
    ms = static_cast<std::uint32_t>((hh * 60 + mi) * 60 + ss) * 1000u + frac;
    return true;
}

// The 8-byte key. `inexact` (optional) says the text lies between two
// milliseconds, so the key is a lower bound that equals no stored value.
inline std::string key(const std::string& raw, bool* inexact = nullptr)
{
    std::int32_t jdn = 0;
    std::uint32_t ms = 0;
    bool between = false;
    if (inexact) *inexact = false;
    if (!parse(raw, jdn, ms, between)) return std::string(kKeyLen, '\0');
    if (between) ++ms;
    if (inexact) *inexact = between;
    std::string out;
    out.reserve(kKeyLen);
    detail::put_be32(out, static_cast<std::uint32_t>(jdn));
    detail::put_be32(out, ms);
    return out;
}

// A key read back as text: YYYYMMDDHHMMSS, plus .mmm when the milliseconds are
// not zero; "" for a blank. False for bytes that are not a datetime key.
inline bool key_text(const std::string& k, std::string& out)
{
    out.clear();
    if (k.size() < kKeyLen) return false;
    const std::uint32_t jdn = detail::get_be32(k, 0);
    const std::uint32_t ms = detail::get_be32(k, 4);
    if (jdn == 0 && ms == 0) return true;
    if (jdn < 1721060u || jdn > 5373484u || ms > 86400000u) return false;   // years 0000-9999
    int y = 0, m = 0, d = 0;
    detail::civil_from_julian_day(static_cast<std::int32_t>(jdn), y, m, d);
    const auto put = [&out](std::uint32_t v, int width) {
        const std::string t = std::to_string(v);
        out.append(static_cast<std::size_t>(width) > t.size() ? static_cast<std::size_t>(width) - t.size() : 0u, '0');
        out += t;
    };
    const std::uint32_t sec = ms / 1000u;
    put(static_cast<std::uint32_t>(y), 4);
    put(static_cast<std::uint32_t>(m), 2);
    put(static_cast<std::uint32_t>(d), 2);
    put(sec / 3600u, 2);
    put(sec / 60u % 60u, 2);
    put(sec % 60u, 2);
    if (ms % 1000u) { out.push_back('.'); put(ms % 1000u, 3); }
    return true;
}

} // namespace xindex::dtkey
