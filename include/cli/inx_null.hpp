// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-169
// owner: member.derald
// status: supported
#pragma once

// NULL IN AN INX KEY (AIF-169, owner "all in recommended order" 2026-11-29).
//
// INDEX ON and REINDEX write .inx files whose key bytes come from get(), and
// get() of a NULL is "", so until this change a NULL was keyed exactly like a
// blank. INX now follows the P4 rule in xindex/null_key.hpp:
//
//   A field that is NOT nullable keys exactly as before (same bytes, so every
//   existing INX on it stays valid).
//
//   A NULLABLE field puts one class byte in front of every key:
//     2INX (fixed length)  NULL  = 0x00 then fd.length 0x00 bytes
//                          value = 0x01 then the usual padded key
//                          so the header keylen is fd.length + 1.
//     1INX (variable)      NULL  = the single byte 0x00
//                          value = 0x01 then the usual key
//   Every NULL sorts below every value (first under ASC, last under DESC), a
//   blank is a value, and a seek probe (0x01 + text) never equals a NULL key.
//
// OLD FILES. An INX on a nullable field written before this change has no
// class byte. A 2INX says so in its header (keylen == fd.length, not + 1); a
// 1INX key starts with its first character (0x20 or higher for blank or text)
// instead of 0x00/0x01. check_inx_file() reads that, and SET INDEX and
// INDEXSEEK refuse such a file with a rebuild instruction.

#include "cli/inx_key.hpp"
#include "xbase.hpp"
#include "xindex/null_key.hpp"

#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>

namespace dottalk::inxnull {

// The stored INX key for the current row. `base` is the key exactly as the
// pre-change builder produced it (for 2INX: uppercased and padded to
// fd.length).
inline std::string stored_key(const xbase::DbArea& A, int field1,
                              std::string base, bool fixed_2inx,
                              std::size_t fd_length)
{
    if (!xindex::nullkey::field_keys_carry_class(A, field1)) return base;
    if (xindex::nullkey::cell_is_null(A, field1)) {
        return fixed_2inx ? std::string(fd_length + 1, '\0') : std::string(1, '\0');
    }
    if (fixed_2inx && base.size() != fd_length) base.resize(fd_length, ' ');
    std::string out;
    out.reserve(base.size() + 1);
    out.push_back(static_cast<char>(xindex::nullkey::kValueClass));
    out += base;
    return out;
}

enum class Check {
    NotNullable,   // the indexed field is not nullable (or not resolvable): no class byte
    Ok,            // nullable field, file carries the class byte
    OldFormat,     // nullable field, file written before the class byte
    Unreadable     // not an INX file this reader understands
};

namespace detail {
inline bool rd16(std::ifstream& in, std::uint16_t& v) {
    unsigned char b[2];
    if (!in.read(reinterpret_cast<char*>(b), 2)) return false;
    v = static_cast<std::uint16_t>(b[0] | (b[1] << 8));
    return true;
}
inline bool rd32(std::ifstream& in, std::uint32_t& v) {
    unsigned char b[4];
    if (!in.read(reinterpret_cast<char*>(b), 4)) return false;
    v = static_cast<std::uint32_t>(b[0]) | (static_cast<std::uint32_t>(b[1]) << 8) |
        (static_cast<std::uint32_t>(b[2]) << 16) | (static_cast<std::uint32_t>(b[3]) << 24);
    return true;
}
inline bool same_ci(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::toupper(static_cast<unsigned char>(a[i])) !=
            std::toupper(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}
// The field an INX expression token names: "#n" or a field name.
inline int field_of_token(const xbase::DbArea& A, std::string tok) {
    while (!tok.empty() && std::isspace(static_cast<unsigned char>(tok.back()))) tok.pop_back();
    while (!tok.empty() && std::isspace(static_cast<unsigned char>(tok.front()))) tok.erase(tok.begin());
    const auto& Fs = A.fields();
    if (tok.size() >= 2 && tok[0] == '#') {
        int n = 0;
        for (std::size_t i = 1; i < tok.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(tok[i]))) return -1;
            n = n * 10 + (tok[i] - '0');
            if (n > 100000) return -1;
        }
        return (n >= 1 && static_cast<std::size_t>(n) <= Fs.size()) ? n : -1;
    }
    for (std::size_t i = 0; i < Fs.size(); ++i) {
        if (same_ci(Fs[i].name, tok)) return static_cast<int>(i + 1);
    }
    return -1;
}
} // namespace detail

