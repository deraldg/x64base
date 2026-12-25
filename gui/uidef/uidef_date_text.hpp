// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: how a date field with no display format of its own is shown and typed in the wx apps
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental

// gui/uidef/uidef_date_text.hpp -- a D field holds 20260406. A display format
// stored with the table (DDL "display") decides how it looks; without one the
// screens show 2026-04-06, the form the Add row window asks for. Display only:
// what is stored, and what LIST and DESCRIBE say, does not change. SET DATE is
// not read, because the engine does not carry it out yet (AIF-182).
#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace uidef::datetext {

inline bool digits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

// "20260406" -> "2026-04-06"; anything else comes back as it is.
inline std::string shown(char type, const std::string& stored) {
    if ((type != 'D' && type != 'd') || stored.size() != 8 || !digits(stored)) return stored;
    return stored.substr(0, 4) + "-" + stored.substr(4, 2) + "-" + stored.substr(6, 2);
}

// The way back, for a value typed in: "2026-04-06" -> "20260406", which every
// write path takes. Anything else goes on as typed, to be judged there.
inline std::string typed(char type, const std::string& text) {
    if (type != 'D' && type != 'd') return text;
    const auto b = text.find_first_not_of(' ');
    if (b == std::string::npos) return text;
    const std::string v = text.substr(b, text.find_last_not_of(' ') - b + 1);
    if (v.size() != 10 || v[4] != '-' || v[7] != '-') return text;
    const std::string d = v.substr(0, 4) + v.substr(5, 2) + v.substr(8, 2);
    return digits(d) ? d : text;
}

} // namespace uidef::datetext
