// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: SQLSEL literals and the optimistic "still holds" test for the generated app's edits
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_sql_literal.hpp -- shared by both data providers (DQ-0047,
// DQ-0057): the server provider sends these literals over XWP, the in-process
// provider runs the same SQLSEL INSERT inside the app. One copy of the rules
// for how a typed value becomes a literal.
#pragma once

#include <cctype>
#include <regex>
#include <string>

namespace uidef::sqllit {
namespace detail {
inline std::string trim(std::string v) {
    const auto b = v.find_first_not_of(" \t\r\n");
    v.erase(0, b == std::string::npos ? v.size() : b);
    const auto e = v.find_last_not_of(" \t\r\n");
    v.erase(e == std::string::npos ? 0 : e + 1);
    return v;
}
inline std::string upper(std::string v) {
    for (char& ch : v) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return v;
}
} // namespace detail

// SQL text literal.
inline std::string quoted(const std::string& v) {
    std::string out = "'";
    for (char ch : v) { if (ch == '\'') out += '\''; out += ch; }
    return out + "'";
}

// A value typed in the edit box as a SQLSEL literal for a field of type `t`;
// empty `lit` with an error sentence when it is not one.
inline bool to_literal(char t, const std::string& typed, std::string& lit, std::string& error) {
    const std::string v = detail::trim(typed);
    switch (static_cast<char>(std::toupper(static_cast<unsigned char>(t)))) {
        case 'N': case 'F': case 'I': case 'B': case 'Y': {
            if (v.empty()) { lit = "NULL"; return true; }   // blank N over the wire is NULL (2026-12-05)
            static const std::regex num(R"(^-?[0-9]+(\.[0-9]+)?$)");
            if (!std::regex_match(v, num)) { error = "'" + v + "' is not a number."; return false; }
            lit = v; return true;
        }
        case 'D': {
            if (v.empty()) { lit = "NULL"; return true; }
            static const std::regex d8(R"(^([0-9]{4})-?([0-9]{2})-?([0-9]{2})$)");
            std::smatch m;
            if (!std::regex_match(v, m, d8)) { error = "'" + v + "' is not a date (YYYY-MM-DD or YYYYMMDD)."; return false; }
            lit = "DATE '" + m[1].str() + "-" + m[2].str() + "-" + m[3].str() + "'";
            return true;
        }
        case 'L': {
            const std::string u = detail::upper(v);
            if (u == "T" || u == "Y" || u == ".T." || u == "TRUE") { lit = "TRUE"; return true; }
            if (u == "F" || u == "N" || u == ".F." || u == "FALSE") { lit = "FALSE"; return true; }
            error = "'" + v + "' is not T or F."; return false;
        }
        case 'C': case 'V': case 'M':
            lit = quoted(typed); return true;
        default:
            error = std::string("Fields of type ") + t + " are not edited here."; return false;
    }
}

// The optimistic test for a cell that read `value` (DQ-0047). Measured on the
// server 2026-12-17 (sqld_smoke): a blank N or D reads NULL over the wire but is
// not IS NULL in SQLSEL, so an empty read is (f IS NULL OR EMPTY(f)); a stored
// C value matches its trimmed text. B (double text), M, T and G are not
// compared: empty, and the edit goes through unchecked as before.
inline std::string still_holds(const std::string& field, char type, const std::string& value) {
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(type)));
    if (t == 'B' || t == 'M' || t == 'T' || t == 'G' || t == 'W') return {};
    if (detail::trim(value).empty()) return "(" + field + " IS NULL OR EMPTY(" + field + "))";
    std::string lit, err;
    if (!to_literal(t, (t == 'C' || t == 'V') ? value : detail::trim(value), lit, err) || lit == "NULL") return {};
    return field + " = " + lit;
}

} // namespace uidef::sqllit
