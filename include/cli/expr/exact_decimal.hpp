// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: exact decimal arithmetic, 38 digits: + - *, rounding, comparison, text (DQ-0235 step 1)
// project: project.x64base.runtime
// lane: AIF-207
// owner: member.derald
// status: supported
#pragma once
// DQ-0235 step 1 (owner "approved" 2026-12-22 PT, the plan's eight rules).
//
// SQLSEL and FOR worked every number out as a double, and most decimals have
// no double: 1.005 is stored a little below itself, so CAST(1.005 AS
// DECIMAL(9,2)) gave 1.00, and 0.10 * 3 was not 0.3. An ExactDecimal is the
// digits as one whole number and the count of them after the point, so + - *
// and rounding are whole-number work and have no error at all.
//
// The limit is 38 significant digits, as SQL engines commonly have (DuckDB,
// SQL Server). A result past it throws ExactOverflow; it never becomes a
// double quietly (rule 6). There is no division: a quotient has no exact
// decimal in general, and stays a double (rule 3).
//
// MSVC has no 128-bit integer, so the magnitude is two 64-bit halves. Values
// whose digits fit 64 bits take a short path; the rest go through eight
// 32-bit limbs (school arithmetic). Header-only so the unit test
// (src/tests/test_exact_decimal.cpp) links nothing.
#include "cli/expr/exact_number.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace dottalk::expr {

inline constexpr int kExactMaxDigits = 38;

// A calculation with no answer. The command stops with the message and writes
// nothing: a skipped row or a 0 in its place would be a wrong result.
struct ArithmeticRefusal : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// AIF-117 (2026-12-24 PT): x / 0 and MOD(x, 0). It answered 0 before.
struct DivideByZero : ArithmeticRefusal {
    DivideByZero()
        : ArithmeticRefusal("division by zero; refusing (test the divisor first, "
                            "or divide by NULLIF(divisor, 0) to get NULL)") {}
};

// CAST of a text that is no number to a number type. It answered 0 before.
struct NotANumber : ArithmeticRefusal {
    static constexpr const char* reason = "' is not a number; refusing";
    explicit NotANumber(const std::string& text)
        : ArithmeticRefusal("CAST: '" + text + reason) {}
};

// DOTTALK_DIV0_ZERO=1 brings back the answer 0 for all three, for a script
// that needs it.
inline bool div0_gives_zero() {
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_DIV0_ZERO");
        return v && std::string_view(v) == "1";
    }();
    return on;
}

struct ExactOverflow : ArithmeticRefusal {
    ExactOverflow()
        : ArithmeticRefusal("the exact result needs more than 38 digits; refusing "
                             "(ROUND an operand to fewer decimals first)") {}
};

// (-1)^negative * (hi * 2^64 + lo) / 10^scale. Zero is never negative.
struct ExactDecimal {
    std::uint64_t hi = 0, lo = 0;
    int scale = 0;
    bool negative = false;
    bool is_zero() const noexcept { return (hi | lo) == 0; }
};

namespace exact_detail {

inline constexpr std::uint64_t kPow10[20] = {
    1ull, 10ull, 100ull, 1000ull, 10000ull, 100000ull, 1000000ull, 10000000ull, 100000000ull,
    1000000000ull, 10000000000ull, 100000000000ull, 1000000000000ull, 10000000000000ull,
    100000000000000ull, 1000000000000000ull, 10000000000000000ull, 100000000000000000ull,
    1000000000000000000ull, 10000000000000000000ull};

// 10^38, the first magnitude that does not fit.
inline constexpr std::uint64_t kLimitHi = 0x4B3B4CA85A86C47Aull;
inline constexpr std::uint64_t kLimitLo = 0x098A224000000000ull;

inline bool fits(std::uint64_t hi, std::uint64_t lo) noexcept {
    return hi < kLimitHi || (hi == kLimitHi && lo < kLimitLo);
}

inline void mul64(std::uint64_t a, std::uint64_t b, std::uint64_t& hi, std::uint64_t& lo) noexcept {
    const std::uint64_t a0 = a & 0xffffffffu, a1 = a >> 32, b0 = b & 0xffffffffu, b1 = b >> 32;
    const std::uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0;
    const std::uint64_t mid = (p00 >> 32) + (p01 & 0xffffffffu) + (p10 & 0xffffffffu);
    lo = (mid << 32) | (p00 & 0xffffffffu);
    hi = a1 * b1 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}

// 320 bits: a product of two magnitudes (256), or one scaled up by 10^38.
struct Wide {
    static constexpr int kLimbs = 10;
    std::uint32_t w[kLimbs] = {};

