// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: SQL ISO date/datetime literal rules shared by SQLSEL, IMPORTSQL FILE and T-field expression compares
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported
// include/cli/iso_datetime.hpp
//
// SQL's ISO date and datetime literal rules, shared (2026-12-08). Moved out of
// sqlsel_statement.cpp, unchanged, so IMPORTSQL FILE applies the SAME rule to a
// D or T target field: before this it passed '1962-02-18 00:00:00' to a T field
// unconverted, and the row was stored with the datetime BLANK and reported as
// imported (Chinook finding F2). Header-only because sqlsel_statement.cpp and
// cmd_importsql.cpp are not built into the same set of targets.
#pragma once

#include <cstdio>
#include <string>

namespace sqlsel {

namespace isodetail {
inline std::string trim_copy(const std::string& s)
{
    // Same set textio::trim strips: space, tab, CR, LF, VT, FF.
    auto ws = [](char c) { return c == ' ' || (c >= 9 && c <= 13); };
    std::size_t a = 0, b = s.size();
    while (a < b && ws(s[a])) ++a;
    while (b > a && ws(s[b - 1])) --b;
    return s.substr(a, b - a);
}
} // namespace isodetail

// WM-3e (AIF-177; owner 2026-12-04, "do it"): SQL takes the ISO date literal
// 'YYYY-MM-DD' into a D field, the form ODBC tools and every other SQL engine
// send. Exactly that shape -- four digits, dash, two digits, dash, two digits,
// nothing else -- becomes YYYYMMDD; the field gate then refuses an impossible
// one ('2024-02-30') as it refuses '20240230'. Anything else is passed through
// unchanged. SQL only: REPLACE, MULTIREP and CALCWRITE are not touched.
inline std::string iso_date_to_dtos(const std::string& value) {
    const std::string s = isodetail::trim_copy(value);
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return value;
    for (std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u}) {
        if (s[i] < '0' || s[i] > '9') return value;
    }
    return s.substr(0, 4) + s.substr(5, 2) + s.substr(8, 2);
}

// WM-3e (AIF-177): SQL datetime literals into a T field, under the owner's
// T-field ruling of 2026-12-04 ("y all 5"; scoping doc s15.2): a T field holds
// UTC. Accepted shape, after trimming:
//
//   YYYY-MM-DD                        midnight (the gate stores YYYYMMDD)
//   YYYY-MM-DD[T| ]hh:mm:ss[.fff][zone]
//
// zone is nothing (taken as UTC, stored as written), `Z` (stored as written),
// or an offset `+hh:mm`, `+hhmm` or `+hh` (either sign), converted to UTC. A
// fraction must be all zeros ('.000', which ODBC tools send): the field holds
// whole seconds, so a non-zero fraction is refused rather than dropped.
// Anything not of this shape passes through unchanged for the gate, so the
// compact YYYYMMDDhhmmss form is untouched.
enum class IsoDatetime { NotIso, Converted, Refused };

namespace isodetail {
inline long long iso_days_from_civil(int y, int m, int d) {
    // Howard Hinnant's days_from_civil: days since 1970-01-01, proleptic
    // Gregorian, exact for every year the field can hold.
    y -= m <= 2 ? 1 : 0;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2u) / 5u +
                         static_cast<unsigned>(d) - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097LL + static_cast<long long>(doe) - 719468LL;
}

inline void iso_civil_from_days(long long z, int& y, int& m, int& d) {
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const unsigned mp = (5u * doy + 2u) / 153u;
    d = static_cast<int>(doy - (153u * mp + 2u) / 5u + 1u);
    m = static_cast<int>(mp < 10u ? mp + 3u : mp - 9u);
    y = static_cast<int>(static_cast<long long>(yoe) + era * 400 + (m <= 2 ? 1 : 0));
}

inline bool iso_digits(const std::string& s, std::size_t at, std::size_t n, int& out) {
    if (at + n > s.size()) return false;
    out = 0;
    for (std::size_t i = at; i < at + n; ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        out = out * 10 + (s[i] - '0');
    }
    return true;
}
} // namespace isodetail

