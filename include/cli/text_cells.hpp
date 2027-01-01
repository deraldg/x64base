// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: cutting and padding UTF-8 text to a column width counted in characters
// project: project.x64base.runtime
// lane: AIF-206 (DQ-0243)
// owner: member.derald
// status: experimental
//
// std::setw and std::string::resize count BYTES. Once listings show UTF-8, a
// row with an accent came out one cell short, and a cut could fall inside a
// character. One code point is one cell here; double-width and combining
// characters are not handled.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "xbase/code_page.hpp"

namespace cli::cells {

inline bool starts_character(char c) noexcept
{
    return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
}

// Text that is not UTF-8 counts one cell per byte, as before.
inline std::size_t width(std::string_view s) noexcept
{
    if (!xbase::codepage::is_utf8(s)) return s.size();
    std::size_t n = 0;
    for (const char c : s) if (starts_character(c)) ++n;
    return n;
}

// Exactly `w` cells: cut at a character boundary, or padded with spaces on the
// right (on the left when `right_align`).
inline std::string fit(std::string s, int w, bool right_align = false)
{
    const std::size_t want = w < 0 ? 0 : static_cast<std::size_t>(w);
    const std::size_t have = width(s);
    if (have > want) {
        if (have == s.size()) {
            s.resize(want);
        } else {
            std::size_t seen = 0, i = 0;
            for (; i < s.size(); ++i)
                if (starts_character(s[i]) && seen++ == want) break;
            s.resize(i);
        }
        return s;
    }
    s.insert(right_align ? 0 : s.size(), want - have, ' ');
    return s;
}

// At least `w` cells: like std::setw with std::left, never cut.
inline std::string pad(std::string s, int w)
{
    const std::size_t want = w < 0 ? 0 : static_cast<std::size_t>(w);
    const std::size_t have = width(s);
    if (have < want) s.append(want - have, ' ');
    return s;
}

} // namespace cli::cells
