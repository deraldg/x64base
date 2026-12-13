// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the one field-store type gate: validate and normalize a value for one field
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported
//
// WM-3e-2 (AIF-177). REPLACE, MULTIREP and CALCWRITE each carried a private
// copy of this gate and its normalize helpers, and the copies had drifted:
// only REPLACE cleared a field on a blank date, checked x64 datetimes and
// asked a registered custom type's codec. Owner ruling 2026-12-04
// ("normalization is desired almost always"): one gate, REPLACE's rule, here,
// shell-free so the SQL core (and the ODBC driver through it) links the same
// code. Each command still words its own refusal; the gate reports a cause.
//
// DATE FORMS ARE FIXED HERE AND DO NOT FOLLOW SET DATE. A date is accepted as
// YYYYMMDD, MM/DD/YYYY, TODAY, or blank (clears). SQL INSERT/UPDATE reach this
// gate too, so changing the forms changes what SQL accepts; the transcript
// dottalkpp/data/scripts/wm3e_date_forms_probe.dts records them.

#include "cli/field_store_validation.hpp"

#include "xbase.hpp"
#include "xbase/field_codec.hpp"

#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <limits>
#include <string>
#include <vector>

namespace dottalk::fieldstore {
namespace {

using Reason = StoreRefusal::Reason;

std::string trim_copy(const std::string& s) {
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string up_copy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

char field_type_upper(const xbase::DbArea& A, int field1) {
    try {
        if (field1 < 1 || field1 > A.fieldCount()) return '\0';
        return static_cast<char>(std::toupper(
            static_cast<unsigned char>(A.fields()[static_cast<std::size_t>(field1 - 1)].type)));
    } catch (...) {
        return '\0';
    }
}

int field_length(const xbase::DbArea& A, int field1) {
    try {
        if (field1 < 1 || field1 > A.fieldCount()) return 0;
        return static_cast<int>(A.fields()[static_cast<std::size_t>(field1 - 1)].length);
    } catch (...) {
        return 0;
    }
}

int field_decimals(const xbase::DbArea& A, int field1) {
    try {
        if (field1 < 1 || field1 > A.fieldCount()) return 0;
        return static_cast<int>(A.fields()[static_cast<std::size_t>(field1 - 1)].decimals);
    } catch (...) {
        return 0;
    }
}

Reason parse_i32_strict(const std::string& s, std::int32_t& out) {
    const std::string t = trim_copy(s);
    if (t.empty()) return Reason::Format;
    const char* first = t.data();
    const char* last = t.data() + t.size();
    std::int32_t v = 0;
    const auto r = std::from_chars(first, last, v);
    if (r.ec == std::errc::result_out_of_range) return Reason::Range;
    if (r.ec != std::errc() || r.ptr != last) return Reason::Format;
    out = v;
    return Reason::None;
}

Reason parse_double_strict(const std::string& s, double& out) {
    const std::string t = trim_copy(s);
    if (t.empty()) return Reason::Format;
    errno = 0;
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str() || *end != '\0') return Reason::Format;
    if (errno == ERANGE || !std::isfinite(v)) return Reason::Range;
    out = v;
    return Reason::None;
}

Reason parse_currency_strict(const std::string& s, std::int64_t& out_scaled) {
    double v = 0.0;
    const Reason r = parse_double_strict(s, v);
    if (r != Reason::None) return r;
    const double scaled = v * 10000.0;
    if (!std::isfinite(scaled)) return Reason::Range;
    const double lo = static_cast<double>(std::numeric_limits<std::int64_t>::min());
    const double hi = static_cast<double>(std::numeric_limits<std::int64_t>::max());
    if (scaled < lo || scaled > hi) return Reason::Range;
    out_scaled = static_cast<std::int64_t>(std::llround(scaled));
    return Reason::None;
}

bool is_valid_yyyymmdd(const std::string& s) {
    if (s.size() != 8) return false;
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    const int y = std::stoi(s.substr(0, 4));
    const int m = std::stoi(s.substr(4, 2));
    const int d = std::stoi(s.substr(6, 2));
    if (m < 1 || m > 12) return false;
    static const int mdays[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int maxd = mdays[m - 1];
    if (m == 2) {
        const bool leap = (y % 4 == 0) && ((y % 100 != 0) || (y % 400 == 0));
        if (leap) maxd = 29;
    }
    return d >= 1 && d <= maxd;
}

std::string today_yyyymmdd() {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[9];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d",
                  tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
    return std::string(buf);
}

bool normalize_date_value(const std::string& raw, std::string& out) {
    const std::string s = trim_copy(raw);
    // A blank / all-space value clears the date field (stored as spaces). A DBF
    // date field legitimately holds an empty date; rejecting blank (AIF-028)
    // made it impossible to clear a date once set.
    if (s.empty()) { out.clear(); return true; }
    if (up_copy(s) == "TODAY") { out = today_yyyymmdd(); return true; }
    if (is_valid_yyyymmdd(s)) { out = s; return true; }
    if (s.size() == 10 && s[2] == '/' && s[5] == '/') {
        const std::string canon = s.substr(6, 4) + s.substr(0, 2) + s.substr(3, 2);
        if (is_valid_yyyymmdd(canon)) { out = canon; return true; }
    }
    return false;
}

// x64 T (datetime) accepts a blank (clear) or a compact all-digit stamp:
// "YYYYMMDD" (midnight) or "YYYYMMDDHHMMSS". Keep this in step with the T codec
// (src/xbase/field_codec.cpp dt_encode), which does the byte encoding.
bool normalize_datetime_value(const std::string& raw, std::string& out) {
    std::string s;
    for (char c : trim_copy(raw)) {
        if (c != ' ') s.push_back(c);
    }
    if (s.empty()) { out.clear(); return true; }
    if (s.size() != 8 && s.size() != 14) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    const int mo = std::stoi(s.substr(4, 2));
    const int dy = std::stoi(s.substr(6, 2));
    int hh = 0, mi = 0, ss = 0;
    if (s.size() == 14) {
        hh = std::stoi(s.substr(8, 2));
        mi = std::stoi(s.substr(10, 2));
        ss = std::stoi(s.substr(12, 2));
    }
    if (mo < 1 || mo > 12 || dy < 1 || dy > 31 || hh > 23 || mi > 59 || ss > 59) return false;
    out = s;
    return true;
}

bool normalize_logical_value(const std::string& raw, std::string& out) {
    const std::string s = up_copy(trim_copy(raw));
    if (s == "T" || s == ".T." || s == "TRUE" || s == "Y" || s == "1") { out = "T"; return true; }
    if (s == "F" || s == ".F." || s == "FALSE" || s == "N" || s == "0") { out = "F"; return true; }
    return false;
}

// N and F. ONE RULE, shared with the codec that writes the bytes
// (xbase::fieldcodec::format_fixed_numeric), so what this gate accepts and what
// lands on disk cannot disagree. The width counts the sign and, for a field with
// decimals, the decimal point (dBASE/VFP). Extra decimals ROUND half away from
// zero (dBASE practice; before 2026-12-08 they were refused as Range). Format
// means not a number; Range means a number that does not fit the field, and the
// write is refused so the field keeps its old value -- no asterisks are stored.
Reason normalize_numeric_value(const std::string& raw, int flen, int fdec, std::string& out) {
    using xbase::fieldcodec::NumericFit;
    std::string canon;
    switch (xbase::fieldcodec::format_fixed_numeric(raw, flen, fdec, canon)) {
    case NumericFit::Ok:       out = canon; return Reason::None;
    case NumericFit::Overflow: return Reason::Range;
    case NumericFit::Blank:
    case NumericFit::Format:   break;
    }
    return Reason::Format;
}

bool refuse(StoreRefusal* refusal, std::string& error, char type, Reason reason,
            std::string text) {
    if (refusal) {
        refusal->type = type;
        refusal->reason = reason;
    }
    error = std::move(text);
    return false;
}

} // namespace

bool validate_and_normalize(const xbase::DbArea& area,
                            int field1,
                            std::string& stored_value,
                            std::string& error,
                            StoreRefusal* refusal) {
    error.clear();
    if (refusal) *refusal = StoreRefusal{};
    const char t = field_type_upper(area, field1);
    std::string norm;

    switch (t) {
    case 'D':
        if (!normalize_date_value(stored_value, norm))
            return refuse(refusal, error, t, Reason::Format, "invalid date for field");
        stored_value = norm;
        return true;

    case 'L':
        if (!normalize_logical_value(stored_value, norm))
            return refuse(refusal, error, t, Reason::Format, "invalid logical for field");
        stored_value = norm;
        return true;

    case 'N':
    case 'F': {
        const Reason r = normalize_numeric_value(
            stored_value, field_length(area, field1), field_decimals(area, field1), norm);
        if (r != Reason::None)
            return refuse(refusal, error, t, r,
                          t == 'N' ? "invalid numeric for field" : "invalid float for field");
        stored_value = norm;
        return true;
    }

    case 'I': {
        std::int32_t tmp = 0;
        const Reason r = parse_i32_strict(stored_value, tmp);
        if (r != Reason::None) return refuse(refusal, error, t, r, "invalid int32 for field");
        return true;
    }

    case 'B': {
        double tmp = 0.0;
        const Reason r = parse_double_strict(stored_value, tmp);
        if (r != Reason::None) return refuse(refusal, error, t, r, "invalid double for field");
        return true;
    }

    case 'Y': {
        std::int64_t scaled = 0;
        const Reason r = parse_currency_strict(stored_value, scaled);
        if (r != Reason::None) return refuse(refusal, error, t, r, "invalid currency for field");
        return true;
    }

    case 'T':
        if (!normalize_datetime_value(stored_value, norm))
            return refuse(refusal, error, t, Reason::Format, "invalid datetime for field");
        stored_value = norm;
        return true;

    default:
        // Registered custom field types (FIELDTYPE M4b) validate and
        // canonicalize through their own Codec, the type's single source of
        // truth: encode into a scratch region, then decode back to the
        // canonical text that gets stored.
        if (xbase::fieldcodec::field_type_registered(t)) {
            const int flen = field_length(area, field1);
            if (flen <= 0)
                return refuse(refusal, error, t, Reason::Range, "invalid custom field width");
            xbase::FieldDef fd{};
            fd.type = t;
            fd.length = static_cast<std::uint32_t>(flen);
            std::vector<char> scratch(static_cast<std::size_t>(flen), '\0');
            std::string cerr;
            const auto& codec = xbase::fieldcodec::codec_for(t);
            if (!codec.encode(stored_value, fd, scratch.data(), &cerr)) {
                return refuse(refusal, error, t, Reason::Format,
                              cerr.empty()
                                  ? (std::string("invalid value for field type '") + t + "'")
                                  : cerr);
            }
            stored_value = codec.decode(scratch.data(), static_cast<std::size_t>(flen), fd);
        }
        return true;
    }
}

bool numeric_text_rounds(const std::string& raw, int decimals) {
    // The grammar of xbase::fieldcodec::format_fixed_numeric: optional sign,
    // digits, at most one '.'. Anything else is not a number it would round.
    const std::string t = trim_copy(raw);
    std::size_t i = 0;
    if (i < t.size() && (t[i] == '+' || t[i] == '-')) ++i;
    const std::size_t dot = t.find('.', i);
    for (std::size_t k = i; k < t.size(); ++k) {
        if (k == dot) continue;
        if (t[k] < '0' || t[k] > '9') return false;
    }
    if (dot == std::string::npos) return false;
    const std::size_t keep = decimals > 0 ? static_cast<std::size_t>(decimals) : 0;
    const std::size_t first_dropped = dot + 1 + keep;
    if (first_dropped >= t.size()) return false;
    return t.find_first_not_of('0', first_dropped) != std::string::npos;
}

bool numeric_cell_copyable(const std::string& value, char type, int width, int decimals,
                           std::string& why) {
    why.clear();
    using xbase::fieldcodec::NumericFit;
    NumericFit fit = NumericFit::Ok;
    if (xbase::fieldcodec::numeric_cell_copyable(value, width, decimals, &fit)) return true;
    const std::string shape = std::string(1, type) + "(" + std::to_string(width) + "," +
                              std::to_string(decimals) + ")";
    why = (fit == NumericFit::Overflow ? "value does not fit " : "not a number for ") + shape;
    return false;
}

} // namespace dottalk::fieldstore
