// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/expr/fn_date.cpp
// FoxPro-style date/time builtins -- centralized in the expression layer.

#include "cli/expr/fn_date.hpp"

#include "date/date_utils.hpp"
#include "date/date_arith.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace dottalk::expr {

namespace {

// --------------------------------------------------
// Small local helpers
// --------------------------------------------------

static bool parse_ymd8(const std::string& s, int& y, int& m, int& d) {
    if (s.size() != 8) return false;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    try {
        y = std::stoi(s.substr(0, 4));
        m = std::stoi(s.substr(4, 2));
        d = std::stoi(s.substr(6, 2));
        return true;
    } catch (...) {
        return false;
    }
}

// Sakamoto day-of-week: 0=Sunday .. 6=Saturday
static int day_of_week_sun0(int y, int m, int d) {
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    y -= (m < 3) ? 1 : 0;
    return (y + y/4 - y/100 + y/400 + t[m - 1] + d) % 7;
}

static int days_in_month(int y, int m) {
    static const int mdays[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    int maxd = mdays[m - 1];
    if (m == 2) {
        const bool leap = ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0));
        if (leap) maxd = 29;
    }
    return maxd;
}

// --------------------------------------------------
// Builtin implementations
// --------------------------------------------------

// --------------------------------------------------
// Clock-zone selection (added 2026-07-26)
//
// DATE(), TODAY(), TIME(), NOW() and DATETIME() take an OPTIONAL zone
// argument. With no argument they are unchanged: local wall-clock, the xBase
// default every existing script and proof depends on.
//
//     DATE()          -> local  (unchanged, the default)
//     DATE("UTC")     -> UTC
//     DATE("LOCAL")   -> local, stated explicitly
//     DATE("UCT")     -> ""     (empty: a typo must not silently return local)
//
// The empty-string-on-bad-input convention matches CTOD(), which already
// returns " " rather than guessing. Silently treating an unrecognised zone as
// local is exactly the failure this whole change exists to prevent: a wrong
// timestamp that looks right.
//
// WHY AN OPTIONAL ARG RATHER THAN NEW FUNCTION NAMES: zero disruption to the
// existing surface, no new reserved words, and the call site reads as a single
// concept -- the same date, stated in a chosen frame.
//
// OBSERVED BEHAVIOUR, verified at the prompt 2026-07-26. DotTalk++ accepts
// commands as functions and as scalars, so the same idea has more than one
// spelling and they do NOT all live in the same position:
//
//   COMMAND position (the prompt, a .dts line):
//     DATE                -> 20260726   local, unchanged
//     DATE UTC            -> 20260727   bare token, works
//     date "UTC"          -> 20260727   quoted, works
//     DATE --UTC          -> (blank)    not a zone token
//     DATE -UTC           -> (blank)    not a zone token
//     date("UTC")         -> Unknown command
//         ^ the parenthesised form is EXPRESSION syntax. In command position
//           the parser wants DATE UTC. This is the command/function duality,
//           not a defect -- but it will look like one to anyone who tries the
//           function spelling at the prompt first.
//
//   EXPRESSION position (? , REPLACE ... WITH, CALC, IF):
//     DATE("UTC")         -> works, via the kDateFns table below
//     UDATE()             -> works, via the fast path in shell_eval_utils.cpp
//
// The blanks are the guard working. --UTC and -UTC are flag-style spellings a
// CLI habit produces naturally; they are not recognised, so pick_zone() returns
// Invalid and the function yields empty. A blank is a visible question. Falling
// back to local would have returned a real-looking date for a request that was
// never honoured, which is the whole failure this change exists to prevent.
// Accepting --UTC/-UTC as synonyms is a one-line change in pick_zone() if the
// friendlier spelling is ever wanted; it was left out because flag syntax is
// not xBase idiom and blank-on-unknown is the more teachable rule.
// --------------------------------------------------
namespace {

enum class ZoneSel { Local, Utc, Invalid };

ZoneSel pick_zone(const std::vector<std::string>& argv) {
    if (argv.empty()) return ZoneSel::Local;          // xBase default, unchanged
    std::string z;
    for (unsigned char c : argv[0]) {
        if (std::isspace(c)) continue;
        z.push_back(static_cast<char>(std::toupper(c)));
    }
    if (z.empty())                      return ZoneSel::Local;
    if (z == "UTC" || z == "Z" ||
        z == "GMT" || z == "ZULU")      return ZoneSel::Utc;
    if (z == "LOCAL" || z == "L")       return ZoneSel::Local;
    return ZoneSel::Invalid;
}

// Returns false when the zone token was not recognised, so each caller can
// emit its own empty value rather than a plausible-looking wrong one.
bool zone_snapshot(const std::vector<std::string>& argv,
                   dottalk::date::ClockSnapshot& out) {
    switch (pick_zone(argv)) {
        case ZoneSel::Local:   out = dottalk::date::now_local(); return true;
        case ZoneSel::Utc:     out = dottalk::date::now_utc();   return true;
        case ZoneSel::Invalid: return false;
    }
    return false;
}

} // namespace