    Wide() = default;
    explicit Wide(const ExactDecimal& d) {
        w[0] = static_cast<std::uint32_t>(d.lo); w[1] = static_cast<std::uint32_t>(d.lo >> 32);
        w[2] = static_cast<std::uint32_t>(d.hi); w[3] = static_cast<std::uint32_t>(d.hi >> 32);
    }
    bool zero() const noexcept {
        for (std::uint32_t x : w) if (x) return false;
        return true;
    }
    void mul_small(std::uint32_t m, std::uint32_t add = 0) noexcept {
        std::uint64_t carry = add;
        for (std::uint32_t& x : w) { carry += static_cast<std::uint64_t>(x) * m; x = static_cast<std::uint32_t>(carry); carry >>= 32; }
    }
    std::uint32_t div_small(std::uint32_t d) noexcept {   // the remainder
        std::uint64_t r = 0;
        for (int i = kLimbs - 1; i >= 0; --i) { r = (r << 32) | w[i]; w[i] = static_cast<std::uint32_t>(r / d); r %= d; }
        return static_cast<std::uint32_t>(r);
    }
    int compare(const Wide& o) const noexcept {
        for (int i = kLimbs - 1; i >= 0; --i) if (w[i] != o.w[i]) return w[i] < o.w[i] ? -1 : 1;
        return 0;
    }
    void add(const Wide& o) noexcept {
        std::uint64_t carry = 0;
        for (int i = 0; i < kLimbs; ++i) { carry += static_cast<std::uint64_t>(w[i]) + o.w[i]; w[i] = static_cast<std::uint32_t>(carry); carry >>= 32; }
    }
    void sub(const Wide& o) noexcept {                    // *this >= o
        std::int64_t borrow = 0;
        for (int i = 0; i < kLimbs; ++i) {
            const std::int64_t d = static_cast<std::int64_t>(w[i]) - o.w[i] - borrow;
            borrow = d < 0;
            w[i] = static_cast<std::uint32_t>(d);
        }
    }
    static Wide product(const Wide& a, const Wide& b) noexcept {   // both under 2^128
        Wide p;
        for (int i = 0; i < 4; ++i) {
            std::uint64_t carry = 0;
            for (int j = 0; j < 4; ++j) {
                carry += static_cast<std::uint64_t>(a.w[i]) * b.w[j] + p.w[i + j];
                p.w[i + j] = static_cast<std::uint32_t>(carry);
                carry >>= 32;
            }
            p.w[i + 4] = static_cast<std::uint32_t>(carry);
        }
        return p;
    }
    // Back to a decimal. Trailing zeros after the point are the only digits
    // that may go; if it still does not fit, the exact answer has none.
    ExactDecimal decimal(int scale, bool negative) const {
        Wide v = *this;
        for (;;) {
            bool narrow = true;   // not "small": rpcndr.h (Windows) defines that as char
            for (int i = 4; i < kLimbs; ++i) narrow = narrow && v.w[i] == 0;
            const std::uint64_t lo = v.w[0] | (static_cast<std::uint64_t>(v.w[1]) << 32);
            const std::uint64_t hi = v.w[2] | (static_cast<std::uint64_t>(v.w[3]) << 32);
            if (narrow && fits(hi, lo)) {
                ExactDecimal d;
                d.hi = hi; d.lo = lo; d.scale = scale; d.negative = negative && (hi | lo) != 0;
                return d;
            }
            if (scale <= 0 || v.div_small(10) != 0) throw ExactOverflow();
            --scale;
        }
    }
};

inline ExactDecimal stripped(ExactDecimal d) {   // no trailing zeros after the point
    if (d.is_zero()) { d.scale = 0; return d; }
    Wide v(d);
    while (d.scale > 0) {
        Wide next = v;
        if (next.div_small(10) != 0) break;
        v = next;
        --d.scale;
    }
    return v.decimal(d.scale, d.negative);
}

// Both magnitudes at one scale, or false when that takes more than 128 bits.
inline bool align_short(const ExactDecimal& a, const ExactDecimal& b, std::uint64_t& ah, std::uint64_t& al,
                        std::uint64_t& bh, std::uint64_t& bl) noexcept {
    ah = a.hi; al = a.lo; bh = b.hi; bl = b.lo;
    if (a.scale < b.scale) {
        if (ah != 0 || b.scale - a.scale > 19) return false;
        mul64(a.lo, kPow10[b.scale - a.scale], ah, al);
    } else if (a.scale > b.scale) {
        if (bh != 0 || a.scale - b.scale > 19) return false;
        mul64(b.lo, kPow10[a.scale - b.scale], bh, bl);
    }
    return fits(ah, al) && fits(bh, bl);
}

} // namespace exact_detail