inline IsoDatetime iso_datetime_to_stamp(std::string& value, std::string& why) {
    using namespace isodetail;
    const std::string s = isodetail::trim_copy(value);
    int y = 0, mo = 0, d = 0;
    if (s.size() < 10 || s[4] != '-' || s[7] != '-' ||
        !iso_digits(s, 0, 4, y) || !iso_digits(s, 5, 2, mo) || !iso_digits(s, 8, 2, d))
        return IsoDatetime::NotIso;
    if (s.size() == 10) {
        value = s.substr(0, 4) + s.substr(5, 2) + s.substr(8, 2);
        return IsoDatetime::Converted;
    }
    int hh = 0, mi = 0, ss = 0;
    if (s.size() < 19 || (s[10] != 'T' && s[10] != 't' && s[10] != ' ') ||
        s[13] != ':' || s[16] != ':' ||
        !iso_digits(s, 11, 2, hh) || !iso_digits(s, 14, 2, mi) || !iso_digits(s, 17, 2, ss))
        return IsoDatetime::NotIso;

    std::size_t at = 19;
    if (at < s.size() && s[at] == '.') {
        ++at;
        const std::size_t start = at;
        bool nonzero = false;
        while (at < s.size() && s[at] >= '0' && s[at] <= '9') {
            if (s[at] != '0') nonzero = true;
            ++at;
        }
        if (at == start) { why = "malformed fractional seconds"; return IsoDatetime::Refused; }
        if (nonzero) {
            why = "the field holds whole seconds; a non-zero fraction is not stored";
            return IsoDatetime::Refused;
        }
    }

    int offset_minutes = 0;
    if (at < s.size()) {
        const char z = s[at];
        if ((z == 'Z' || z == 'z') && at + 1 == s.size()) {
            // UTC, stored as written.
        } else if (z == '+' || z == '-') {
            const std::string off = s.substr(at + 1);
            int oh = 0, om = 0;
            bool ok = false;
            if (off.size() == 2) ok = iso_digits(off, 0, 2, oh);
            else if (off.size() == 4) ok = iso_digits(off, 0, 2, oh) && iso_digits(off, 2, 2, om);
            else if (off.size() == 5 && off[2] == ':')
                ok = iso_digits(off, 0, 2, oh) && iso_digits(off, 3, 2, om);
            if (!ok || oh > 14 || om > 59) { why = "malformed zone offset"; return IsoDatetime::Refused; }
            offset_minutes = (oh * 60 + om) * (z == '-' ? -1 : 1);
        } else {
            return IsoDatetime::NotIso;
        }
    }

    // The clock must be valid as written, before any conversion moves it.
    static const int mdays[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    const bool leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
    const int maxd = (mo >= 1 && mo <= 12) ? (mo == 2 && leap ? 29 : mdays[mo - 1]) : 0;
    if (mo < 1 || mo > 12 || d < 1 || d > maxd || hh > 23 || mi > 59 || ss > 59) {
        why = "not a valid date and time";
        return IsoDatetime::Refused;
    }

    if (offset_minutes != 0) {
        long long minutes = iso_days_from_civil(y, mo, d) * 1440LL + hh * 60LL + mi -
                            offset_minutes;
        long long days = minutes / 1440;
        long long rem = minutes % 1440;
        if (rem < 0) { rem += 1440; --days; }
        iso_civil_from_days(days, y, mo, d);
        hh = static_cast<int>(rem / 60);
        mi = static_cast<int>(rem % 60);
        if (y < 1 || y > 9999) { why = "outside the field's year range after conversion to UTC"; return IsoDatetime::Refused; }
    }

    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d%02d%02d%02d", y, mo, d, hh, mi, ss);
    value = buf;
    return IsoDatetime::Converted;
}

// OI-085 (2026-12-15, comparison readiness): the same literal rules, for a
// COMPARISON with a T field or a TIMESTAMP literal instead of a store. The
// result is a comparable stamp "YYYYMMDDhhmmss" with ".fff" kept when the
// literal carries a non-zero fraction (a stored T value has whole seconds, so
// t >= '09:00:00.5' must read as t >= 09:00:01, and t = '09:00:00.5' never
// matches). Accepted text, after trimming:
//
//   YYYY-MM-DD                        midnight
//   YYYY-MM-DD[T| ]hh:mm:ss[.f][zone] as iso_datetime_to_stamp, fraction kept
//   YYYYMMDDhhmmss[.f]                the house T text, as is
//   YYYYMMDD                          the house D text, midnight
//
// Returns NotIso for anything else (the caller decides), Refused with `why`
// for an ISO shape that is not a real date and time.
inline IsoDatetime iso_compare_stamp(const std::string& text, std::string& stamp, std::string& why) {
    std::string s = isodetail::trim_copy(text);
    const auto all_digits = [](const std::string& v) {
        for (char c : v) if (c < '0' || c > '9') return false;
        return !v.empty();
    };
    if ((s.size() == 14 || s.size() == 8) && all_digits(s)) {
        stamp = s.size() == 8 ? s + "000000" : s;
        return IsoDatetime::Converted;
    }
    if (s.size() > 15 && s[14] == '.' && all_digits(s.substr(0, 14)) && all_digits(s.substr(15))) {
        stamp = s;   // DQ-0250: as TIMESTAMP and INTERVAL arithmetic write a fraction
        return IsoDatetime::Converted;
    }
    // Keep a non-zero fraction aside; the store helper refuses one.
    std::string fraction;
    if (s.size() > 19 && s[19] == '.') {
        std::size_t at = 20;
        while (at < s.size() && s[at] >= '0' && s[at] <= '9') ++at;
        if (at == 20) { why = "malformed fractional seconds"; return IsoDatetime::Refused; }
        const std::string digits = s.substr(20, at - 20);
        if (digits.find_first_not_of('0') != std::string::npos) {
            fraction = "." + digits;
            while (!fraction.empty() && fraction.back() == '0') fraction.pop_back();
        }
        s.erase(19, at - 19);
    }
    std::string value = s;
    const IsoDatetime got = iso_datetime_to_stamp(value, why);
    if (got != IsoDatetime::Converted) return got;
    stamp = (value.size() == 8 ? value + "000000" : value) + fraction;
    return IsoDatetime::Converted;
}

} // namespace sqlsel