static std::string dt_date(const std::vector<std::string>& argv) {
    dottalk::date::ClockSnapshot cs;
    if (!zone_snapshot(argv, cs)) return {};
    return cs.date8;
}

static std::string dt_today(const std::vector<std::string>& argv) {
    dottalk::date::ClockSnapshot cs;
    if (!zone_snapshot(argv, cs)) return {};
    return cs.date8;
}

static std::string dt_time(const std::vector<std::string>& argv) {
    dottalk::date::ClockSnapshot cs;
    if (!zone_snapshot(argv, cs)) return {};
    return cs.time6;
}

static std::string dt_seconds(const std::vector<std::string>& /*argv*/) {
    // FoxPro SECONDS(): seconds elapsed since midnight, with sub-second
    // (millisecond) resolution. The prior implementation derived from the
    // HHMMSS time6 string, so it was integer-only -- useless for benchmarking
    // and self-timing (deltas rounded to whole seconds). Use a real clock.
    using namespace std::chrono;
    const auto now = dottalk::date::clock_now();   // pinned per scan/statement (C0e)
    const std::time_t tt = system_clock::to_time_t(now);
    std::tm lt{};
#if defined(_WIN32)
    localtime_s(&lt, &tt);
#else
    localtime_r(&tt, &lt);
#endif
    const auto since_epoch = now.time_since_epoch();
    const auto whole_secs  = duration_cast<seconds>(since_epoch);
    const long millis =
        static_cast<long>(duration_cast<milliseconds>(since_epoch - whole_secs).count());

    const double total = lt.tm_hour * 3600.0 + lt.tm_min * 60.0 + lt.tm_sec
                         + static_cast<double>(millis) / 1000.0;

    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.3f", total);
    return std::string(buf);
}

static std::string dt_now(const std::vector<std::string>& argv) {
    dottalk::date::ClockSnapshot cs;
    if (!zone_snapshot(argv, cs)) return {};
    return cs.datetime14;
}

static std::string dt_datetime(const std::vector<std::string>& argv) {
    dottalk::date::ClockSnapshot cs;
    if (!zone_snapshot(argv, cs)) return {};
    return cs.datetime14;
}

// --------------------------------------------------
// UTC aliases (added 2026-07-26)
//
// UDATE() / UTIME() / UNOW() / UDATETIME() are exactly DATE("UTC") and
// friends. They exist because the zero-argument spelling is the xBase idiom --
// short, no quoting, no parse -- and because a bare name can take the
// clock-only fast path in shell_eval_utils.cpp that the argument form cannot.
//
// The argument form remains the general mechanism; these are the ergonomic
// spelling for the case that matters most in practice: writing an unambiguous
// timestamp into evidence.
// --------------------------------------------------

static std::string dt_udate(const std::vector<std::string>& /*argv*/) {
    return dottalk::date::now_utc().date8;
}

static std::string dt_utime(const std::vector<std::string>& /*argv*/) {
    return dottalk::date::now_utc().time6;
}

// UNOW(n) adds the clock's fraction (DQ-0250 step 4, ruling MS-f): n digits,
// cut and not rounded, so the moment is never in the future. 3 is the finest a
// T field holds, so 4 to 9 give 3. A zero fraction is left off, the form a T
// field shows (ruling MS-a). Anything else as n gives "", as a bad zone does.
static std::string dt_unow(const std::vector<std::string>& argv) {
    int digits = 0;
    if (!argv.empty()) {
        std::string n;
        for (const char c : argv[0]) if (c != ' ') n.push_back(c);
        const std::size_t dot = n.find('.');   // a number argument may arrive as "3.000000"
        if (dot != std::string::npos && n.find_first_not_of('0', dot + 1) == std::string::npos) n.resize(dot);
        if (n.size() != 1 || n[0] < '0' || n[0] > '9') return {};
        digits = std::min(n[0] - '0', 3);
    }
    const auto cs = dottalk::date::now_utc();
    int ms = cs.millis;
    if (digits < 3) ms -= ms % (digits == 2 ? 10 : digits == 1 ? 100 : 1000);
    if (ms == 0) return cs.datetime14;
    char buf[8];
    std::snprintf(buf, sizeof(buf), ".%03d", ms);
    return cs.datetime14 + buf;
}

