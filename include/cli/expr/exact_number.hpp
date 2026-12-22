// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: exact comparison of two plain decimal texts (DQ-0250 step 1)
// project: project.x64base.runtime
// lane: AIF-211
// owner: member.derald
// status: supported
#pragma once
// DQ-0250 step 1 (2026-12-22 PT, owner card "Approve all, start step 1",
// ruling MS-d: compare exactly, never through floating point).
//
// SQLSEL compared two numeric-looking values as doubles. A double tells apart
// every decimal of up to 15 significant digits and no more: '123456789012345671'
// and '...672' are one double, so DISTINCT and GROUP BY merged them and WHERE
// matched both. A T stamp with milliseconds has 17 digits.
//
// These helpers compare the digits themselves. xindex::lmdbkey::parse_decimal
// is the prior art (index keys); it clamps the exponent and copies the digits,
// which a key may do and a comparison run per row pair should not.
//
// "Plain" is the grammar SQLSEL's is_numeric_literal always used: an optional
// sign, digits, at most one point, at least one digit, no blanks, no exponent.
// Header-only so the unit test (src/tests/test_exact_number.cpp) links nothing.
#include <cstddef>
#include <string>
#include <string_view>

namespace dottalk::expr {

// A double holds every decimal of this many significant digits distinctly.
inline constexpr std::size_t kExactDoubleDigits = 15;

inline bool is_plain_number_text(std::string_view s) noexcept {
    std::size_t i = (!s.empty() && (s[0] == '+' || s[0] == '-')) ? 1 : 0;
    bool digit = false, dot = false;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (c >= '0' && c <= '9') { digit = true; continue; }
        if (c == '.' && !dot) { dot = true; continue; }
        return false;
    }
    return digit;
}

// The digits that decide a plain number's value: no sign, no leading zeros in
// `whole`, no trailing zeros in `fraction`. Zero is never negative.
struct PlainNumber {
    bool negative = false;
    std::string_view whole;
    std::string_view fraction;
};

inline PlainNumber plain_number(std::string_view s) noexcept {   // s is plain
    PlainNumber n;
    if (!s.empty() && (s[0] == '+' || s[0] == '-')) {
        n.negative = s[0] == '-';
        s.remove_prefix(1);
    }
    const std::size_t dot = s.find('.');
    n.whole = s.substr(0, dot);
    if (dot != std::string_view::npos) n.fraction = s.substr(dot + 1);
    while (!n.whole.empty() && n.whole.front() == '0') n.whole.remove_prefix(1);
    while (!n.fraction.empty() && n.fraction.back() == '0') n.fraction.remove_suffix(1);
    if (n.whole.empty() && n.fraction.empty()) n.negative = false;
    return n;
}

// -1, 0 or 1. Both texts must be plain.
inline int compare_plain_numbers(std::string_view a_text, std::string_view b_text) noexcept {
    const PlainNumber a = plain_number(a_text);
    const PlainNumber b = plain_number(b_text);
    if (a.negative != b.negative) return a.negative ? -1 : 1;
    int c = 0;
    if (a.whole.size() != b.whole.size()) c = a.whole.size() < b.whole.size() ? -1 : 1;
    else if ((c = a.whole.compare(b.whole)) == 0) c = a.fraction.compare(b.fraction);
    c = c < 0 ? -1 : (c > 0 ? 1 : 0);
    return a.negative ? -c : c;
}

// One text per value: 7, 007, +7 and 7.0 are "7"; -0 is "". Equal exactly when
// compare_plain_numbers says 0, so it can stand for the value in a hash key.
inline void append_plain_number_key(std::string_view s, std::string& out) {
    const PlainNumber n = plain_number(s);
    if (n.negative) out.push_back('-');
    out.append(n.whole);
    if (!n.fraction.empty()) { out.push_back('.'); out.append(n.fraction); }
}

// True when two different texts could share this text's double: more than 15
// digits from the first non-zero one to the last.
inline bool plain_number_exceeds_double(std::string_view s) noexcept {
    if (s.size() <= kExactDoubleDigits) return false;
    const PlainNumber n = plain_number(s);
    std::size_t digits = n.whole.size() + n.fraction.size();
    if (n.whole.empty()) {
        for (std::size_t i = 0; i < n.fraction.size() && n.fraction[i] == '0'; ++i) --digits;
    } else if (n.fraction.empty()) {
        for (std::size_t i = n.whole.size(); i > 0 && n.whole[i - 1] == '0'; --i) --digits;
    }
    return digits > kExactDoubleDigits;
}

// The value of a write (REPLACE ... WITH) that is nothing but a number too
// long for a double: its text, blanks trimmed, else "". Evaluated instead,
// 20240115120000.123 stored .120 in a T field and 123456789012345673 stored
// ...680 in an N field, with no message (DQ-0250 step 3).
inline std::string_view long_number_literal(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return is_plain_number_text(s) && plain_number_exceeds_double(s) ? s : std::string_view{};
}

} // namespace dottalk::expr
