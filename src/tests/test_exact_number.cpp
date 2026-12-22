// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: exact comparison of plain decimal texts (DQ-0250 step 1)
// project: project.x64base.runtime
// lane: AIF-211
// owner: member.derald
// status: supported
//
// include/cli/expr/exact_number.hpp against an independent oracle: 128-bit
// integers scaled to six decimals, over random texts with padding zeros.
#include "cli/expr/exact_number.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <random>
#include <set>
#include <string>

using namespace dottalk::expr;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { ++failures; std::cout << "FAIL " << what << "\n"; }
}
std::string key(const std::string& s) { std::string k; append_plain_number_key(s, k); return k; }

void pair(const std::string& a, const std::string& b, int want) {
    check(compare_plain_numbers(a, b) == want, a + " vs " + b);
    check(compare_plain_numbers(b, a) == -want, b + " vs " + a);
    check((key(a) == key(b)) == (want == 0), "key " + a + " / " + b);
}
} // namespace

int main() {
    pair("123456789012345671", "123456789012345672", -1);
    pair("20240115120000.002", "20240115120000.003", -1);
    pair("007", "7.0", 0);
    pair("+7", "7", 0);
    pair("-0", "0.00", 0);
    pair("-2", "1", -1);
    pair("-10", "-9", -1);
    pair("10", "9", 1);
    pair(".5", "0.50", 0);
    pair("1.05", "1.5", -1);
    pair("5.", "5", 0);
    pair("1" + std::string(400, '0'), "2" + std::string(400, '0'), -1);   // past any double

    for (const char* bad : {"", "-", ".", "1e5", "1 ", " 1", "1.2.3", "--1", "12a"})
        check(!is_plain_number_text(bad), std::string("plain: '") + bad + "'");
    for (const char* good : {"1", "-1", "+1.5", ".5", "5."})
        check(is_plain_number_text(good), std::string("not plain: '") + good + "'");

    check(!plain_number_exceeds_double("123456789012345"), "15 digits fit");
    check(plain_number_exceeds_double("1234567890123456"), "16 digits do not");
    check(!plain_number_exceeds_double("100000000000000000000"), "trailing zeros do not count");
    check(!plain_number_exceeds_double("0.000000000000000000012"), "leading zeros do not count");
    check(plain_number_exceeds_double("20240115120000.250"), "a stamp with milliseconds");

    // Every millisecond of one second stays distinct and in order.
    std::set<std::string> seen;
    std::string before;
    for (int ms = 0; ms < 1000; ++ms) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "20240115120000.%03d", ms);
        seen.insert(key(buf));
        if (ms) check(compare_plain_numbers(before, buf) == -1, std::string("order ") + buf);
        before = buf;
    }
    check(seen.size() == 1000, "1000 distinct milliseconds");

#if defined(__SIZEOF_INT128__)
    std::mt19937_64 rng(20261222);
    const auto text = [&](std::int64_t whole, int micro, bool neg) {
        std::string s = neg ? "-" : (rng() % 4 == 0 ? "+" : "");
        s += std::string(rng() % 3, '0') + std::to_string(whole);
        char frac[16];
        std::snprintf(frac, sizeof frac, ".%06d", micro);
        std::string f = frac;
        if (rng() % 2) while (f.back() == '0') f.pop_back();
        if (f == "." && rng() % 2) f.clear();
        return s + f;
    };
    for (int i = 0; i < 200000; ++i) {
        const std::int64_t wa = static_cast<std::int64_t>(rng() >> (1 + rng() % 60));
        const std::int64_t wb = rng() % 2 ? wa + static_cast<std::int64_t>(rng() % 2 && wa < INT64_MAX) : static_cast<std::int64_t>(rng() >> (1 + rng() % 60));
        const int ma = rng() % 3 ? 0 : static_cast<int>(rng() % 1000000);
        const int mb = rng() % 2 ? ma : static_cast<int>(rng() % 1000000);
        const bool na = rng() % 2, nb = rng() % 4 ? na : !na;
        __int128 va = static_cast<__int128>(wa) * 1000000 + ma; if (na) va = -va;
        __int128 vb = static_cast<__int128>(wb) * 1000000 + mb; if (nb) vb = -vb;
        pair(text(wa, ma, na), text(wb, mb, nb), va < vb ? -1 : (va > vb ? 1 : 0));
        if (failures > 10) break;
    }
#endif
    // DQ-0250 step 3: the values a write must take as typed, not as a double.
    const auto literal = [](const char* s, const char* want) {
        if (dottalk::expr::long_number_literal(s) != want) {
            ++failures;
            std::cout << "exact_number: FAIL -- long_number_literal(" << s << ")\n";
        }
    };
    literal(" 20240115120000.123 ", "20240115120000.123");
    literal("-123456789012345673", "-123456789012345673");
    literal("123.45", "");
    literal("20240115120000", "");
    literal("123456789012345673 + 1", "");
    literal("\"20240115120000.123\"", "");
    literal("", "");

    std::cout << (failures ? "exact_number: FAIL\n" : "exact_number: PASS\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