static std::string dt_ctod(const std::vector<std::string>& argv) {
    if (argv.empty()) return " ";
    const auto d8 = dottalk::date::parse_ctod(argv[0]);
    return d8.empty() ? " " : d8;
}

static std::string dt_dtoc(const std::vector<std::string>& argv) {
    if (argv.empty()) return {};

    std::string s = dottalk::date::parse_ctod(argv[0]);
    if (s.empty()) return {};

    // style support:
    //   0 = YYYYMMDD
    //   1 = YYYY-MM-DD
    //   2 = YYYY/MM/DD
    int style = 0;
    if (argv.size() >= 2) {
        try {
            std::string st = argv[1];
            st.erase(std::remove_if(st.begin(), st.end(),
                     [](unsigned char c) { return std::isspace(c) != 0; }),
                     st.end());
            if (!st.empty()) style = std::stoi(st);
        } catch (...) {
        }
    }

    if (style == 1) return s.substr(0, 4) + "-" + s.substr(4, 2) + "-" + s.substr(6, 2);
    if (style == 2) return s.substr(0, 4) + "/" + s.substr(4, 2) + "/" + s.substr(6, 2);
    return s;
}

static std::string dt_dtos(const std::vector<std::string>& argv) {
    if (argv.empty()) return {};
    std::string s = dottalk::date::parse_ctod(argv[0]);
    return s.empty() ? std::string{} : s;
}

static std::string dt_day(const std::vector<std::string>& argv) {
    if (argv.empty()) return "0";
    const std::string s = dottalk::date::parse_ctod(argv[0]);
    if (s.empty()) return "0";

    int y = 0, m = 0, d = 0;
    if (!parse_ymd8(s, y, m, d)) return "0";
    return std::to_string(d);
}

static std::string dt_dow(const std::vector<std::string>& argv) {
    if (argv.empty()) return "0";
    const std::string s = dottalk::date::parse_ctod(argv[0]);
    if (s.empty()) return "0";

    int y = 0, m = 0, d = 0;
    if (!parse_ymd8(s, y, m, d)) return "0";

    // Fox-style numbering: 1=Sunday .. 7=Saturday
    return std::to_string(day_of_week_sun0(y, m, d) + 1);
}

static std::string dt_month(const std::vector<std::string>& argv) {
    if (argv.empty()) return "0";
    const std::string s = dottalk::date::parse_ctod(argv[0]);
    if (s.empty()) return "0";

    int y = 0, m = 0, d = 0;
    if (!parse_ymd8(s, y, m, d)) return "0";
    return std::to_string(m);
}

static std::string dt_year(const std::vector<std::string>& argv) {
    if (argv.empty()) return "0";
    const std::string s = dottalk::date::parse_ctod(argv[0]);
    if (s.empty()) return "0";

    int y = 0, m = 0, d = 0;
    if (!parse_ymd8(s, y, m, d)) return "0";
    return std::to_string(y);
}

static std::string dt_cdow(const std::vector<std::string>& argv) {
    if (argv.empty()) return {};

    const std::string s = dottalk::date::parse_ctod(argv[0]);
    if (s.empty()) return {};

    int y = 0, m = 0, d = 0;
    if (!parse_ymd8(s, y, m, d)) return {};

    static const char* names[] = {
        "Sunday", "Monday", "Tuesday", "Wednesday",
        "Thursday", "Friday", "Saturday"
    };

    const int dow = day_of_week_sun0(y, m, d);
    return names[dow];
}

static std::string dt_cmonth(const std::vector<std::string>& argv) {
    if (argv.empty()) return {};

    const std::string s = dottalk::date::parse_ctod(argv[0]);
    if (s.empty()) return {};

    int y = 0, m = 0, d = 0;
    if (!parse_ymd8(s, y, m, d)) return {};

    static const char* names[] = {
        "January", "February", "March", "April", "May", "June",
        "July", "August", "September", "October", "November", "December"
    };

    if (m < 1 || m > 12) return {};
    return names[m - 1];
}