// The digits, sign and point of a plain number (is_plain_number_text), blanks
// around it allowed. False for anything else, or past 38 digits.
inline bool parse_exact_decimal(std::string_view s, ExactDecimal& out) noexcept {
    using namespace exact_detail;
    const auto space = [](char c) { return c == ' ' || (c >= '\t' && c <= '\r') || c == '\0'; };
    while (!s.empty() && space(s.front())) s.remove_prefix(1);
    while (!s.empty() && space(s.back())) s.remove_suffix(1);
    ExactDecimal d;
    std::size_t i = 0;
    if (!s.empty() && (s[0] == '+' || s[0] == '-')) { d.negative = s[0] == '-'; i = 1; }
    bool digit = false, dot = false;
    std::uint64_t part = 0;          // digits not yet folded into hi:lo
    int in_part = 0;
    const auto fold = [&]() -> bool {
        if (!in_part) return true;
        std::uint64_t h1, l1, h2, l2;
        mul64(d.lo, kPow10[in_part], h1, l1);
        mul64(d.hi, kPow10[in_part], h2, l2);
        const std::uint64_t lo = l1 + part;
        const std::uint64_t carry = lo < l1 ? 1 : 0;
        const std::uint64_t hi = h1 + l2 + carry;
        if (h2 != 0 || hi < h1 || !fits(hi, lo)) return false;
        d.hi = hi; d.lo = lo; part = 0; in_part = 0;
        return true;
    };
    std::string_view digits = s;
    if (s.size() > 38 && s.find('.') != std::string_view::npos)   // zeros at the end say nothing
        while (digits.back() == '0') digits.remove_suffix(1);
    for (; i < digits.size(); ++i) {
        const char c = digits[i];
        if (c >= '0' && c <= '9') {
            digit = true;
            part = part * 10 + static_cast<std::uint64_t>(c - '0');
            if (dot) ++d.scale;
            if (++in_part == 18 && !fold()) return false;
            continue;
        }
        if (c == '.' && !dot) { dot = true; continue; }
        return false;
    }
    if (!digit || !fold()) return false;
    if (d.is_zero()) d.negative = false;
    out = d;
    return true;
}

// The value of a double at 15 significant digits, the decimals it can tell
// apart (rule 4). False for a value that is not finite.
inline bool exact_from_double(double v, ExactDecimal& out) {
    if (!std::isfinite(v)) return false;
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.14e", v);   // d.dddddddddddddde+XX
    ExactDecimal d;
    d.negative = buf[0] == '-';
    const char* p = buf + (d.negative ? 1 : 0);
    for (; *p && *p != 'e'; ++p) if (*p >= '0' && *p <= '9') d.lo = d.lo * 10 + static_cast<std::uint64_t>(*p - '0');
    if (d.lo == 0) { out = ExactDecimal{}; return true; }
    d.scale = 14 - (*p == 'e' ? std::atoi(p + 1) : 0);
    while (d.lo % 10 == 0) { d.lo /= 10; --d.scale; }
    if (d.scale < 0) {
        if (d.scale < -kExactMaxDigits) return false;
        exact_detail::Wide w(d);
        for (; d.scale < 0; ++d.scale) w.mul_small(10);
        try { d = w.decimal(0, d.negative); } catch (const ExactOverflow&) { return false; }
    }
    out = d;
    return true;
}

