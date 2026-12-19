// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/expr/date/date_utils.cpp
#include "date_utils.hpp"
#include <cstdio>

#include <sstream>
#include <iomanip>
#include <cctype>   // std::isdigit
#include <cstdlib>  // std::getenv

namespace dottalk {
namespace date {

namespace {

// Shared formatter. Both now_local() and now_utc() render through this, so the
// two clocks can never drift in format -- only in which std::tm they are given.
ClockSnapshot format_snapshot(const std::tm& tm) {
    ClockSnapshot cs;
    std::ostringstream d, ti, dt;

    d.imbue(std::locale::classic());
    d << std::setfill('0') << std::setw(4) << (tm.tm_year + 1900)
      << std::setw(2) << (tm.tm_mon + 1)
      << std::setw(2) << tm.tm_mday;

    ti.imbue(std::locale::classic());
    ti << std::setfill('0') << std::setw(2) << tm.tm_hour
       << std::setw(2) << tm.tm_min
       << std::setw(2) << tm.tm_sec;

    cs.date8 = d.str();
    cs.time6 = ti.str();

    dt << cs.date8 << cs.time6;
    cs.datetime14 = dt.str();

    return cs;
}

// The thread's pin (C0e). depth counts live ClockPins; the instant and the
// two rendered snapshots belong to the outermost one.
struct PinState {
    int depth = 0;
    std::chrono::system_clock::time_point at{};
    bool have_local = false, have_utc = false;
    ClockSnapshot local, utc;
};
thread_local PinState g_pin;

bool clock_snapshot_disabled() {
    const char* v = std::getenv("DOTTALK_CLOCK_SNAPSHOT");
    return v && v[0] == '0' && v[1] == 0;
}

ClockSnapshot snapshot_at(std::time_t t, bool utc) {
    std::tm tm{};
#if defined(_WIN32)
    if (utc) gmtime_s(&tm, &t); else localtime_s(&tm, &t);
#else
    if (utc) gmtime_r(&t, &tm); else localtime_r(&t, &tm);
#endif
    return format_snapshot(tm);
}

} // namespace

ClockPin::ClockPin() {
    if (clock_snapshot_disabled()) return;
    if (g_pin.depth++ == 0) {
        g_pin.at = std::chrono::system_clock::now();
        g_pin.have_local = g_pin.have_utc = false;
    }
    active_ = true;
}

ClockPin::~ClockPin() {
    if (active_) --g_pin.depth;
}

std::chrono::system_clock::time_point clock_now() {
    return g_pin.depth > 0 ? g_pin.at : std::chrono::system_clock::now();
}

ClockSnapshot now_local() {
    if (g_pin.depth > 0) {
        if (!g_pin.have_local) {
            g_pin.local = snapshot_at(std::chrono::system_clock::to_time_t(g_pin.at), false);
            g_pin.have_local = true;
        }
        return g_pin.local;
    }
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return format_snapshot(tm);
}

// ADDED 2026-07-26. There was no UTC clock anywhere in the engine: every
// timestamp a DotScript author could produce was naive local wall-clock with
// no zone attached. That is correct and expected for xBase DATE()/TIME()/NOW()
// -- and wrong for anything written into evidence that another process, host
// or session will later compare.
//
// Two defects on one day made the case. tools/coordination/session_coordinator
// compared a naive UTC value against local, inflating every session age by the
// UTC offset (420 min here) so [STALE] could never fire. tools/fullstack_docs/
// manual_guard_v1 compared a naive local file mtime against a UTC build stamp
// and reported a PDF provenance violation THAT DID NOT EXIST -- the PDF was
// 3h24m45s AFTER the assembly, not before it.
//
// now_local() is unchanged and remains the default for every existing
// function. This is strictly additive.
ClockSnapshot now_utc() {
    if (g_pin.depth > 0) {
        if (!g_pin.have_utc) {
            g_pin.utc = snapshot_at(std::chrono::system_clock::to_time_t(g_pin.at), true);
            g_pin.have_utc = true;
        }
        return g_pin.utc;
    }
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    return format_snapshot(tm);
}

bool is_valid_ymd(int y, int m, int d) {
    if (y < 1 || y > 9999) return false;
    if (m < 1 || m > 12) return false;

    static const int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int dim = mdays[m - 1];
    if (m == 2 && (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0))) {
        dim = 29;
    }
    return d >= 1 && d <= dim;
}

Date8 parse_ctod(const std::string& s) {
    std::string t = textio::trim(s);
    if (t.empty()) return "";

    // AMERICAN ORDER, M/D/YYYY (fixed 2026-12-04). The digits-only reading
    // below is year-first, so "01/15/2024" became year 0115, month 20, and
    // came back blank: every MM/DD/YYYY string failed, in CTOD, DTOS, YEAR
    // and date arithmetic alike, and a SQL INSERT of CTOD('01/15/2024')
    // stored a blank date. Month and day of one or two digits, a four-digit
    // year, slashes only -- VFP's CTOD under its default SET DATE AMERICAN.
    // SET DATE is still NOT read (ruling Q-D1, 2026-11-28); year-first forms
    // keep going through the reading below.
    {
        const std::size_t a = t.find('/');
        const std::size_t b = a == std::string::npos ? a : t.find('/', a + 1);
        if (a != std::string::npos && b != std::string::npos &&
            t.find('/', b + 1) == std::string::npos) {
            const std::string ms = t.substr(0, a);
            const std::string ds = t.substr(a + 1, b - a - 1);
            const std::string ys = t.substr(b + 1);
            auto all_digits = [](const std::string& x) {
                if (x.empty()) return false;
                for (char c : x) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
                return true;
            };
            if (all_digits(ms) && all_digits(ds) && all_digits(ys) &&
                ms.size() <= 2 && ds.size() <= 2 && ys.size() == 4) {
                const int m = std::stoi(ms), dd = std::stoi(ds), y = std::stoi(ys);
                if (!is_valid_ymd(y, m, dd)) return "";
                char buf[9];
                std::snprintf(buf, sizeof(buf), "%04d%02d%02d", y, m, dd);
                return std::string(buf);
            }
        }
    }

    // Extract only digits (handles YYYY-MM-DD, YYYY/MM/DD, YYYYMMDD, etc.)
    std::string digits;
    for (char c : t) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            digits += c;
        }
    }

    if (digits.size() < 8) return "";
    digits = digits.substr(0, 8);  // truncate if extra junk

    int y = 0, m = 0, dd = 0;
    try {
        y  = std::stoi(digits.substr(0, 4));
        m  = std::stoi(digits.substr(4, 2));
        dd = std::stoi(digits.substr(6, 2));
    } catch (...) {
        return "";
    }

    if (!is_valid_ymd(y, m, dd)) return "";

    return digits;
}

} // namespace date
} // namespace dottalk