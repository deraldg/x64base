// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: TRANSFORM() pictures
// project: project.x64base.runtime
// lane: AIF-201 self-describing objects, phase U2
// owner: member.derald
// status: supported

#pragma once

// cli::picture -- the engine's ONE display formatter for TRANSFORM() pictures
// (AIF-201 phase U2, owner rulings U-a..U-h, 2026-12-14).
//
// Before U2, TRANSFORM() returned its input unchanged, so a stored display
// FORMAT (DDL "display": {"format": ...}) could not be applied anywhere. This
// header is used by TRANSFORM(), by RecordView::formatted(), and by the display
// catalog's writer to refuse a picture before it is stored.
//
// HEADER-ONLY ON PURPOSE. fn_string.cpp is compiled into four link closures
// (the engine glob, dt_meta, the SQLsel core the ODBC driver links, and the
// UIDEF GUI). A new .cpp would have to be added to every explicit list, and a
// missed one fails at link in only that closure (CMakeLists.txt, dt_meta note).
//
// THE SUBSET (ruling U-c: implement a stated subset, refuse the rest).
// The picture borrows Visual FoxPro's TRANSFORM()/PICTURE vocabulary; the code
// and wording here are our own.
//   Function codes, written "@<codes> <template>" or "@<codes>" alone:
//     @!  uppercase every letter
//     @Z  a numeric zero displays as blanks
//     @B  left-justify within the width
//     @J  right-justify within the width
//     @I  centre within the width
//     @R  template literals are INSERTED, not written over data characters
//     @$  a currency sign "$" immediately before the first digit
//     @D  a date in the current format (Style below), with no template. The value
//         is YYYYMMDD or YYYY-MM-DD, whatever field type holds it; anything after
//         the day (a time) is left out, and a value that is no date stays as it is
//   Template characters:
//     numeric    9 #  a digit position     *  a digit position, leading fill *
//                .    the decimal point    ,  a group separator, shown only
//                                             when a digit stands to its left
//     character  X  any character   !  uppercase   9 # A N L  passed through
//                (display only: TRANSFORM formats; it does not validate input)
//   Any other template character is a literal.
// REFUSED, by name: every other function code (@K @T @S @E @L @X @C @^ ...)
// and the template characters $ and Y, whose VFP meanings (floating currency
// symbol, Y/N logical) are not built. A refusal is an exception carrying one
// sentence; TRANSFORM() surfaces it like any other function error.
//
// Numbers round half away from zero (the house N/F write rule, 2179d6054).
// A number that does not fit the template displays as asterisks across the
// template's width, as VFP does. A negative number needs one free position for
// its sign.
//
// STYLE (AIF-120, rulings P-a..P-l, 2027-01-01): a program may say how its reader
// writes dates and numbers. The stored picture stays the same everywhere: "." and
// "," in it mean the decimal and thousands marks, as in FoxPro, and the style says
// which characters are shown for them. Without a style nothing changes. The engine
// passes none (SET DATE and its companions are AIF-182); the house apps take one
// from HOUSE_Regions.

#include <cctype>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace cli::picture {

struct Style {
    std::string date_order = "YMD";     // YMD, MDY or DMY
    std::string date_mark = "-";        // between day, month and year
    std::string decimal = ".";          // shown for "." in a number
    std::string thousands = ",";        // shown for "," in a number; UTF-8, may be several bytes
};

struct Parsed {
    std::string codes;      // function code letters, without '@', upper-cased
    std::string tmpl;       // the template, may be empty
};

inline bool has_code(const Parsed& p, char c) noexcept
{
    return p.codes.find(c) != std::string::npos;
}

inline const char* supported_text() noexcept
{
    return "supported: function codes @! @Z @B @J @I @R @$ @D; template 9 # * . , X ! A N L and literals";
}

// Parse and check a picture. Returns "" when it is in the subset, otherwise one
// sentence naming the first unsupported code or template character.
inline std::string check(const std::string& pic, Parsed* out = nullptr)
{
    Parsed p;
    std::string rest = pic;
    if (!rest.empty() && rest[0] == '@') {
        const std::size_t sp = rest.find(' ');
        const std::string codes = rest.substr(1, sp == std::string::npos ? std::string::npos : sp - 1);
        rest = (sp == std::string::npos) ? std::string() : rest.substr(sp + 1);
        if (codes.empty()) return "picture '" + pic + "' has '@' with no function code; " + supported_text();
        for (char c : codes) {
            const char u = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (std::string("!ZBJIR$D").find(u) == std::string::npos) {
                return std::string("picture function @") + u + " is not supported; " + supported_text();
            }
            if (p.codes.find(u) == std::string::npos) p.codes.push_back(u);
        }
    }
    if (has_code(p, 'D') && !rest.empty()) {
        return "picture function @D takes no template; " + std::string(supported_text());
    }
    for (char c : rest) {
        if (c == '$') {
            return std::string("picture template character '$' is not supported (use @$ for a currency sign); ") +
                   supported_text();
        }
        if (c == 'Y' || c == 'y') {
            return std::string("picture template character '") + c +
                   "' (Y/N logical) is not supported; " + supported_text();
        }
    }
    p.tmpl = rest;
    if (out) *out = p;
    return std::string();
}

