// @dottalk.file v1
// subsystem: sqld
// layer: source
// owns: SQLSEL result columns and cells -> XWP 1.0 columns and values (XWP section 10)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_XWP_V1
#include "sqld_values.hpp"

#include "xbase/code_page.hpp"
#include "xindex/datetime_key.hpp"

#include <cctype>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdlib>

namespace sqld::values {

namespace {

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(' ');
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(' ');
    return s.substr(a, b - a + 1);
}

std::string rtrim(const std::string& s) {
    const auto b = s.find_last_not_of(' ');
    return b == std::string::npos ? std::string() : s.substr(0, b + 1);
}

bool all_blank(const std::string& s) { return s.find_first_not_of(' ') == std::string::npos; }

xwp::Column col(char x64, std::uint32_t len, std::uint16_t scale, std::int32_t jt, const char* name) {
    xwp::Column c;
    c.x64_type = x64; c.length = len; c.scale = scale; c.jdbc_type = jt; c.type_name = name;
    c.nullable = 1;
    return c;
}

bool parse_i64(const std::string& t, std::int64_t& out) {
    if (t.empty()) return false;
    const char* b = t.data();
    const char* e = t.data() + t.size();
    if (*b == '+') ++b;
    const auto r = std::from_chars(b, e, out);
    return r.ec == std::errc{} && r.ptr == e;
}

}  // namespace

std::string shown_text(const SourceType& t, std::string bytes) {
    if (t.computed && xbase::codepage::is_utf8(bytes)) return bytes;
    return xbase::codepage::to_utf8(t.page, std::move(bytes));
}

bool days_from_civil(int y, int m, int d, std::int32_t& out) {
    if (m < 1 || m > 12 || d < 1) return false;
    static const int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if (d > mdays[m - 1] + ((m == 2 && leap) ? 1 : 0)) return false;
    // H. Hinnant, "chrono-Compatible Low-Level Date Algorithms", days_from_civil.
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    out = era * 146097 + static_cast<int>(doe) - 719468;
    return true;
}

bool canonical_decimal(const std::string& native, int scale, std::string& out) {
    std::string t = trim(native);
    if (t.empty()) return false;
    bool neg = false;
    std::size_t i = 0;
    if (t[0] == '-' || t[0] == '+') { neg = t[0] == '-'; i = 1; }
    std::string ip, fp;
    bool point = false;
    for (; i < t.size(); ++i) {
        const char c = t[i];
        if (c == '.' && !point) { point = true; continue; }
        if (c < '0' || c > '9') return false;
        (point ? fp : ip) += c;
    }
    if (ip.empty() && fp.empty()) return false;
    // More stored decimals than the declared scale cannot come from the engine's writer
    // (it rounds at the write gate); refuse rather than round on the wire.
    while (static_cast<int>(fp.size()) > scale) {
        if (fp.back() != '0') return false;
        fp.pop_back();
    }
    while (static_cast<int>(fp.size()) < scale) fp += '0';
    const auto nz = ip.find_first_not_of('0');
    ip = nz == std::string::npos ? std::string("0") : ip.substr(nz);
    const bool zero = ip == "0" && fp.find_first_not_of('0') == std::string::npos;
    out.clear();
    if (neg && !zero) out += '-';
    out += ip;
    if (scale > 0) { out += '.'; out += fp; }
    return true;
}

bool is_long_type(char ftype) { return ftype == 'M' || ftype == 'W' || ftype == 'G'; }

xwp::Column describe(const SourceType& t) {
    namespace J = xwp::jdbc;
    const auto len = static_cast<std::uint32_t>(t.flen > 0 ? t.flen : 0);
    const auto dec = static_cast<std::uint16_t>(t.fdec > 0 ? t.fdec : 0);
    switch (t.ftype) {
        case 'C': return col('C', len, 0, J::CHAR, "CHAR");
        case 'V': return col('V', len, 0, J::VARCHAR, "VARCHAR");
        case 'N':
            if (dec == 0 && len > 0 && len <= 18) return col('N', len, 0, J::BIGINT, "BIGINT");
            return col('N', len, dec, J::DECIMAL, "DECIMAL");
        case 'F': return col('F', len, dec, J::DECIMAL, "DECIMAL");
        case 'Y': return col('Y', len, 4, J::DECIMAL, "DECIMAL");
        case 'I': return col('I', 0, 0, J::INTEGER, "INTEGER");
        case 'B': return col('B', 0, 0, J::DOUBLE, "DOUBLE");
        case 'L': return col('L', 0, 0, J::BOOLEAN, "BOOLEAN");
        case 'D': return col('D', 0, 0, J::DATE, "DATE");
        case 'T': return col('T', 0, 3, J::TIMESTAMP_WITH_TIMEZONE, "TIMESTAMP WITH TIME ZONE");
        case 'M': return col('M', 0, 0, J::LONGVARCHAR, "LONGVARCHAR");
        case 'W': return col('M', 0, 0, J::LONGVARBINARY, "LONGVARBINARY");
        case 'G': return col('G', 0, 0, J::LONGVARBINARY, "LONGVARBINARY");
        default: return col('?', len, 0, J::VARCHAR, "VARCHAR");
    }
}

