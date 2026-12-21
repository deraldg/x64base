// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the row path's computed-value text round trip, without the text (columnar CG-1)
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported
#pragma once
// Columnar CG-1 (DQ-0245, ruling CG-c). SQLSEL's row path stores a computed
// aggregate argument as std::to_string(value) and the aggregate reads it back
// with std::stod. round_like_to_string(v) == std::stod(std::to_string(v)),
// bit for bit, computed without the text whenever the answer is certain.
// Header-only so the unit test (tests/test_text_round.cpp) links nothing else.
#include <cmath>
#include <string>

namespace dottalk::expr {

inline double round_like_to_string(double v) {
    // std::to_string(double) prints "%f": the exact binary value rounded to
    // six decimals. Reading that text back with std::stod gives the double
    // nearest N / 10^6, N that rounded integer. When v * 10^6 lies clearly
    // away from a half (the product's own error, under |t| * 2^-52, cannot
    // move it across one), N = round(v * 10^6), and N / 10^6 -- one correctly
    // rounded IEEE division of two exact doubles -- IS that nearest double.
    // Anything closer to a half, or too large, takes the text round trip.
    const double t = v * 1e6;
    if (std::isfinite(t) && std::fabs(t) < 4503599627370496.0) {   // 2^52
        const double f = std::fabs(t - std::trunc(t));
        const double err = std::fabs(t) * 2.220446049250313e-16 * 4.0 + 1e-12;
        if (std::fabs(f - 0.5) > err) return std::round(t) / 1e6;
    }
    return std::stod(std::to_string(v));
}

} // namespace dottalk::expr