inline bool is_numeric_template(const std::string& t) noexcept
{
    for (char c : t) {
        if (c == 'X' || c == 'x' || c == '!' || c == 'A' || c == 'a' ||
            c == 'N' || c == 'n' || c == 'L' || c == 'l') return false;
    }
    return true;
}

// A value counts as a number when, trimmed, it is an optional sign, digits and
// at most one decimal point, with at least one digit.
inline bool parse_number(const std::string& raw, double& v)
{
    std::size_t b = 0, e = raw.size();
    while (b < e && std::isspace(static_cast<unsigned char>(raw[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(raw[e - 1]))) --e;
    if (b == e) return false;
    std::size_t i = b;
    if (raw[i] == '-' || raw[i] == '+') ++i;
    bool digit = false, dot = false;
    for (; i < e; ++i) {
        const char c = raw[i];
        if (std::isdigit(static_cast<unsigned char>(c))) digit = true;
        else if (c == '.' && !dot) dot = true;
        else return false;
    }
    if (!digit) return false;
    try { v = std::stod(raw.substr(b, e - b)); } catch (...) { return false; }
    return true;
}

namespace detail {

inline std::string justify(const std::string& s, const Parsed& p)
{
    const bool left = has_code(p, 'B'), right = has_code(p, 'J'), centre = has_code(p, 'I');
    if (!left && !right && !centre) return s;
    std::size_t b = 0, e = s.size();
    while (b < e && s[b] == ' ') ++b;
    while (e > b && s[e - 1] == ' ') --e;
    const std::string core = s.substr(b, e - b);
    const std::size_t pad = s.size() - core.size();
    if (left)  return core + std::string(pad, ' ');
    if (right) return std::string(pad, ' ') + core;
    const std::size_t l = pad / 2;
    return std::string(l, ' ') + core + std::string(pad - l, ' ');
}

inline std::string currency(const std::string& s)
{
    std::size_t first = 0;
    while (first < s.size() && s[first] == ' ') ++first;
    if (first == s.size()) return s;
    if (first > 0) { std::string r = s; r[first - 1] = '$'; return r; }
    return "$" + s;
}

// Digits of |v| rounded half away from zero to `dec` places, as integer and
// fraction strings. The integer part has no leading zeros ("" for zero).
inline void split_rounded(double v, int dec, std::string& ip, std::string& fp)
{
    const double scale = std::pow(10.0, dec);
    // Add a relative epsilon before rounding so 2.675 at 2 places (stored as
    // 2.67499999...) rounds the way it is written, matching the N/F writer.
    const double a = std::fabs(v) * scale;
    const double r = std::floor(a + 0.5 + a * 1e-12);
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.0f", r);
    std::string all(buf);
    if (static_cast<int>(all.size()) <= dec) all = std::string(static_cast<std::size_t>(dec + 1) - all.size(), '0') + all;
    ip = all.substr(0, all.size() - static_cast<std::size_t>(dec));
    fp = all.substr(all.size() - static_cast<std::size_t>(dec));
    std::size_t nz = 0;
    while (nz < ip.size() && ip[nz] == '0') ++nz;
    ip = ip.substr(nz);
}

inline bool is_digit_slot(char c) noexcept { return c == '9' || c == '#' || c == '*'; }

inline std::string number_with_template(double v, const std::string& t)
{
    const std::size_t dot = t.find('.');
    const std::size_t int_end = (dot == std::string::npos) ? t.size() : dot;
    int int_slots = 0, dec = 0;
    bool star = false;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (!is_digit_slot(t[i])) continue;
        if (t[i] == '*') star = true;
        if (i < int_end) ++int_slots; else ++dec;
    }
    std::string ip, fp;
    split_rounded(v, dec, ip, fp);
    const bool neg = v < 0 && (ip.find_first_not_of('0') != std::string::npos ||
                               fp.find_first_not_of('0') != std::string::npos);
    // VFP shows a leading 0 before the point when there is room for it.
    if (ip.empty() && int_slots > 0 && dot != std::string::npos) ip = "0";
    if (ip.empty() && dot == std::string::npos && int_slots > 0) ip = "0";
    if (static_cast<int>(ip.size()) + (neg ? 1 : 0) > int_slots) {
        return std::string(t.size(), '*');
    }
    const char fill = star ? '*' : ' ';
    std::string out(t);
    // Integer part, right to left.
    int next = static_cast<int>(ip.size()) - 1;   // next digit of ip to place
    bool sign_pending = neg;
    int slots_right = 0;                           // digit slots already passed
    for (std::size_t k = int_end; k-- > 0;) {
        const char c = t[k];
        if (is_digit_slot(c)) {
            if (next >= 0) out[k] = ip[static_cast<std::size_t>(next--)];
            else if (sign_pending) { out[k] = '-'; sign_pending = false; }
            else out[k] = fill;
            ++slots_right;
        } else if (c == ',') {
            out[k] = (static_cast<int>(ip.size()) > slots_right) ? ',' : fill;
        }
        // any other character is a literal and stays
    }
    // Fraction part, left to right.
    std::size_t fd = 0;
    for (std::size_t k = (dot == std::string::npos ? t.size() : dot + 1); k < t.size(); ++k) {
        if (is_digit_slot(t[k])) out[k] = fp[fd++];
    }
    return out;
}

inline std::string text_with_template(const std::string& s, const std::string& t, bool insert)
{
    std::string out;
    std::size_t i = 0;
    for (char c : t) {
        const bool slot = c == 'X' || c == 'x' || c == '!' || c == '9' || c == '#' ||
                          c == 'A' || c == 'a' || c == 'N' || c == 'n' || c == 'L' || c == 'l';
        if (slot) {
            char d = i < s.size() ? s[i] : ' ';
            ++i;
            if (c == '!') d = static_cast<char>(std::toupper(static_cast<unsigned char>(d)));
            out.push_back(d);
        } else {
            out.push_back(c);
            if (!insert) ++i;   // without @R a literal writes over a data character
        }
    }
    return out;
}

// The marks of a shown number, in the style's characters.
inline std::string marks(const std::string& s, const Style& style)
{
    std::string out;
    for (const char c : s) out += c == '.' ? style.decimal : c == ',' ? style.thousands : std::string(1, c);
    return out;
}

// "20261231" or "2026-12-31", maybe with a time after it, to the style's date.
// False when the value is not written like that.
inline bool date_text(const std::string& value, const Style& style, std::string& out)
{
    const std::size_t b = value.find_first_not_of(' ');
    if (b == std::string::npos) return false;
    const std::string v = value.substr(b);
    const bool dashes = v.size() >= 10 && v[4] == '-' && v[7] == '-';
    const std::string day = dashes ? v.substr(0, 4) + v.substr(5, 2) + v.substr(8, 2) : v.substr(0, 8);
    if (day.size() != 8 || day.find_first_not_of("0123456789") != std::string::npos) return false;
    const std::size_t end = dashes ? 10 : 8;
    if (v.size() > end && v[end] != ' ' && v[end] != 'T') return false;
    out.clear();
    for (const char part : style.date_order) {
        if (!out.empty()) out += style.date_mark;
        out += part == 'Y' ? day.substr(0, 4) : part == 'M' ? day.substr(4, 2) : day.substr(6, 2);
    }
    return true;
}

inline std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

} // namespace detail

// Format `value` as a number (as_number) or as text. Throws
// std::invalid_argument with one sentence when the picture is outside the
// subset.
inline std::string apply_as(const std::string& value, const std::string& pic, bool as_number, const Style& style = {})
{
    Parsed p;
    const std::string bad = check(pic, &p);
    if (!bad.empty()) throw std::invalid_argument(bad);

    if (std::string day; has_code(p, 'D') && detail::date_text(value, style, day)) return detail::justify(day, p);

    double v = 0;
    if (as_number && parse_number(value, v)) {
        std::string s;
        if (p.tmpl.empty()) {
            std::size_t b = 0, e = value.size();
            while (b < e && value[b] == ' ') ++b;
            while (e > b && value[e - 1] == ' ') --e;
            s = std::string(b, ' ') + value.substr(b, e - b) + std::string(value.size() - e, ' ');
        } else {
            s = detail::number_with_template(v, p.tmpl);
        }
        if (has_code(p, 'Z') && v == 0) return std::string(s.size(), ' ');
        if (has_code(p, '$') && s.find_first_not_of('*') != std::string::npos) s = detail::currency(s);
        return detail::marks(detail::justify(s, p), style);
    }

    std::string s = p.tmpl.empty() ? value : detail::text_with_template(value, p.tmpl, has_code(p, 'R'));
    if (has_code(p, '!')) s = detail::upper(s);
    return detail::justify(s, p);
}

// TRANSFORM(): the value carries no type in the expression engine's string
// model, so a value that reads as a number under a numeric-only template is
// formatted as a number; everything else as text.
inline std::string apply(const std::string& value, const std::string& pic)
{
    Parsed p;
    const std::string bad = check(pic, &p);
    if (!bad.empty()) throw std::invalid_argument(bad);
    double v = 0;
    const bool num = parse_number(value, v) && is_numeric_template(p.tmpl);
    return apply_as(value, pic, num);
}

// A field of known type (RecordView, the GUI, ODBC): numeric field types take
// the number path whatever the value looks like.
inline std::string apply_for_type(const std::string& value, char type, const std::string& pic, const Style& style = {})
{
    const bool num = type == 'N' || type == 'F' || type == 'I' || type == 'B' || type == 'Y';
    return apply_as(value, pic, num, style);
}

} // namespace cli::picture
