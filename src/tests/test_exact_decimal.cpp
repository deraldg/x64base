// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: exact decimal arithmetic against Python's decimal answers and 128-bit whole numbers (DQ-0235 steps 1 to 3)
// project: project.x64base.runtime
// lane: AIF-207
// owner: member.derald
// status: supported
//
// Every row of exact_decimal_cases.inc was worked out by Python's decimal
// module (libmpdec), not by this code: tools/tests/gen_exact_decimal_cases.py
// writes it. The random part checks algebra that needs no second library, so
// it runs the same under MSVC, which has no 128-bit integer.
#include "cli/expr/exact_decimal.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <string>

using namespace dottalk::expr;

namespace {
int failures = 0;
int checked = 0;

void same(const std::string& got, const std::string& want, const std::string& what) {
    ++checked;
    if (got == want) return;
    if (++failures <= 20) std::cout << "exact_decimal: FAIL -- " << what << ": got " << got << ", want " << want << "\n";
}

ExactDecimal dec(const std::string& s) {
    ExactDecimal d;
    if (!parse_exact_decimal(s, d)) same("refused", "parsed", "parse " + s);
    return d;
}

struct Case { const char* a; char op; const char* b; const char* want; };   // want "!" = refused
const Case kCases[] = {
#include "exact_decimal_cases.inc"
};

std::string work(const Case& c) {
    try {
        const ExactDecimal a = dec(c.a);
        switch (c.op) {
            case '+': return exact_to_text(exact_add(a, dec(c.b)));
            case '-': return exact_to_text(exact_sub(a, dec(c.b)));
            case '*': return exact_to_text(exact_mul(a, dec(c.b)));
            case 'a': return exact_to_text(exact_average(a, std::strtoull(c.b, nullptr, 10), 6));
            case 'r': return exact_to_text(exact_round(a, std::atoi(c.b)));
        }
    } catch (const ExactOverflow&) { return "!"; }
    return "?";
}
} // namespace

int main() {
    for (const Case& c : kCases) same(work(c), c.want, std::string(c.a) + " " + c.op + " " + c.b);

    // Text: at least the decimals asked for, more only when the value has them.
    same(exact_to_text(dec("1.5"), 6), "1.500000", "pad");
    same(exact_to_text(dec("1.74900625"), 6), "1.74900625", "more than six");
    same(exact_to_text(dec("1.7490062500"), 6), "1.74900625", "zeros go past six");
    same(exact_to_text(dec("0"), 6), "0.000000", "zero");
    same(exact_to_text(dec("0.00"), 0), "0", "zero, plain");
    same(exact_to_text(dec("-0.005"), 2), "-0.005", "small");
    same(exact_to_text(dec(" 100.00 ")), "100", "whole");
    same(exact_to_text(dec("-0")), "0", "no minus zero");

    ExactDecimal d;
    for (const char* bad : {"", " ", "1e5", "abc", "1.2.3", "-", ".", "1 2", "****",
                            "100000000000000000000000000000000000000",
                            "99999999999999999999999999999999999999999999"})
        same(parse_exact_decimal(bad, d) ? "parsed" : "refused", "refused", std::string("parse '") + bad + "'");
    same(exact_to_text(dec("99999999999999999999999999999999999999")), "99999999999999999999999999999999999999", "38 nines");
    same(exact_to_text(dec("1.0000000000000000000000000000000000000000000000")), "1", "zeros at the end");

    // Doubles read at 15 digits, and back.
    const auto from = [&](double v, const char* want) {
        same(exact_from_double(v, d) ? exact_to_text(d) : "refused", want, "double " + std::to_string(v));
    };
    from(1.005, "1.005"); from(0.1 + 0.2, "0.3"); from(-2.675, "-2.675"); from(0.0, "0"); from(-0.0, "0");
    from(1e20, "100000000000000000000"); from(1e-7, "0.0000001"); from(123456789012345678.0, "123456789012346000");
    from(1e300, "refused"); from(std::numeric_limits<double>::infinity(), "refused");
    same(exact_to_double(dec("0.3")) == 0.3 ? "yes" : "no", "yes", "0.3 to double");
    same(exact_to_double(dec("123456789012345678.9")) == 123456789012345678.9 ? "yes" : "no", "yes", "long to double");

    // Random values: a product or sum of parts must equal the whole, and
    // rounding must land within half a unit.
    std::mt19937_64 rng(20261223);
    const auto text = [&](int max_digits) {
        const int n = 1 + static_cast<int>(rng() % static_cast<unsigned>(max_digits));
        const int point = static_cast<int>(rng() % static_cast<unsigned>(n + 1));
        std::string s = rng() % 2 ? "-" : "";
        for (int i = 0; i < n; ++i) { if (i == point) s += i ? "." : "0."; s += static_cast<char>('0' + rng() % 10); }
        return s;
    };
    for (int i = 0; i < 100000 && failures <= 20; ++i) {
        const std::string at = text(18), bt = text(18), ct = text(18);
        const ExactDecimal a = dec(at), b = dec(bt), c = dec(ct);
        const std::string what = at + " , " + bt + " , " + ct;
        try {
            same(exact_to_text(exact_mul(a, exact_add(b, c))),
                 exact_to_text(exact_add(exact_mul(a, b), exact_mul(a, c))), "a*(b+c) " + what);
            same(exact_to_text(exact_sub(exact_add(a, b), b)), exact_to_text(a), "(a+b)-b " + what);
        } catch (const ExactOverflow&) { --checked; }
        const int places = static_cast<int>(rng() % 12) - 3;
        const ExactDecimal gap = exact_sub(exact_round(a, places), a);
        ExactDecimal twice = exact_add(gap, gap);
        twice.negative = false;
        ExactDecimal unit = dec("1");
        if (places >= 0) unit.scale = places; else for (int k = places; k < 0; ++k) unit = exact_mul(unit, dec("10"));
        same(exact_sub(unit, twice).negative ? "too far" : "near", "near", "round " + at + " to " + std::to_string(places));
    }

    // The column copy's running total: the same sum as one value at a time,
    // through zero and past 64 bits.
    for (int run = 0; run < 200; ++run) {
        ExactTotal total;
        ExactDecimal by_one;
        for (int i = 0; i < 40; ++i) {
            const std::int64_t v = static_cast<std::int64_t>(rng()) >> (run % 40);
            total.add(v);
            ExactDecimal one;
            one.negative = v < 0;
            one.lo = v < 0 ? 0 - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
            one.scale = v ? 4 : 0;
            by_one = exact_add(by_one, one);
            same(exact_to_text(total.decimal(4)), exact_to_text(by_one), "running total");
        }
    }

    std::cout << "exact_decimal: " << checked << " checks, " << failures << " failed\n";
    return failures ? 1 : 0;
}