inline ExactDecimal exact_mul(const ExactDecimal& a, const ExactDecimal& b) {
    using namespace exact_detail;
    if (a.is_zero() || b.is_zero()) return ExactDecimal{};
    ExactDecimal r;
    r.scale = a.scale + b.scale;
    r.negative = a.negative != b.negative;
    if (a.hi == 0 && b.hi == 0) {
        mul64(a.lo, b.lo, r.hi, r.lo);
        if (fits(r.hi, r.lo)) return r;
    }
    return Wide::product(Wide(a), Wide(b)).decimal(r.scale, r.negative);
}

inline ExactDecimal exact_add(const ExactDecimal& a, const ExactDecimal& b) {
    using namespace exact_detail;
    if (a.is_zero()) return b;
    if (b.is_zero()) return a;
    const int scale = a.scale > b.scale ? a.scale : b.scale;
    std::uint64_t ah, al, bh, bl;
    if (align_short(a, b, ah, al, bh, bl)) {
        ExactDecimal r;
        r.scale = scale;
        if (a.negative == b.negative) {
            r.lo = al + bl;
            r.hi = ah + bh + (r.lo < al ? 1 : 0);
            r.negative = a.negative;
            if (fits(r.hi, r.lo)) return r;
        } else {
            const bool a_less = ah < bh || (ah == bh && al < bl);
            if (a_less) { std::swap(ah, bh); std::swap(al, bl); }
            r.lo = al - bl;
            r.hi = ah - bh - (al < bl ? 1 : 0);
            r.negative = a_less ? b.negative : a.negative;
            if (r.is_zero()) r = ExactDecimal{};
            return r;
        }
    }
    const ExactDecimal x = stripped(a), y = stripped(b);
    const int s = x.scale > y.scale ? x.scale : y.scale;
    if (s - x.scale > kExactMaxDigits || s - y.scale > kExactMaxDigits) throw ExactOverflow();
    Wide wx(x), wy(y);
    for (int i = x.scale; i < s; ++i) wx.mul_small(10);
    for (int i = y.scale; i < s; ++i) wy.mul_small(10);
    if (x.negative == y.negative) { wx.add(wy); return wx.decimal(s, x.negative); }
    const int c = wx.compare(wy);
    if (c == 0) return ExactDecimal{};
    if (c > 0) { wx.sub(wy); return wx.decimal(s, x.negative); }
    wy.sub(wx);
    return wy.decimal(s, y.negative);
}

inline ExactDecimal exact_negate(ExactDecimal d) noexcept {
    if (!d.is_zero()) d.negative = !d.negative;
    return d;
}

inline ExactDecimal exact_sub(const ExactDecimal& a, const ExactDecimal& b) {
    return exact_add(a, exact_negate(b));
}

// To `places` after the point (negative: tens, hundreds ...), half away from
// zero (rule 5). A value with fewer decimals is returned as it is.
inline ExactDecimal exact_round(const ExactDecimal& d, int places) {
    using namespace exact_detail;
    if (d.is_zero() || places >= d.scale) return d;
    const long long drop = static_cast<long long>(d.scale) - places;
    if (drop > kExactMaxDigits) return ExactDecimal{};   // under half a unit: d has 38 digits
    if (d.hi == 0 && drop <= 19 && places >= 0) {
        const std::uint64_t p = kPow10[drop];
        ExactDecimal r;
        r.lo = d.lo / p;
        const std::uint64_t rest = d.lo % p;
        if (rest >= p - rest) ++r.lo;
        if (r.lo == 0) return r;
        r.scale = places;
        r.negative = d.negative;
        return r;
    }
    Wide w(d);
    std::uint32_t last = 0;
    for (long long i = 0; i < drop; ++i) last = w.div_small(10);   // the last digit dropped decides
    if (last >= 5) { Wide one; one.w[0] = 1; w.add(one); }
    for (int i = places; i < 0; ++i) w.mul_small(10);
    if (w.zero()) return ExactDecimal{};
    return w.decimal(places < 0 ? 0 : places, d.negative);
}

