// @dottalk.file v1
// subsystem: cli
// layer: test
// owns: proof that round_like_to_string equals the row path's text round trip
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported
//
// Columnar CG-1 (DQ-0245, ruling CG-c): the column copy must give the digits
// SQLSEL's row path gives, and the row path rounds every computed aggregate
// argument through std::to_string / std::stod. round_like_to_string skips the
// text when it is sure; this test compares it bit for bit with the text round
// trip over values shaped like TPC-H arithmetic (cents times cents), random
// bit patterns, values built to sit on or next to a six-decimal half, and
// edge values (zeros, tiny, huge, negative).
#include "cli/expr/text_round.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <string>

namespace {

std::uint64_t bits(double v) { std::uint64_t b; std::memcpy(&b, &v, 8); return b; }

int failures = 0;
std::uint64_t checked = 0;

void check(double v) {
    ++checked;
    const double want = std::stod(std::to_string(v));
    const double have = dottalk::expr::round_like_to_string(v);
    if (bits(want) != bits(have)) {
        if (++failures <= 10)
            std::printf("FAIL v=%.17g want=%.17g have=%.17g\n", v, want, have);
    }
}

} // namespace

int main() {
    std::mt19937_64 rng(20261221);
    // TPC-H shapes: price (N15.2) * (1 - disc) * (1 + tax), and sums of cents.
    std::uniform_int_distribution<int> price(90000, 10500000), pct(0, 10), qty(1, 50);
    for (int i = 0; i < 2000000; ++i) {
        const double p = price(rng) / 100.0, d = pct(rng) / 100.0, t = pct(rng) / 100.0;
        check(p * (1 - d));
        check(p * (1 - d) * (1 + t));
        check(p * d);
        check(qty(rng) * p / 7.0);
    }
    // Random magnitudes and signs.
    std::uniform_real_distribution<double> mant(-1.0, 1.0);
    std::uniform_int_distribution<int> expo(-12, 18);
    for (int i = 0; i < 2000000; ++i) check(std::ldexp(mant(rng), expo(rng) * 3));
    // On and next to a six-decimal half: k + 0.5 millionths, and neighbours.
    std::uniform_int_distribution<long long> k(-100000000000LL, 100000000000LL);
    for (int i = 0; i < 1000000; ++i) {
        const double h = (static_cast<double>(k(rng)) + 0.5) / 1e6;
        check(h);
        check(std::nextafter(h, 1e300));
        check(std::nextafter(h, -1e300));
    }
    // Edges.
    for (const double v : {0.0, -0.0, 1e-7, -1e-7, 5e-7, -5e-7, 4.9999999e-7, 0.0000005, 1e15, -1e15,
                           4503599627.370496, 9007199254740992.0, 1e300, -1e300,
                           std::numeric_limits<double>::min(), std::numeric_limits<double>::denorm_min()})
        check(v);
    std::printf("text_round: %llu values, %d differ\n", static_cast<unsigned long long>(checked), failures);
    return failures == 0 ? 0 : 1;
}
