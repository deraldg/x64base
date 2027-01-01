// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

#pragma once

#include <cctype>
#include <string>

#include "xbase.hpp"

namespace cli::fixed_width {

inline void rtrim(std::string& s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
}

inline std::string lpad(const std::string& s, std::size_t width)
{
    if (s.size() >= width) return s.substr(s.size() - width);
    return std::string(width - s.size(), ' ') + s;
}

inline std::string rpad(const std::string& s, std::size_t width)
{
    if (s.size() >= width) return s.substr(0, width);
    return s + std::string(width - s.size(), ' ');
}

inline std::size_t field_width(const xbase::FieldDef& f)
{
    if (f.length > 0) return static_cast<std::size_t>(f.length);
    if (f.type == 'D') return 8u;
    if (f.type == 'L') return 1u;
    return 10u;
}

inline bool right_aligned(char type)
{
    return type == 'N' || type == 'F' || type == 'Y';
}

inline std::string build_schema_aligned_row(xbase::DbArea& area)
{
    const auto& fields = area.fields();
    std::size_t total_len = 0;
    for (const auto& f : fields) {
        total_len += field_width(f);
    }

    std::string out;
    out.reserve(total_len);

    for (std::size_t i = 0; i < fields.size(); ++i) {
        const auto& f = fields[i];
        std::string value = area.get(static_cast<int>(i + 1));
        rtrim(value);

        const std::size_t width = field_width(f);
        out += right_aligned(f.type) ? lpad(value, width) : rpad(value, width);
    }

    return out;
}

// ---- EXPORT ... SDF and IMPORTSQL ... FORMAT SDF (2026-12-31 PT, AIF-206)
//
// The room a field gets in an SDF file: what its text needs, not what it takes
// on disk. An I, B or Y field is 4 or 8 bytes in the record, and SDF used that
// as its width: 1234567 was written as 1234, and 123456.78 as 23456.78, while
// EXPORT reported the row written. TUPTALK's PUSH ROW keeps the row above.
inline std::size_t sdf_width(const xbase::FieldDef& f)
{
    switch (std::toupper(static_cast<unsigned char>(f.type))) {
        case 'I': return 11u;                            // -2147483648
        case 'Y': return 21u;                            // -922337203685477.5807
        case 'B': return 24u;                            // 17 digits, sign, point, exponent
        case 'T': return f.length > 18 ? f.length : 18u; // YYYYMMDDhhmmss.mmm
        case 'M': case 'G': case 'P':
            return f.length == 8 ? 20u : field_width(f); // an x64 object id
        default: return field_width(f);
    }
}

inline bool sdf_right_aligned(char type)
{
    const int t = std::toupper(static_cast<unsigned char>(type));
    return right_aligned(static_cast<char>(t)) || t == 'I' || t == 'B';
}

// One SDF line. False when a value has more text than its field has room for:
// field1 names it, and nothing is ever cut to fit.
inline bool build_sdf_row(xbase::DbArea& area, std::string& out, int& field1)
{
    const auto& fields = area.fields();
    out.clear();
    for (std::size_t i = 0; i < fields.size(); ++i) {
        std::string value = area.get(static_cast<int>(i + 1));
        rtrim(value);
        const std::size_t width = sdf_width(fields[i]);
        if (sdf_right_aligned(fields[i].type))
            value.erase(0, value.find_first_not_of(' ') == std::string::npos ? value.size() : value.find_first_not_of(' '));
        if (value.size() > width) {
            field1 = static_cast<int>(i + 1);
            return false;
        }
        out += sdf_right_aligned(fields[i].type) ? lpad(value, width) : rpad(value, width);
    }
    return true;
}

} // namespace cli::fixed_width