// total / count to `places` after the point, half away from zero: AVG divides
// the exact total once, at the end (rule 3). `count` is not 0.
inline ExactDecimal exact_average(const ExactDecimal& total, std::uint64_t count, int places) {
    using namespace exact_detail;
    if (total.is_zero()) return ExactDecimal{};
    // floor(N / D + 1/2) = floor(floor(floor((2N + D) / count) / 10^down) / 2),
    // D = count * 10^down. A count past 32 bits is divided bit by bit.
    Wide n(total), d;
    d.w[0] = static_cast<std::uint32_t>(count);
    d.w[1] = static_cast<std::uint32_t>(count >> 32);
    for (int i = total.scale; i < places; ++i) n.mul_small(10);
    const int down = total.scale > places ? total.scale - places : 0;
    for (int i = 0; i < down; ++i) d.mul_small(10);
    n.mul_small(2);
    n.add(d);
    if (count >> 32) {
        Wide q, r;
        const Wide by(ExactDecimal{0, count, 0, false});
        for (int bit = Wide::kLimbs * 32 - 1; bit >= 0; --bit) {
            r.mul_small(2, (n.w[bit / 32] >> (bit % 32)) & 1u);
            q.mul_small(2);
            if (r.compare(by) >= 0) { r.sub(by); q.w[0] |= 1u; }
        }
        n = q;
    } else {
        n.div_small(static_cast<std::uint32_t>(count));
    }
    for (int i = 0; i < down; ++i) n.div_small(10);
    n.div_small(2);
    return n.decimal(places, total.negative);
}

// A running total of 64-bit whole numbers that all stand at one scale (the
// column copy's SUM): 128 bits, so no row count overflows it.
struct ExactTotal {
    std::uint64_t hi = 0, lo = 0;   // two's complement
    void add(std::int64_t v) noexcept {
        const std::uint64_t u = static_cast<std::uint64_t>(v);
        lo += u;
        hi += (v < 0 ? ~0ull : 0ull) + (lo < u ? 1 : 0);
    }
    ExactDecimal decimal(int scale) const {
        ExactDecimal d;
        d.negative = (hi >> 63) != 0;
        d.hi = d.negative ? ~hi + (lo == 0 ? 1 : 0) : hi;
        d.lo = d.negative ? ~lo + 1 : lo;
        d.scale = d.is_zero() ? 0 : scale;
        if (!exact_detail::fits(d.hi, d.lo)) throw ExactOverflow();
        return d;
    }
};

// The decimal text. At least `min_decimals` after the point, and more only
// when the value has them (rule 7); min_decimals 0 shows no trailing zeros.
inline std::string exact_to_text(const ExactDecimal& d, int min_decimals = 0) {
    char digits[48];
    int n = 0;
    if (d.hi == 0) {
        std::uint64_t v = d.lo;
        do { digits[n++] = static_cast<char>('0' + v % 10); v /= 10; } while (v);
    } else {
        exact_detail::Wide w(d);
        do { digits[n++] = static_cast<char>('0' + w.div_small(10)); } while (!w.zero());
    }
    int scale = d.scale, skip = 0;                       // digits[0] is the last digit
    while (scale > min_decimals && skip < n - 1 && digits[skip] == '0') { ++skip; --scale; }
    if (d.is_zero()) scale = scale > min_decimals ? min_decimals : scale;
    const int kept = n - skip, whole = kept - scale;
    std::string out;
    out.reserve(static_cast<std::size_t>((whole > 0 ? kept : scale) + min_decimals + 4));
    if (d.negative) out.push_back('-');
    if (whole <= 0) out.push_back('0');
    for (int i = 0; i < whole; ++i) out.push_back(digits[n - 1 - i]);
    if (scale > 0 || min_decimals > 0) {
        out.push_back('.');
        for (int i = whole; i < 0; ++i) out.push_back('0');
        for (int i = whole > 0 ? whole : 0; i < kept; ++i) out.push_back(digits[n - 1 - i]);
        for (int i = scale; i < min_decimals; ++i) out.push_back('0');
    }
    return out;
}

// The double nearest the value.
inline double exact_to_double(const ExactDecimal& d) {
    if (d.hi == 0 && d.lo <= (1ull << 53) && d.scale <= 22) {
        // Two exact doubles, so one correctly rounded division is the answer.
        static const double pow10[] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
                                       1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
        const double v = static_cast<double>(d.lo) / pow10[d.scale];
        return d.negative ? -v : v;
    }
    return std::strtod(exact_to_text(d).c_str(), nullptr);
}

} // namespace dottalk::expr
