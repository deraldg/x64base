// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/expr/date/date_utils.hpp
#pragma once

#include <string>
#include <chrono>
#include <ctime>

#include "textio.hpp"  // textio::trim assumed to be available

namespace dottalk {
namespace date {

// Temporary: YYYYMMDD as string (matches current DBF / shell usage)
using Date8 = std::string;

struct ClockSnapshot {
    Date8 date8;           // "YYYYMMDD"
    std::string time6;     // "HHMMSS"
    std::string datetime14; // "YYYYMMDDHHMMSS"
    int millis = 0;         // of the same instant, 0..999 (DQ-0250 step 4)
};

// Get current local date/time as strings.
// This is the xBase default: DATE(), TIME(), NOW() and DATETIME() all render
// local wall-clock, matching dBASE/FoxPro behaviour. Unchanged.
ClockSnapshot now_local();

// Get current UTC date/time in the identical format (added 2026-07-26).
// Use this for any timestamp that leaves the process -- evidence transcripts,
// run identifiers, catalog rows, anything a different host or session will
// compare later. A naive local timestamp compared against UTC lies silently,
// and in a plausible direction; see the note on now_utc() in date_utils.cpp
// for the two live defects that motivated adding it.
ClockSnapshot now_utc();

// ONE CLOCK READ PER SCAN OR STATEMENT (columnar lane C0e, owner ruling
// 2026-12-18 PT "fix the date read"). While a ClockPin is alive on this
// thread, now_local(), now_utc() and clock_now() all return the instant the
// OUTERMOST pin was taken -- the way SQL reads CURRENT_DATE once per
// statement, so every row of one COUNT FOR or one SQLSEL statement sees the
// same DATE()/TIME()/NOW()/SECONDS(). Nested pins (a subquery, a FOR inside a
// statement) keep the outer instant. With no pin, every call reads the clock,
// as before. DOTTALK_CLOCK_SNAPSHOT=0 makes every pin a no-op.
class ClockPin {
public:
    ClockPin();
    ~ClockPin();
    ClockPin(const ClockPin&) = delete;
    ClockPin& operator=(const ClockPin&) = delete;
private:
    bool active_ = false;
};

// The current instant, or the pinned one while a ClockPin is alive.
std::chrono::system_clock::time_point clock_now();

// Validate year-month-day (handles leap years)
bool is_valid_ymd(int year, int month, int day);

// Parse CTOD-style input → Date8 or empty string on failure
// Accepts: "M/D/YYYY" and "MM/DD/YYYY" (American order, SET DATE not read),
// "YYYY-MM-DD", "YYYY/MM/DD", "YYYYMMDD", unquoted digits, etc.
Date8 parse_ctod(const std::string& input);

// Placeholder: later can apply SET DATE / SET CENTURY formatting
inline std::string format_date8(const Date8& d8) {
    return d8;
}

} // namespace date
} // namespace dottalk