// Read an INX file's header (and, for 1INX, its keys' first bytes) against
// the open table. fieldOut receives the indexed field's name when resolved.
inline Check check_inx_file(const xbase::DbArea& A, const std::string& path,
                            std::string* fieldOut = nullptr)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return Check::Unreadable;
    char magic[4]{};
    if (!in.read(magic, 4)) return Check::Unreadable;
    const bool v2 = std::memcmp(magic, "2INX", 4) == 0;
    const bool v1 = std::memcmp(magic, "1INX", 4) == 0;
    if (!v1 && !v2) return Check::Unreadable;

    std::uint16_t ver = 0, keylen = 0, exprLen = 0;
    if (!detail::rd16(in, ver)) return Check::Unreadable;
    if (v2 && !detail::rd16(in, keylen)) return Check::Unreadable;
    if (!detail::rd16(in, exprLen)) return Check::Unreadable;
    std::string expr(exprLen, '\0');
    if (exprLen && !in.read(expr.data(), exprLen)) return Check::Unreadable;
    std::uint32_t count = 0;
    if (!detail::rd32(in, count)) return Check::Unreadable;

    const int fld = detail::field_of_token(A, expr);
    if (fld < 1) return Check::NotNullable;
    if (fieldOut) *fieldOut = A.fields()[static_cast<std::size_t>(fld - 1)].name;
    if (!xindex::nullkey::field_keys_carry_class(A, fld)) return Check::NotNullable;

    if (v2) {
        // DQ-0083: the base length is the field length, or the numeric key
        // length from version 3 on (cli/inx_key.hpp).
        const auto& fd = A.fields()[static_cast<std::size_t>(fld - 1)];
        const std::size_t flen = dottalk::inxkey::version_keys_comparable(fd, ver)
            ? dottalk::inxkey::base_length(fd)
            : static_cast<std::size_t>(fd.length);
        return (static_cast<std::size_t>(keylen) == flen + 1) ? Check::Ok : Check::OldFormat;
    }

    // 1INX: every key must start with a class byte.
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint16_t klen = 0;
        if (!detail::rd16(in, klen)) return Check::Unreadable;
        std::string key(klen, '\0');
        if (klen && !in.read(key.data(), klen)) return Check::Unreadable;
        std::uint32_t rn = 0;
        if (!detail::rd32(in, rn)) return Check::Unreadable;
        if (klen == 0 || xindex::nullkey::looks_unprefixed(key.data(), key.size())) {
            return Check::OldFormat;
        }
    }
    return Check::Ok;
}

// DQ-0250 step 2: a 2INX over a datetime field written before version 4 holds
// the date without the time (cli/inx_key.hpp), so its order is wrong within a
// day. Returns the affected field name for
// such a file, "" for any other. A 1INX keeps the whole text and is fine.
inline std::string old_datetime_field(const xbase::DbArea& A, const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    char magic[4]{};
    if (!in || !in.read(magic, 4) || std::memcmp(magic, "2INX", 4) != 0) return {};
    std::uint16_t ver = 0, keylen = 0, exprLen = 0;
    if (!detail::rd16(in, ver) || !detail::rd16(in, keylen) || !detail::rd16(in, exprLen)) return {};
    std::string expr(exprLen, '\0');
    if (exprLen && !in.read(expr.data(), exprLen)) return {};
    const int fld = detail::field_of_token(A, expr);
    if (fld < 1) return {};
    const auto& fd = A.fields()[static_cast<std::size_t>(fld - 1)];
    if (!dottalk::inxkey::is_datetime(fd.type) ||
        dottalk::inxkey::version_keys_comparable(fd, ver)) return {};
    return fd.name;
}

// USE and WORKSPACE still consume the original complete diagnostic.
inline std::string old_datetime_inx(const xbase::DbArea& A, const std::string& path)
{
    const auto field = old_datetime_field(A, path);
    if (field.empty()) return {};
    const std::size_t slash = path.find_last_of("/\\");
    return (slash == std::string::npos ? path : path.substr(slash + 1)) +
           " indexes datetime field " + field +
           " by date only (written before version 4); rebuild it with REINDEX or INDEX ON.";
}

} // namespace dottalk::inxnull