static std::string dt_gomonth(const std::vector<std::string>& argv) {
    if (argv.size() < 2) return {};

    const std::string s = dottalk::date::parse_ctod(argv[0]);
    if (s.empty()) return {};

    int y = 0, m = 0, d = 0;
    if (!parse_ymd8(s, y, m, d)) return {};

    int delta = 0;
    try {
        delta = std::stoi(argv[1]);
    } catch (...) {
        return {};
    }

    m += delta;
    while (m > 12) { m -= 12; ++y; }
    while (m < 1)  { m += 12; --y; }

    const int maxd = days_in_month(y, m);
    if (d > maxd) d = maxd;

    std::ostringstream o;
    o << std::setw(4) << std::setfill('0') << y
      << std::setw(2) << std::setfill('0') << m
      << std::setw(2) << std::setfill('0') << d;
    return o.str();
}

// DATEADD and DATEDIFF are date arithmetic, so a blank or unreadable date
// refuses instead of answering a blank date or 0 days (owner ruling
// 2026-11-28, AIF-169 Q-D1). DATEDIFF(start, end) is end - start.
static std::string require_date_arg(const std::string& fn, const std::string& raw) {
    const auto d8 = dottalk::date::parse_ctod(raw);
    if (!d8.empty()) return d8;
    if (raw.find_first_not_of(' ') == std::string::npos) {
        throw std::runtime_error(fn + "(): blank date -- a blank date has no day number; refusing");
    }
    throw std::runtime_error(fn + "(): '" + raw + "' is not a valid date; refusing");
}

static std::string dt_dateadd(const std::vector<std::string>& argv) {
    if (argv.size() < 2) return " ";
    const auto base = require_date_arg("DATEADD", argv[0]);
    try {
        const int delta = std::stoi(argv[1]);
        return dottalk::date::add_days(base, delta);
    } catch (...) {
        return " ";
    }
}

static std::string dt_datediff(const std::vector<std::string>& argv) {
    if (argv.size() < 2) return "0";
    const auto d1 = require_date_arg("DATEDIFF", argv[0]);
    const auto d2 = require_date_arg("DATEDIFF", argv[1]);
    const int diff = dottalk::date::diff_days(d1, d2);
    return std::to_string(diff);
}

// --------------------------------------------------
// Function table
// --------------------------------------------------

static const BuiltinFnSpec kDateFns[] = {
    // Arity widened 0,0 -> 0,1 on 2026-07-26 for the optional zone argument.
    // No-argument calls are byte-identical to before; SECONDS() is deliberately
    // NOT widened (see dt_seconds -- elapsed-since-midnight is a local-day
    // concept and a UTC variant would mean something different, not something
    // better).
    { "DATE",      0, 1, &dt_date },
    { "TODAY",     0, 1, &dt_today },
    { "TIME",      0, 1, &dt_time },
    { "SECONDS",   0, 0, &dt_seconds },
    { "NOW",       0, 1, &dt_now },
    { "DATETIME",  0, 1, &dt_datetime },

    // UTC aliases -- zero-arg equivalents of DATE("UTC") etc. Kept 0,0: their
    // whole point is the bare spelling, and UDATE("LOCAL") would be nonsense.
    { "UDATE",     0, 0, &dt_udate },
    { "UTIME",     0, 0, &dt_utime },
    { "UNOW",      0, 1, &dt_unow },
    { "UDATETIME", 0, 1, &dt_unow },

    { "CTOD",      1, 1, &dt_ctod },
    { "DTOC",      1, 2, &dt_dtoc },
    { "DTOS",      1, 1, &dt_dtos },

    { "DAY",       1, 1, &dt_day },
    { "DOW",       1, 1, &dt_dow },
    { "MONTH",     1, 1, &dt_month },
    { "YEAR",      1, 1, &dt_year },
    { "CDOW",      1, 1, &dt_cdow },
    { "CMONTH",    1, 1, &dt_cmonth },
    { "GOMONTH",   2, 2, &dt_gomonth },

    { "DATEADD",   2, 2, &dt_dateadd },
    { "DATEDIFF",  2, 2, &dt_datediff },
};

static constexpr std::size_t kCount = sizeof(kDateFns) / sizeof(kDateFns[0]);

} // namespace

const BuiltinFnSpec* date_fn_specs() {
    return kDateFns;
}

std::size_t date_fn_specs_count() {
    return kCount;
}

} // namespace dottalk::expr