CellOutcome convert(const SourceType& t, const xwp::Column& c, bool present, const std::string& native,
                    bool blank_as_null, xwp::Cell& cell) {
    namespace J = xwp::jdbc;
    cell = xwp::Cell::null();
    if (!present) return CellOutcome::Null;
    switch (c.jdbc_type) {
        case J::CHAR:
            cell = xwp::Cell::of_text(shown_text(t, rtrim(native)));
            return CellOutcome::Value;
        case J::VARCHAR:
            cell = xwp::Cell::of_text(t.ftype == 'V' ? shown_text(t, native) : shown_text(t, rtrim(native)));
            return CellOutcome::Value;
        case J::BIGINT: {
            // Owner ruling 2026-12-05: a blank N or F reads as NULL, always.
            if (all_blank(native)) return CellOutcome::Null;
            std::int64_t v;
            if (!parse_i64(trim(native), v)) return CellOutcome::Bad;
            cell = xwp::Cell::of_int(v);
            return CellOutcome::Value;
        }
        case J::DECIMAL: {
            if (all_blank(native)) return CellOutcome::Null;
            std::string s;
            if (!canonical_decimal(native, c.scale, s)) return CellOutcome::Bad;
            cell = xwp::Cell::of_text(s);
            return CellOutcome::Value;
        }
        case J::INTEGER: {
            if (all_blank(native)) return CellOutcome::Null;
            std::int64_t v;
            if (!parse_i64(trim(native), v) || v < INT32_MIN || v > INT32_MAX) return CellOutcome::Bad;
            cell = xwp::Cell::of_int(v);
            return CellOutcome::Value;
        }
        case J::DOUBLE: {
            if (all_blank(native)) return CellOutcome::Null;
            const std::string s = trim(native);
            char* end = nullptr;
            const double v = std::strtod(s.c_str(), &end);
            if (end != s.c_str() + s.size() || !std::isfinite(v)) return CellOutcome::Bad;
            cell = xwp::Cell::of_double(v);
            return CellOutcome::Value;
        }
        case J::BOOLEAN: {
            const std::string s = trim(native);
            if (s.empty()) return blank_as_null ? CellOutcome::BlankAsNull : CellOutcome::BlankLogical;
            const char k = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
            if (s.size() != 1 && !(s == ".T." || s == ".F.")) return CellOutcome::Bad;
            if (k == 'T' || k == 'Y' || s == ".T.") { cell = xwp::Cell::of_int(1); return CellOutcome::Value; }
            if (k == 'F' || k == 'N' || s == ".F.") { cell = xwp::Cell::of_int(0); return CellOutcome::Value; }
            return CellOutcome::Bad;
        }
        case J::DATE: {
            const std::string s = trim(native);
            if (s.empty()) return blank_as_null ? CellOutcome::BlankAsNull : CellOutcome::BlankDate;
            if (s.size() != 8 || s.find_first_not_of("0123456789") != std::string::npos) return CellOutcome::Bad;
            std::int32_t days;
            if (!days_from_civil(std::stoi(s.substr(0, 4)), std::stoi(s.substr(4, 2)), std::stoi(s.substr(6, 2)), days))
                return CellOutcome::Bad;
            cell = xwp::Cell::of_int(days);
            return CellOutcome::Value;
        }
        case J::LONGVARCHAR:
            // The session decodes memos to UTF-8 by the table's language driver (D7).
            cell = xwp::Cell::of_text(native);
            if (!native.empty()) cell.tag = xwp::kTagLong;
            return CellOutcome::Value;
        case J::LONGVARBINARY:
            cell = xwp::Cell::of_bytes(xwp::Bytes(native.begin(), native.end()));
            if (!native.empty()) cell.tag = xwp::kTagLong;
            return CellOutcome::Value;
        case J::TIMESTAMP_WITH_TIMEZONE: {
            // DQ-0250 step 5: YYYYMMDDHHMMSS[.mmm], UTC, as milliseconds since
            // 1970-01-01T00:00:00Z. A blank T follows the blank D rule (10.3).
            if (all_blank(native)) return blank_as_null ? CellOutcome::BlankAsNull : CellOutcome::BlankDate;
            std::int32_t day = 0;
            std::uint32_t ms = 0;
            bool inexact = false;
            if (!xindex::dtkey::parse(native, day, ms, inexact) || inexact) return CellOutcome::Bad;
            constexpr std::int64_t kEpochDay = 2440588;   // Julian day number of 1970-01-01
            cell = xwp::Cell::of_int((day - kEpochDay) * 86400000 + ms);
            return CellOutcome::Value;
        }
        default:
            return CellOutcome::Bad;
    }
}

}  // namespace sqld::values
